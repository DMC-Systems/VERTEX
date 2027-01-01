// SPDX-License-Identifier: GPL-2.0-only
// Horizon side of the shell. Launches go through the system applet
// (system/), which owns the applet manager.
#include "system_switch.hpp"
#include <ipcext/ns-ext.h>
#include <ul/loader/loader_TargetTypes.hpp>
#include <ul/menu/smi/smi_MenuProtocol.hpp>
#include <vertex/util.hpp>
#include <arpa/inet.h>
#include <curl/curl.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <ctime>
#include <malloc.h>
#include <memory>

namespace vertex {

namespace {

using ul::smi::SystemMessage;
using Writer = ul::menu::smi::ScopedStorageWriter;
using Reader = ul::menu::smi::ScopedStorageReader;

Result send(SystemMessage m, std::function<void(Writer &)> push = {}) {
    return ul::menu::smi::SendCommand(m, [&](Writer &w) { if (push) push(w); return Result(0); }, [](Reader &) { return Result(0); });
}

std::string hex(const AccountUid &u) { char b[40]; snprintf(b, sizeof b, "%016lx%016lx", u.uid[0], u.uid[1]); return b; }
bool parse(const std::string &s, AccountUid &u) {
    if (s.size() != 32) return false;
    u.uid[0] = strtoull(s.substr(0, 16).c_str(), nullptr, 16); u.uid[1] = strtoull(s.substr(16).c_str(), nullptr, 16);
    return accountUidIsValid(&u);
}
std::string fixed(const char *p, size_t n) { return std::string(p, strnlen(p, n)); }
std::string code(Result rc) { char b[32]; snprintf(b, sizeof b, "%04d-%04d", 2000 + R_MODULE(rc), R_DESCRIPTION(rc)); return b; }

std::atomic<bool> g_abort{false};
int curl_progress(void *, curl_off_t, curl_off_t, curl_off_t, curl_off_t) { return g_abort ? 1 : 0; }

size_t curl_write(char *p, size_t s, size_t n, void *u) {
    auto &[out, limit] = *static_cast<std::pair<std::string *, size_t> *>(u);
    if (out->size() + s * n > limit) return 0;
    out->append(p, s * n);
    return s * n;
}

}

void SwitchSystem::cancel_network() { g_abort = true; }

void SwitchSystem::init() {
    suspended_ = st_.suspended_hb_target_ipt.IsValid() ? kEmulator : st_.suspended_app_id;
    lbl_ = R_SUCCEEDED(lblInitialize());
    audctl_ = R_SUCCEEDED(audctlInitialize());
    ts_ = R_SUCCEEDED(tsInitialize());
    caps_ = R_SUCCEEDED(capsaInitialize());
    pdm_ = R_SUCCEEDED(pdmqryInitialize());
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

void SwitchSystem::on_message(const ul::smi::MenuMessageContext &m) {
    using M = ul::smi::MenuMessage;
    std::lock_guard l(m_);
    switch (m.msg) {
    case M::HomeRequest: events_.push_back(Event::Home); break;
    case M::SdCardEjected: events_.push_back(Event::SdRemoved); break;
    case M::GameCardMountFailure: events_.push_back(Event::GameCardError); break;
    case M::PreviousLaunchFailure: events_.push_back(Event::LaunchFailed); break;
    case M::FinishedSleep: events_.push_back(Event::Resumed); break;
    case M::ApplicationRecordsChanged: events_.push_back(Event::GamesChanged); break;
    default: break;
    }
}
std::vector<Event> SwitchSystem::poll() { std::lock_guard l(m_); auto e = std::move(events_); events_.clear(); return e; }

std::string SwitchSystem::last_user() { return accountUidIsValid(&st_.selected_user) ? hex(st_.selected_user) : ""; }

bool SwitchSystem::german() {
    u64 c = 0; SetLanguage l = SetLanguage_ENUS;
    return R_SUCCEEDED(setGetSystemLanguage(&c)) && R_SUCCEEDED(setMakeLanguage(c, &l)) && l == SetLanguage_DE;
}

std::vector<uint8_t> SwitchSystem::fallback_font() {
    std::vector<uint8_t> r;
    if (R_FAILED(plInitialize(PlServiceType_User))) return r;
    PlFontData f;
    if (R_SUCCEEDED(plGetSharedFontByType(&f, PlSharedFontType_Standard))) r.assign(static_cast<uint8_t *>(f.address), static_cast<uint8_t *>(f.address) + f.size);
    plExit();
    return r;
}

std::vector<User> SwitchSystem::users() {
    AccountUid u[ACC_USER_LIST_SIZE]; s32 n = 0;
    std::vector<User> r;
    if (R_FAILED(accountListAllUsers(u, ACC_USER_LIST_SIZE, &n))) return r;
    for (s32 i = 0; i < n; i++) {
        AccountProfile p; AccountProfileBase b;
        if (R_FAILED(accountGetProfile(&p, u[i]))) continue;
        if (R_SUCCEEDED(accountProfileGet(&p, nullptr, &b))) r.push_back({hex(u[i]), fixed(b.nickname, sizeof b.nickname)});
        accountProfileClose(&p);
    }
    return r;
}

bool SwitchSystem::user_icon(const std::string &id, std::string &out) {
    AccountUid u; AccountProfile p; u32 n = 0;
    if (!parse(id, u) || R_FAILED(accountGetProfile(&p, u))) return false;
    bool ok = R_SUCCEEDED(accountProfileGetImageSize(&p, &n)) && n && n < (4u << 20);
    if (ok) { out.resize(n); ok = R_SUCCEEDED(accountProfileLoadImage(&p, out.data(), n, &n)); }
    accountProfileClose(&p);
    return ok;
}

std::vector<Game> SwitchSystem::native_games(const std::function<void(int, int)> &progress) {
    std::vector<NsApplicationRecord> rec;
    for (s32 off = 0;;) {
        NsApplicationRecord b[30]; s32 n = 0;
        if (R_FAILED(nsListApplicationRecord(b, 30, off, &n)) || n <= 0) break;
        rec.insert(rec.end(), b, b + n); off += n;
    }
    std::vector<u64> ids;
    for (auto &r : rec) ids.push_back(r.application_id);
    std::vector<NsExtApplicationView> view(ids.size());
    if (!ids.empty() && R_FAILED(nsGetApplicationView(reinterpret_cast<NsApplicationView *>(view.data()), ids.data(), s32(ids.size())))) view.assign(ids.size(), {});
    std::vector<Game> out;
    auto ctl = std::make_unique<NsApplicationControlData>();
    for (size_t i = 0; i < ids.size(); i++) {
        progress(int(i), int(ids.size()));
        Game g;
        char id[32]; snprintf(id, sizeof id, "sw-%016lx", ids[i]);
        g.id = id; g.platform = Platform::Switch; g.title_id = ids[i];
        auto flag = [&](NsExtApplicationViewFlag f) { return (view[i].flags & f) != 0; };
        if (!flag(NsExtApplicationViewFlag_HasMainContents) && !flag(NsExtApplicationViewFlag_IsGameCard)) continue;
        g.launchable = flag(NsExtApplicationViewFlag_CanLaunch);
        g.has_update = flag(NsExtApplicationViewFlag_NeedsUpdate);
        g.title = id + 3;
        {
            std::lock_guard l(control_m_);
            // Entries of games on another SD card or a game card that is not inserted have no data.
            Result rc = nsextGetApplicationControlData(NsApplicationControlSource_Storage, ids[i], ctl.get(), sizeof *ctl, nullptr);
            g.missing = R_FAILED(rc) && !flag(NsExtApplicationViewFlag_IsGameCardInserted);
            if (R_FAILED(rc)) UL_LOG_WARN("No control data for %016lX: 0x%X, view flags 0x%X", ids[i], rc, u32(view[i].flags));
            if (R_SUCCEEDED(rc)) {
                NacpLanguageEntry *e = nullptr;
                if (R_SUCCEEDED(nacpGetLanguageEntry(&ctl->nacp, &e)) && e) { g.title = fixed(e->name, sizeof e->name); g.publisher = fixed(e->author, sizeof e->author); }
                g.version = fixed(ctl->nacp.display_version, sizeof ctl->nacp.display_version);
            }
        }
        NsApplicationContentMetaStatus meta[64]; s32 n = 0;
        bool on_nand = false, elsewhere = false;   // where the base game lies; updates may be anywhere
        for (s32 off = 0; R_SUCCEEDED(nsListApplicationContentMetaStatus(ids[i], off, meta, 64, &n)) && n > 0; off += n) {
            for (s32 k = 0; k < n; k++) {
                g.dlc_count += meta[k].meta_type == NcmContentMetaType_AddOnContent;
                if (meta[k].meta_type != NcmContentMetaType_Application) continue;
                (meta[k].storageID == NcmStorageId_BuiltInUser ? on_nand : elsewhere) = true;
            }
            if (n < 64) break;
        }
        g.internal = on_nand && !elsewhere;
        g.cartridge = !flag(NsExtApplicationViewFlag_HasMainContents);
        out.push_back(std::move(g));
    }
    return out;
}

// ---- album -------------------------------------------------------------

namespace {
static_assert(sizeof(CapsAlbumFileId) == 24);
std::string capture_id(const CapsAlbumFileId &f) { auto *p = reinterpret_cast<const uint8_t *>(&f); std::string r; char b[3]; for (size_t i = 0; i < sizeof f; i++) { snprintf(b, sizeof b, "%02x", p[i]); r += b; } return r; }
bool parse(const std::string &s, CapsAlbumFileId &f) {
    if (s.size() != 2 * sizeof f) return false;
    auto *p = reinterpret_cast<uint8_t *>(&f);
    for (size_t i = 0; i < sizeof f; i++) p[i] = uint8_t(strtoul(s.substr(2 * i, 2).c_str(), nullptr, 16));
    return true;
}
}

std::vector<Capture> SwitchSystem::captures() {
    std::vector<Capture> r;
    if (!caps_) return r;
    std::lock_guard l(caps_m_);
    for (auto st : {CapsAlbumStorage_Sd, CapsAlbumStorage_Nand}) {
        constexpr u8 kinds = CapsAlbumFileContentsFlag_ScreenShot | CapsAlbumFileContentsFlag_Movie;
        bool mounted = false; u64 n = 0, got = 0;
        if (R_FAILED(capsaIsAlbumMounted(st, &mounted)) || !mounted || R_FAILED(capsaGetAlbumFileCountEx0(st, kinds, &n)) || !n) continue;
        std::vector<CapsAlbumEntry> e(std::min<u64>(n, 10000));
        if (R_FAILED(capsaGetAlbumFileListEx0(st, kinds, &got, e.data(), e.size()))) continue;
        for (u64 i = 0; i < std::min<u64>(got, e.size()); i++) {
            auto &f = e[i].file_id; auto &d = f.datetime;
            Capture c; c.id = capture_id(f); c.title_id = f.application_id; c.size = e[i].size;
            c.video = f.content == CapsAlbumFileContents_Movie || f.content == CapsAlbumFileContents_ExtraMovie;
            char t[40]; snprintf(t, sizeof t, "%04u%02u%02u%02u%02u%02u", d.year, d.month, d.day, d.hour, d.minute, d.second);
            c.time = t;
            r.push_back(std::move(c));
        }
    }
    return r;
}

bool SwitchSystem::capture_image(const std::string &id, bool full, std::string &out) {
    CapsAlbumFileId f; u64 size = 0, n = 0;
    if (!caps_ || !parse(id, f)) return false;
    std::lock_guard l(caps_m_);
    if (full) {
        if (f.content != CapsAlbumFileContents_ScreenShot || R_FAILED(capsaGetAlbumFileSize(&f, &size)) || !size || size > (8u << 20)) return false;
        out.resize(size);
        if (R_FAILED(capsaLoadAlbumFile(&f, &n, out.data(), out.size()))) return false;
    } else {
        out.resize(0x10000);
        if (R_FAILED(capsaLoadAlbumFileThumbnail(&f, &n, out.data(), out.size()))) return false;
    }
    out.resize(std::min<u64>(n, out.size()));
    return n > 0;
}

bool SwitchSystem::delete_capture(const std::string &id) {
    CapsAlbumFileId f;
    std::lock_guard l(caps_m_);
    return caps_ && parse(id, f) && R_SUCCEEDED(capsaDeleteAlbumFile(&f));
}

bool SwitchSystem::native_icon(uint64_t id, std::string &out) {
    auto c = std::make_unique<NsApplicationControlData>(); u64 size = 0;
    std::lock_guard l(control_m_);
    if (R_FAILED(nsextGetApplicationControlData(NsApplicationControlSource_Storage, id, c.get(), sizeof *c, &size)) || size <= sizeof(NacpStruct)) return false;
    size = std::min<u64>(size, sizeof *c);
    out.assign(reinterpret_cast<char *>(c->icon), size - sizeof(NacpStruct));
    return true;
}

bool SwitchSystem::native_stats(uint64_t id, const std::string &user, PlayStats &s) {
    AccountUid u; PdmPlayStatistics p{};
    if (!pdm_ || !parse(user, u) || R_FAILED(pdmqryQueryPlayStatisticsByApplicationIdAndUserAccountId(id, u, false, &p)) || !p.total_launches) return false;
    s.last_played = int64_t(p.last_timestamp_user); s.seconds = p.playtime / 1'000'000'000ull; s.launches = p.total_launches;
    return true;
}

Status SwitchSystem::status() {
    Status s;
    time_t t = time(nullptr); tm l{};
    if (auto *p = localtime(&t)) l = *p;
    s.hour = l.tm_hour; s.minute = l.tm_min; s.weekday = l.tm_wday; s.day = l.tm_mday; s.month = l.tm_mon + 1; s.year = l.tm_year + 1900;
    NifmInternetConnectionType ct{}; NifmInternetConnectionStatus cs{}; u32 bars = 0;
    if (R_SUCCEEDED(nifmGetInternetConnectionStatus(&ct, &bars, &cs)) && cs == NifmInternetConnectionStatus_Connected) {
        s.online = true; s.wifi_bars = int(bars); s.wired = ct == NifmInternetConnectionType_Ethernet;
        u32 ip = 0;
        if (R_SUCCEEDED(nifmGetCurrentIpAddress(&ip)) && ip) { char b[20]; snprintf(b, sizeof b, "%u.%u.%u.%u", ip & 255, ip >> 8 & 255, ip >> 16 & 255, ip >> 24); s.ip = b; }
    }
    bool on = true;
    if (R_SUCCEEDED(nifmIsWirelessCommunicationEnabled(&on))) s.wireless_enabled = on;
    if (R_SUCCEEDED(setsysGetBluetoothEnableFlag(&on))) s.bluetooth = on;
    u32 bat = 100; PsmChargerType ch{};
    if (R_SUCCEEDED(psmGetBatteryChargePercentage(&bat))) s.battery = int(bat);
    if (R_SUCCEEDED(psmGetChargerType(&ch))) s.charging = ch != PsmChargerType_Unconnected;
    s.docked = appletGetOperationMode() == AppletOperationMode_Console;
    if (lbl_) { lblGetCurrentBrightnessSetting(&s.brightness); lblIsAutoBrightnessControlEnabled(&s.auto_brightness); }
    if (audctl_) audctlGetSystemOutputMasterVolume(&s.volume);
    if (ts_) {
        TsSession ses; float v = 0;
        if (hosversionAtLeast(10, 0, 0) && R_SUCCEEDED(tsOpenSession(&ses, TsDeviceCode_LocationExternal))) { if (R_SUCCEEDED(tsSessionGetTemperature(&ses, &v))) s.temperature = v; tsSessionClose(&ses); }
    }
    return s;
}

SystemInfo SwitchSystem::info() {
    SystemInfo r;
    SetSysFirmwareVersion fw{};
    if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw))) r.firmware = fixed(fw.display_version, sizeof fw.display_version);
    if (R_SUCCEEDED(splInitialize())) {
        u64 v = 0;
        if (R_SUCCEEDED(splGetConfig(SplConfigItem(65000), &v))) r.atmosphere = std::to_string(v >> 56 & 255) + "." + std::to_string(v >> 48 & 255) + "." + std::to_string(v >> 40 & 255);
        if (R_SUCCEEDED(splGetConfig(SplConfigItem(65007), &v))) r.emummc = v != 0;
        splExit();
    }
    SetSysDeviceNickName n{};
    if (R_SUCCEEDED(setsysGetDeviceNickname(&n))) r.nickname = fixed(n.nickname, sizeof n.nickname);
    SetRegion rg{};
    static const char *names[] = {"Japan", "USA", "Europa / Europe", "Australia", "Hongkong/Taiwan/Korea", "China"};
    if (R_SUCCEEDED(setGetRegionCode(&rg)) && int(rg) >= 0 && int(rg) < 6) r.region = names[int(rg)];
    TimeLocationName loc{};
    if (R_SUCCEEDED(timeGetDeviceLocationName(&loc))) r.timezone = fixed(loc.name, sizeof loc.name);
    return r;
}

Storage SwitchSystem::storage() {
    Storage s; s64 v = 0;
    if (R_SUCCEEDED(nsGetFreeSpaceSize(NcmStorageId_SdCard, &v))) s.sd_free = u64(v);
    if (R_SUCCEEDED(nsGetTotalSpaceSize(NcmStorageId_SdCard, &v))) s.sd_total = u64(v);
    if (!s.sd_total) if (auto *fs = fsdevGetDeviceFileSystem("sdmc")) {
        if (R_SUCCEEDED(fsFsGetFreeSpace(fs, "/", &v))) s.sd_free = u64(v);
        if (R_SUCCEEDED(fsFsGetTotalSpace(fs, "/", &v))) s.sd_total = u64(v);
    }
    if (R_SUCCEEDED(nsGetFreeSpaceSize(NcmStorageId_BuiltInUser, &v))) s.user_free = u64(v);
    if (R_SUCCEEDED(nsGetTotalSpaceSize(NcmStorageId_BuiltInUser, &v))) s.user_total = u64(v);
    return s;
}

std::vector<Controller> SwitchSystem::controllers() {
    std::vector<Controller> r;
    const HidNpadIdType ids[] = {HidNpadIdType_Handheld, HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4, HidNpadIdType_No5, HidNpadIdType_No6, HidNpadIdType_No7, HidNpadIdType_No8};
    for (auto id : ids) {
        u32 st = hidGetNpadStyleSet(id);
        if (!st) continue;
        std::string who = id == HidNpadIdType_Handheld ? "Handheld" : "P" + std::to_string(int(id) + 1);
        auto one = [&](const char *n, const HidPowerInfo &p) { r.push_back({who + "  " + n, int(std::min<u32>(p.battery_level, 4) * 25), p.is_charging}); };
        HidPowerInfo a{}, b{};
        if (st & HidNpadStyleTag_NpadFullKey) { hidGetNpadPowerInfoSingle(id, &a); one("Pro Controller", a); }
        else {
            hidGetNpadPowerInfoSplit(id, &a, &b);
            if (st & (HidNpadStyleTag_NpadHandheld | HidNpadStyleTag_NpadJoyDual | HidNpadStyleTag_NpadJoyLeft)) one("Joy-Con (L)", a);
            if (st & (HidNpadStyleTag_NpadHandheld | HidNpadStyleTag_NpadJoyDual | HidNpadStyleTag_NpadJoyRight)) one("Joy-Con (R)", b);
        }
    }
    return r;
}

// ---- handing over ------------------------------------------------------

bool SwitchSystem::launch_native(uint64_t id, const std::string &user, std::string &err) {
    AccountUid u;
    if (!parse(user, u)) { err = "user"; return false; }
    Result rc = nsCheckApplicationLaunchVersion(id);
    if (R_SUCCEEDED(rc)) rc = send(SystemMessage::SetSelectedUser, [&](Writer &w) { w.Push(u); });
    if (R_SUCCEEDED(rc)) rc = send(SystemMessage::LaunchApplication, [&](Writer &w) { w.Push(id); });
    if (R_FAILED(rc)) { err = code(rc); return false; }
    send(SystemMessage::TerminateMenu);
    return true;
}

bool SwitchSystem::launch_nro(const std::string &path, const std::string &argv, std::string &err) {
    if (path.size() >= ul::loader::NroPathSize || argv.size() >= ul::loader::NroArgvSize) { err = "path"; return false; }
    // target_once: return to VERTEX afterwards instead of chain loading.
    auto t = std::make_unique<ul::loader::TargetInput>(ul::loader::TargetInput::Create(path, argv, true, std::string("")));
    Result rc = send(SystemMessage::LaunchHomebrewLibraryApplet, [&](Writer &w) { w.PushData(t.get(), sizeof *t); });
    if (R_FAILED(rc)) { err = code(rc); return false; }
    send(SystemMessage::TerminateMenu);
    return true;
}

bool SwitchSystem::launch_application(const std::string &path, const std::string &argv, const std::vector<uint64_t> &hosts, const std::string &user, bool wide, std::string &err) {
    if (path.size() >= ul::loader::NroPathSize || argv.size() >= ul::loader::NroArgvSize) { err = "path"; return false; }
    AccountUid u;
    if (!parse(user, u)) { err = "user"; return false; }
    u64 host = 0; Result rc = 1;
    for (auto id : hosts) {
        if (R_SUCCEEDED(rc = nsCheckApplicationLaunchVersion(id))) { host = id; break; }
        UL_LOG_WARN("Launch version check of %016lX: %s", id, code(rc).c_str());
    }
    // The check is about the game, which does not run here: only its process is
    // used. Whether the title may start is still decided by Horizon.
    if (!host && !hosts.empty()) host = hosts[0];
    if (!host) { err = code(rc); return false; }
    UL_LOG_INFO("Starting '%s' in place of %016lX", path.c_str(), host);
    auto t = std::make_unique<ul::loader::TargetInput>(ul::loader::TargetInput::Create(path, argv, true, std::string("")));
    rc = send(SystemMessage::SetSelectedUser, [&](Writer &w) { w.Push(u); });
    if (R_SUCCEEDED(rc)) rc = send(SystemMessage::LaunchHomebrewApplication, [&](Writer &w) { w.PushData(t.get(), sizeof *t); w.Push(host); w.Push(u32(wide)); });
    if (R_FAILED(rc)) { err = code(rc); return false; }
    send(SystemMessage::TerminateMenu);
    return true;
}

// The home menu process notes the result of every failed start in its log.
std::string SwitchSystem::launch_failure() {
    std::string log;
    if (!vertex::read_file("sdmc:/vertex/system/log_uSystem.log", log, 4u << 20)) return "";
    std::string r;
    for (std::string key : {"Unable to launch homebrew as application: ", "terminated with result "}) {
        auto at = log.rfind(key);
        if (at == log.npos || at + 4096 < log.size()) continue;
        r = log.substr(at + key.size(), log.find_first_of("\r\n", at) - at - key.size());
        break;
    }
    return r.size() < 40 ? r : "";
}

// The applet manager moves the game to the front and ends the shell.
bool SwitchSystem::resume() { return R_SUCCEEDED(send(SystemMessage::ResumeApplication)); }
bool SwitchSystem::close_suspended() { if (R_FAILED(send(SystemMessage::TerminateApplication))) return false; suspended_ = 0; return true; }

bool SwitchSystem::open(External e) {
    Result rc = 1;
    switch (e) {
    case External::NetConnect: rc = send(SystemMessage::OpenNetConnect); break;
    case External::AddUser: rc = send(SystemMessage::OpenAddUser); break;
    case External::UserPage: rc = accountUidIsValid(&st_.selected_user) ? send(SystemMessage::OpenUserPage) : send(SystemMessage::OpenAddUser); break;
    case External::Album: rc = send(SystemMessage::OpenAlbum); break;
    case External::MiiEdit: rc = send(SystemMessage::OpenMiiEdit); break;
    case External::ButtonMapping: {
        u32 style = 0; HidNpadJoyHoldType hold{};
        rc = hidGetSupportedNpadStyleSet(&style);
        if (R_SUCCEEDED(rc)) rc = hidGetNpadJoyHoldType(&hold);
        if (R_SUCCEEDED(rc)) rc = send(SystemMessage::OpenControllerKeyRemapping, [&](Writer &w) { w.Push(style); w.Push(hold); });
    }
    }
    if (R_FAILED(rc)) return false;
    send(SystemMessage::TerminateMenu);
    return true;
}

void SwitchSystem::pair_controllers() {
    HidLaControllerSupportArg a;
    hidLaCreateControllerSupportArg(&a);
    hidLaShowControllerSupportForSystem(nullptr, &a, true);
}

void SwitchSystem::power(Power p) { send(SystemMessage::VertexPowerAction, [&](Writer &w) { w.Push(u32(p)); }); }
void SwitchSystem::report_healthy() { send(SystemMessage::VertexReportShellHealthy); }
void SwitchSystem::set_brightness(float v) { if (lbl_) { lblSetCurrentBrightnessSetting(v); lblApplyCurrentBrightnessSettingToBacklight(); lblSaveCurrentSetting(); } }
void SwitchSystem::set_auto_brightness(bool on) { if (lbl_) { if (on) lblEnableAutoBrightnessControl(); else lblDisableAutoBrightnessControl(); lblSaveCurrentSetting(); } }
void SwitchSystem::set_volume(float v) { if (audctl_) audctlSetSystemOutputMasterVolume(v); }
void SwitchSystem::set_wireless(bool on) { nifmSetWirelessCommunicationEnabled(on); }
void SwitchSystem::keep_awake(bool on) { appletSetAutoSleepDisabled(on); }

bool SwitchSystem::create_big_file(const std::string &path, uint64_t size) {
    auto *fs = fsdevGetDeviceFileSystem("sdmc");
    auto c = path.find(':');
    if (!fs || c == path.npos) return false;
    char p[FS_MAX_PATH] = {};
    snprintf(p, sizeof p, "%s", path.c_str() + c + 1);
    // Horizon splits the file itself, which works on FAT32 and exFAT.
    return R_SUCCEEDED(fsFsCreateFile(fs, p, s64(size), FsCreateOption_BigFile));
}

namespace {
CURL *https_request(const std::string &url) {
    auto *c = url.compare(0, 8, "https://") ? nullptr : curl_easy_init();
    if (!c) return nullptr;
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, "VERTEX");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTPS));
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, long(CURLPROTO_HTTPS));
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, curl_progress);
    return c;
}
struct Download { FILE *f; uint64_t done; const std::function<bool(uint64_t)> &progress; };
size_t curl_to_file(char *p, size_t s, size_t n, void *user) {
    auto &d = *static_cast<Download *>(user);
    size_t k = fwrite(p, 1, s * n, d.f);
    d.done += k;
    return k == s * n && d.progress(d.done) ? k : 0;
}
}

bool SwitchSystem::http_get(const std::string &url, std::string &out, size_t limit) {
    auto *c = https_request(url);
    if (!c) return false;
    out.clear();
    std::pair<std::string *, size_t> dst{&out, limit};
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, curl_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &dst);
    bool ok = curl_easy_perform(c) == CURLE_OK;
    curl_easy_cleanup(c);
    return ok;
}

bool SwitchSystem::http_download(const std::string &url, const std::string &path, const std::function<bool(uint64_t)> &progress) {
    auto *c = https_request(url);
    if (!c) return false;
    Download d{fopen(path.c_str(), "wb"), 0, progress};
    if (!d.f) { curl_easy_cleanup(c); return false; }
    setvbuf(d.f, nullptr, _IOFBF, 1 << 20);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1000L);          // no overall limit, but a dead connection ends
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 256L * 1024);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, curl_to_file);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &d);
    bool ok = curl_easy_perform(c) == CURLE_OK;
    ok = fclose(d.f) == 0 && ok;
    curl_easy_cleanup(c);
    return ok;
}

// ---- sound ---------------------------------------------------------------
// Four blocks of 512 frames are queued, about 43 ms (Audio::kLatency).

void SwitchSystem::audio_thread(void *self) {
    auto &s = *static_cast<SwitchSystem *>(self);
    constexpr size_t kFrames = 512, kBuffers = 4;
    alignas(0x1000) static u8 mem[kBuffers][0x1000];
    static AudioOutBuffer buf[kBuffers];
    auto fill = [&](AudioOutBuffer &b) { s.pull_(static_cast<int16_t *>(b.buffer), kFrames); audoutAppendAudioOutBuffer(&b); };
    for (size_t i = 0; i < kBuffers; i++) {
        buf[i] = {};
        buf[i].buffer = mem[i]; buf[i].buffer_size = sizeof mem[i]; buf[i].data_size = kFrames * 4;
        fill(buf[i]);
    }
    while (s.audio_run_) {
        AudioOutBuffer *done = nullptr; u32 n = 0;
        // Times out while the console sleeps.
        if (R_FAILED(audoutWaitPlayFinish(&done, &n, 100'000'000))) { svcSleepThread(5'000'000); continue; }
        for (; n && done; n = 0, audoutGetReleasedAudioOutBuffer(&done, &n)) fill(*done);
    }
}

void SwitchSystem::start_audio(std::function<void(int16_t *, size_t)> pull) {
    if (audio_run_ || R_FAILED(audoutInitialize())) return;
    pull_ = std::move(pull);
    audio_run_ = true;
    // Away from the core that draws, and ahead of the worker threads.
    bool ok = R_SUCCEEDED(audoutStartAudioOut());
    if (ok && R_FAILED(threadCreate(&audio_t_, audio_thread, this, nullptr, 0x20000, 0x2B, 1)))
        ok = R_SUCCEEDED(threadCreate(&audio_t_, audio_thread, this, nullptr, 0x20000, 0x2B, -2));
    if (ok && R_FAILED(threadStart(&audio_t_))) { threadClose(&audio_t_); ok = false; }
    if (!ok) { audio_run_ = false; audoutExit(); }
}

void SwitchSystem::stop_audio() {
    if (!audio_run_.exchange(false)) return;
    threadWaitForExit(&audio_t_);
    threadClose(&audio_t_);
    audoutStopAudioOut();
    audoutExit();
}

}
