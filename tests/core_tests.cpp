// Unit tests with synthetic files. No copyrighted data is used or needed.
#include <vertex/importer.hpp>
#include <vertex/launch.hpp>
#include <vertex/report.hpp>
#include <vertex/update.hpp>
#include <vertex/util.hpp>
#include <vertex/webserver.hpp>
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <functional>
#include <sys/socket.h>
#include <unistd.h>
#include <zlib.h>

#include <cstdlib>
#include <new>

// The console menu runs with little memory. Large blocks fail when a test asks for it.
static std::atomic<size_t> largest_block{SIZE_MAX};
void *operator new(size_t n) { if (n > largest_block) throw std::bad_alloc(); if (void *p = malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return n > largest_block ? nullptr : malloc(n ? n : 1); }
void operator delete(void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }

using namespace vertex;
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

using S = std::string;
static S tmp;
static S put(const S &name, const S &data) { auto p = tmp + "/" + name; FILE *f = fopen(p.c_str(), "wb"); fwrite(data.data(), 1, data.size(), f); fclose(f); return p; }
static void poke(S &s, size_t at, const S &v) { if (s.size() < at + v.size()) s.resize(at + v.size()); s.replace(at, v.size(), v); }
static S le(uint64_t v, int n) { S s; for (int i = 0; i < n; i++) s += char(v >> (8 * i)); return s; }

static S gb(bool color, const S &title = "TESTGAME") { S r(0x8000, 0); poke(r, 0x104, S("\xCE\xED\x66\x66", 4)); poke(r, 0x134, title); if (color) r[0x143] = char(0x80); uint8_t x = 0; for (int i = 0x134; i <= 0x14c; i++) x = x - uint8_t(r[i]) - 1; r[0x14d] = x; return r; }
static S gba() { S r(0x1000, 0); poke(r, 4, S("\x24\xFF\xAE\x51", 4)); poke(r, 0xa0, "TESTADV"); poke(r, 0xac, "ABCE"); r[0xb2] = char(0x96); uint8_t x = 0; for (int i = 0xa0; i < 0xbd; i++) x -= uint8_t(r[i]); r[0xbd] = char(x - 0x19); return r; }
static S snes(bool copier) { S r(0x80000, 0); poke(r, 0x7fc0, "SUPER TEST           "); r[0x7fd5] = 0x20; r[0x7fd7] = 9; poke(r, 0x7fdc, S("\x34\x12\xCB\xED", 4)); return copier ? S(512, 0) + r : r; }
static S iso(const S &sys, const S &cnf, bool raw = false) {
    S d(2048 * 24, 0);
    poke(d, 16 * 2048, S("\x01" "CD001\x01\0", 8)); poke(d, 16 * 2048 + 8, sys + S(32 - sys.size(), ' ')); poke(d, 16 * 2048 + 156 + 2, le(18, 4));
    S e(48, 0); e[0] = 48; poke(e, 2, le(20, 4)); e[32] = 12; poke(e, 33, "SYSTEM.CNF;1"); poke(d, 18 * 2048, e); poke(d, 20 * 2048, cnf);
    if (!raw) return d;
    S r; for (int i = 0; i < 24; i++) { S s(2352, 0); poke(s, 0, S("\0\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\0", 12)); s[15] = 2; poke(s, 24, d.substr(i * 2048, 2048)); r += s; } return r;
}
static S zip(std::vector<std::pair<S, S>> files, bool forged = false) {
    S out, cd;
    for (auto &[n, d] : files) {
        uint32_t crc = crc32(0, reinterpret_cast<const Bytef *>(d.data()), d.size()), off = out.size();
        S z(compressBound(d.size()) + 32, 0); z_stream s{}; deflateInit2(&s, 9, Z_DEFLATED, -15, 8, 0); s.next_in = (Bytef *)d.data(); s.avail_in = d.size(); s.next_out = (Bytef *)z.data(); s.avail_out = z.size(); deflate(&s, Z_FINISH); z.resize(s.total_out); deflateEnd(&s);
        S c = le(8, 2) + le(0, 4) + le(crc, 4) + le(z.size(), 4) + le(forged ? 0xF0000000u : d.size(), 4) + le(n.size(), 2) + le(0, 2);
        out += S("PK\3\4") + le(20, 2) + le(0, 2) + c + n + z;
        cd += S("PK\1\2") + le(20, 2) + le(20, 2) + le(0, 2) + c + le(0, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(off, 4) + n;
    }
    return out + cd + S("PK\5\6") + le(0, 4) + le(files.size(), 2) + le(files.size(), 2) + le(cd.size(), 4) + le(out.size(), 4) + le(0, 2);
}
static S pfs0(const S &tik) { S names = "abc.nca" + S(1, 0) + tik + S(1, 0); return "PFS0" + le(2, 4) + le(names.size(), 4) + le(0, 4) + S(48, 0) + names; }
static Identification id(const S &n, const S &d) { return identify(put("probe", d), n); }

static void test_identify() {
    CHECK(id("x.bin", S("NES\x1a", 4) + S(40000, 1)).platform == Platform::NES);          // wrong extension
    CHECK(id("a.gb", gb(false)).platform == Platform::GB); CHECK(id("a.gb", gb(true)).platform == Platform::GBC);
    CHECK(id("a.gb", gb(false)).internal_title == "TESTGAME");
    auto a = id("a.gba", gba()); CHECK(a.platform == Platform::GBA && a.serial == "ABCE" && a.by_content && a.crc32);
    auto s1 = id("a.sfc", snes(false)), s2 = id("a.smc", snes(true));
    CHECK(s1.platform == Platform::SNES && s1.internal_title == "SUPER TEST"); CHECK(s1.crc32 == s2.crc32);
    S md(0x10000, 0); poke(md, 0x100, "SEGA MEGA DRIVE "); poke(md, 0x150, "TEST   GAME"); auto m = id("a.bin", md); CHECK(m.platform == Platform::MegaDrive && m.internal_title == "TEST GAME");
    poke(md, 0x100, "SEGA 32X        "); CHECK(id("a.32x", md).platform == Platform::Sega32X);
    S sms(0x8000, 0); poke(sms, 0x7ff0, "TMR SEGA"); sms[0x7fff] = 0x4c; CHECK(id("a.sms", sms).platform == Platform::MasterSystem); sms[0x7fff] = 0x6c; CHECK(id("a.bin", sms).platform == Platform::GameGear);
    CHECK(id("a.z64", S("\x80\x37\x12\x40", 4) + S(5000, 0)).platform == Platform::N64); CHECK(id("a.v64", S("\x37\x80\x40\x12", 4) + S(5000, 0)).platform == Platform::N64);
    S nds(0x400, 0); poke(nds, 0xc0, S("\x24\xFF\xAE\x51", 4)); poke(nds, 0x15c, S("\x56\xCF", 2)); CHECK(id("a.nds", nds).platform == Platform::NDS);
    CHECK(id("a.iso", iso("PLAYSTATION", "BOOT = cdrom:\\SLES_012.34;1")).platform == Platform::PS1); CHECK(id("a.iso", iso("PLAYSTATION", "BOOT = cdrom:\\SLES_012.34;1")).serial == "SLES_012.34");
    CHECK(id("a.bin", iso("PLAYSTATION", "BOOT = cdrom:\\A", true)).platform == Platform::PS1);
    CHECK(id("a.iso", iso("PLAYSTATION", "BOOT2 = cdrom0:\\SLES_500.00;1")).platform == Platform::PS2); CHECK(id("a.iso", iso("PSP GAME", "")).platform == Platform::PSP);
    CHECK(id("a.iso", S("SEGADISCSYSTEM  ") + S(4096, 0)).platform == Platform::SegaCD); CHECK(id("a.iso", S("SEGA SEGASATURN ") + S(4096, 0)).platform == Platform::Saturn);
    S gc(0x500, 0); poke(gc, 0x1c, S("\xC2\x33\x9F\x3D", 4)); CHECK(id("a.iso", gc).platform == Platform::GameCube); S wii(0x500, 0); poke(wii, 0x18, S("\x5D\x1C\x9E\xA3", 4)); CHECK(id("a.iso", wii).platform == Platform::Wii);
    auto chd = id("a.chd", "MComprHD" + S(200, 0)); CHECK(chd.ambiguous() && !chd.ok());
    auto bin = id("a.bin", S(200000, 3)); CHECK(bin.ambiguous());
    CHECK(id("a.txt", "hello world").error == "unknown_format"); CHECK(id("a.nes", "").error == "empty_file");
    auto b = id("a.nsp", pfs0("0100000000010000000000000000000b.tik")), u = id("a.nsp", pfs0("0100000000010800000000000000000b.tik")), d = id("a.nsp", pfs0("0100000000011001000000000000000b.tik"));
    CHECK(b.switch_content == SwitchContent::Base); CHECK(u.switch_content == SwitchContent::Update); CHECK(d.switch_content == SwitchContent::AddOn);
    auto z = id("a.zip", zip({{"Game.gba", gba()}, {"read.txt", "hi"}})); CHECK(z.platform == Platform::GBA && z.crc32 == a.crc32 && z.inner_name == "Game.gba");
    {   // A zipped DS game of 64 MiB, as sent to alpha.3 on the console.
        S big(64u << 20, 0); uint32_t x = 1; for (size_t i = 0; i < big.size(); i += 64) { x = x * 1664525 + 1013904223; big[i] = char(x >> 9); }
        poke(big, 0xc0, S("\x24\xFF\xAE\x51", 4)); poke(big, 0x15c, S("\x56\xCF", 2));
        auto crc = uint32_t(crc32(0, reinterpret_cast<const Bytef *>(big.data()), uInt(big.size()))); auto packed = zip({{"Big.nds", big}}); put("big.zip", packed);
        auto at = packed.size() / 2; packed[at] ^= 0x55; put("bad.zip", packed);
        largest_block = 20u << 20;
        try { auto b = identify(tmp + "/big.zip", "big.zip"); CHECK(b.platform == Platform::NDS && b.crc32 == crc && b.inner_name == "Big.nds"); CHECK(identify(tmp + "/bad.zip", "bad.zip").error == "damaged_archive"); }
        catch (const std::bad_alloc &) { CHECK(!"out of memory"); }
        largest_block = SIZE_MAX;
    }
    CHECK(id("a.zip", zip({{"../../evil.gba", gba()}})).error == "unsafe_archive"); CHECK(id("a.zip", zip({{"/abs.gba", gba()}})).error == "unsafe_archive"); CHECK(id("a.zip", zip({{"x\\..\\..\\y.gba", gba()}})).error == "unsafe_archive");
    CHECK(id("a.zip", zip({{"bomb.gba", S(1000, 0)}}, true)).error == "unsafe_archive"); CHECK(id("a.zip", zip({{"1.gb", gb(false)}, {"2.gb", gb(true)}})).error == "multiple_roms_in_archive");
    CHECK(id("a.zip", zip({{"201-p1.p1", "a"}, {"201-c1.c1", "b"}})).platform == Platform::NeoGeo); CHECK(id("a.zip", zip({{"epr-1.6b", "a"}, {"mpr-2.11", "b"}})).platform == Platform::Arcade);
    CHECK(id("a.wux", "WUX0" + S(200, 0)).platform == Platform::WiiU); CHECK(id("a.wua", S(400, 1) + S("\x16\x9f\x52\xd6", 4)).platform == Platform::WiiU); CHECK(id("a.cdi", S(2 << 20, 5)).platform == Platform::Dreamcast);
    CHECK(id("a.gcz", S("\x01\xc0\x0b\xb1\0\0\0\0", 8) + S(200, 0)).platform == Platform::GameCube); CHECK(id("a.cia", S("\x20\x20\0\0\0\0", 6) + S(5000, 0)).error == "cia_unsupported");
    // Truncations and random damage must never crash (run under ASan/UBSan).
    std::vector<S> seeds{gb(true), gba(), snes(true), iso("PLAYSTATION", "BOOT = cdrom:\\A", true), iso("PSP GAME", ""), zip({{"Game.gba", gba()}}), pfs0("0100000000010000000000000000000b.tik"), S("\0PBP", 4) + S(300, 1), "CISO" + S(300, 2)};
    uint32_t rng = 1; auto next = [&] { rng = rng * 1664525 + 1013904223; return rng >> 8; };
    for (auto &s : seeds) for (int i = 0; i < 250; i++) { S x = s.substr(0, i % 5 == 0 ? next() % s.size() : s.size()); for (int k = 0; k < 6 && !x.empty(); k++) x[i % 2 ? next() % x.size() : next() % std::min<size_t>(x.size(), 512)] = char(next()); id(i % 3 ? "f.bin" : "f.iso", x); }
    CHECK(true);
}

static void test_names() {
    for (S n : {"../../atmosphere/x.nes", "..\\..\\x.nes", "C:\\x.nes", "/x.nes"}) CHECK(safe_component(n) == "x.nes");
    CHECK(safe_component("..").empty()); CHECK(safe_component("...").empty()); CHECK(safe_component("").empty()); CHECK(safe_component("a\nb.gb") == "ab.gb"); CHECK(safe_component(S(500, 'a') + ".gba").size() < 200); CHECK(extension(safe_component(S(500, 'a') + ".gba")) == "gba");
    CHECK(display_title("Legend of Zelda, The - A Link to the Past (Europe).sfc") == "The Legend of Zelda - A Link to the Past"); CHECK(display_title("Tetris (World) (Rev 1).gb") == "Tetris"); CHECK(display_title("(x).gb") == "(x)");
    auto r = sheet_references("FILE \"Track 01.bin\" BINARY\r\n  TRACK 01\r\nfile b.bin BINARY\n", "cue"); CHECK(r.size() == 2 && r[0] == "Track 01.bin" && r[1] == "b.bin");
}

static void test_library() {
    Paths p{tmp + "/lib"}; CHECK(p.create());
    Library l(p); CHECK(l.load());
    GameDb db; Importer imp(l, db);
    auto r = imp.import_file(put("up1", gba()), "../../My Game, The (Europe).gba");
    CHECK(r.status == ImportStatus::Added); auto g = l.find(r.game_id); CHECK(g && g->title == "The My Game" && exists(p.games() + "/gba/My Game, The (Europe).gba"));
    CHECK(imp.import_file(put("up2", gba()), "copy.gba").status == ImportStatus::Duplicate); CHECK(exists(tmp + "/up2"));
    CHECK(imp.import_file(put("up3", S(200000, 3)), "homebrew.bin").status == ImportStatus::NeedsPlatform); CHECK(imp.import_file(tmp + "/up3", "homebrew.bin", Platform::MegaDrive).status == ImportStatus::Added);
    CHECK(imp.import_file(put("up4", gb(false)), "x.gb", Platform::PS1).ident.platform == Platform::GB);
    CHECK(imp.import_file(put("up5", pfs0("0100000000010000000000000000000b.tik")), "x.nsp").error == "switch_package_unsupported");
    CHECK(imp.import_file(put("up6", "bios"), "BIOS_cd_e.BIN").status == ImportStatus::BiosAdded); CHECK(exists(p.bios() + "/bios_CD_E.bin"));
    make_dirs(tmp + "/set"); put("set/Disc.cue", "FILE \"Disc.bin\" BINARY\n"); CHECK(imp.import_disc_set(tmp + "/set", "Disc").status == ImportStatus::Staged);
    put("set/Disc.bin", iso("PLAYSTATION", "BOOT = cdrom:\\A", true)); auto d = imp.import_disc_set(tmp + "/set", "Disc"); CHECK(d.status == ImportStatus::Added); auto dg = l.find(d.game_id); CHECK(dg && dg->platform == Platform::PS1 && dg->file == "ps1/Disc/Disc.cue");
    make_dirs(tmp + "/set2"); put("set2/E.cue", "FILE \"../../x.bin\" BINARY\n"); CHECK(imp.import_disc_set(tmp + "/set2", "E").error == "unsafe_sheet");
    Library l2(p); CHECK(l2.load() && l2.all().size() == l.all().size());
    // Interrupted save: only the backup is left.
    rename(p.library_file().c_str(), (p.library_file() + ".x").c_str()); Library l3(p); l3.load(); CHECK(l3.all().size() >= l.all().size() - 1); rename((p.library_file() + ".x").c_str(), p.library_file().c_str());
    write_file_atomic(tmp + "/lib/evil", "x"); auto evil = *g; evil.id = "evil"; evil.file = "../evil"; CHECK(!l.upsert(evil));
    Game n; n.id = "sw-1"; n.platform = Platform::Switch; n.title = "Native"; n.title_id = 1; l.set_native_games({n}); CHECK(!l.remove("sw-1") && l.find("sw-1"));
    Query q; q.vendor = "PlayStation"; CHECK(l.query(q, {}).size() == 1); Query s; s.search = "my GAME"; CHECK(l.query(s, {}).size() == 1);
    Profile pr(p, "u1"); pr.stats(g->id) = {500, 42, 3, true}; CHECK(pr.save()); Profile pr2(p, "u1"); pr2.load(); CHECK(pr2.stats(g->id).seconds == 42 && pr2.stats(g->id).favorite); Query f; f.favorites_only = true; CHECK(l.query(f, pr2.all()).size() == 1); CHECK(l.query({}, pr2.all())[0].id == g->id);
    // launching
    Settings st; CHECK(plan_launch(p, *g, st, "u1").error == LaunchError::CoreMissing); write_file_atomic(p.cores() + "/mgba_libretro_libnx.nro", "x"); auto lp = plan_launch(p, *g, st, "u1");
    CHECK(lp.error == LaunchError::None && lp.argv.find("My Game, The (Europe).gba\"") != S::npos && exists(p.state() + "/retroarch.cfg")); CHECK(plan_launch(p, n, st, "u1").native);
    Game cd = *dg; cd.platform = Platform::SegaCD; write_file_atomic(p.cores() + "/genesis_plus_gx_libretro_libnx.nro", "x"); CHECK(plan_launch(p, cd, st, "u1").error == LaunchError::None); remove_tree(p.bios() + "/bios_CD_E.bin"); CHECK(plan_launch(p, cd, st, "u1").error == LaunchError::BiosMissing);
    // emulators with their own folder next to /vertex
    Game wii = *g; wii.platform = Platform::WiiU; CHECK(plan_launch(p, wii, st, "u1").error == LaunchError::CoreMissing); make_dirs(p.emulators());
    for (auto n : {"cemu", "yadokari", "yabasanshiro"}) write_file_atomic(p.emulators() + "/" + n + ".nro", "x");
    { Game x = wii; x.file = "wiiu/A.wux"; make_dirs(p.games() + "/wiiu"); write_file_atomic(p.games() + "/wiiu/A.wux", "x"); auto keys = p.card() + "/switch/cemu/keys.txt"; make_dirs(p.card() + "/switch/cemu"); auto e = [&] { return plan_launch(p, x, st, "u1").error; };
      CHECK(e() == LaunchError::KeyMissing); write_file_atomic(keys, "# note\r\n541b9889519b27d363cd21604b97c67a # example\r\n"); CHECK(e() == LaunchError::KeyMissing);
      write_file_atomic(keys, "541b9889519b27d363cd21604b97c67a\r\n00112233-44556677 8899AABB_CCDDEEFF # disc\r\n"); CHECK(e() == LaunchError::None); remove_tree(keys); write_file_atomic(p.games() + "/wiiu/A.key", "x"); CHECK(e() == LaunchError::None);
      write_file_atomic(keys, "SECRETKEY"); write_file_atomic(p.card() + "/switch/cemu/last-core-error.log", "stage=window\ndetail=no launchable title was found\ninherited_heap=1\n"); CHECK(emulator_error(p, Platform::WiiU) == "window: no launchable title was found"); CHECK(emulator_error(p, Platform::N3DS).empty());
      make_dirs(p.root + "/system"); write_file_atomic(p.root + "/system/log_uSystem.log", S(100000, 'a') + "END"); auto logs = collect_logs(p); CHECK(logs.find("no launchable title") != S::npos && logs.find("END") != S::npos && logs.find("SECRETKEY") == S::npos && logs.size() < 40000); }
    auto wp = plan_launch(p, wii, st, "u1"); CHECK(wp.error == LaunchError::None && wp.application && wp.standalone && wp.wide && wp.argv.find("cemu.nro\" -g \"") != S::npos);
    Game sat = *g; sat.platform = Platform::Saturn; CHECK(plan_launch(p, sat, st, "u1").error == LaunchError::BiosMissing); CHECK(imp.import_file(put("b1", S(1000, 1)), "SEGA_101.bin").status == ImportStatus::BiosAdded);
    auto sp = plan_launch(p, sat, st, "u1"); CHECK(sp.error == LaunchError::None && !sp.wide && sp.argv.find("\" --game \"") != S::npos && exists(tmp + "/switch/yabasanshiro/bios/sega_101.bin"));
    S rom0(4 << 20, 0); poke(rom0, 0x2700, S("RESET\0\0\0\0\0", 10)); poke(rom0, 0x2710, "ROMDIR"); Game p2 = *g; p2.platform = Platform::PS2; CHECK(plan_launch(p, p2, st, "u1").error == LaunchError::BiosMissing);
    CHECK(imp.import_file(put("b2", rom0), "my ps2.bin").status == ImportStatus::BiosAdded); CHECK(exists(p.bios() + "/ps2/my ps2.bin")); CHECK(plan_launch(p, p2, st, "u1").error == LaunchError::None && exists(tmp + "/switch/yadokari/bios/my ps2.bin"));
    CHECK(imp.import_file(put("b3", "x"), "dc_boot.bin").status == ImportStatus::BiosAdded && exists(p.bios() + "/dc/dc_boot.bin"));
    Game ds = *g; ds.platform = Platform::NDS; write_file_atomic(p.cores() + "/melonds_libretro_libnx.nro", "x"); auto np = plan_launch(p, ds, st, "u1"); CHECK(np.error == LaunchError::None && np.application && !np.standalone); st.nds_turbo = true; CHECK(plan_launch(p, ds, st, "u1").error == LaunchError::CoreMissing);
    // every system but the unknown one has an emulator, and every emulator name is used
    for (auto &i : all_platforms()) CHECK(i.id == Platform::Unknown || i.id == Platform::Switch || *i.core); for (size_t i = 0; i < all_platforms().size(); i++) CHECK(size_t(all_platforms()[i].id) == i);
    // arcade sets keep their name
    auto az = zip({{"201-p1.p1", "a"}, {"201-c1.c1", "b"}}); auto ar = imp.import_file(put("z1", az), "MSLUG.zip"); CHECK(ar.status == ImportStatus::Added && exists(p.games() + "/neogeo/mslug.zip")); CHECK(imp.import_file(put("z2", az), "mslug.zip").status == ImportStatus::Duplicate);
    CHECK(l.remove(d.game_id) && !exists(p.games() + "/ps1/Disc") && exists(p.games() + "/ps1")); CHECK(l.remove(g->id) && !exists(p.games() + "/gba/My Game, The (Europe).gba") && exists(p.games() + "/gba"));
    CHECK(begin_session(p, {"a", "b", 7})); auto ss = take_session(p); CHECK(ss && ss->game == "a" && ss->started == 7); CHECK(!take_session(p));
    st.crt_filter = true; st.accent = 0x123456; CHECK(st.save(p)); Settings st2; st2.load(p); CHECK(st2.crt_filter && st2.accent == 0x123456);
}

struct Http { int code = 0; S head, body; };
static uint16_t port; static S cookie;
static Http http(const S &m, const S &path, const S &body = "", S extra = "", S host = "", bool origin = true, size_t cut = S::npos) {
    int fd = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); Http h;
    if (connect(fd, (sockaddr *)&a, sizeof a)) { close(fd); return h; }
    if (host.empty()) host = "127.0.0.1:" + std::to_string(port);
    S r = m + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\n" + (origin ? "Origin: http://" + host + "\r\n" : "") + "Connection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n" + (cookie.empty() ? "" : "Cookie: " + cookie + "\r\n") + extra + "\r\n" + body.substr(0, cut);
    send(fd, r.data(), r.size(), MSG_NOSIGNAL); if (cut != S::npos) { usleep(50000); close(fd); return h; }
    S in; char b[4096]; ssize_t k; while ((k = recv(fd, b, sizeof b, 0)) > 0) in.append(b, k); close(fd);
    auto p = in.find("\r\n\r\n"); if (p != S::npos) { h.code = atoi(in.c_str() + 9); h.head = in.substr(0, p); h.body = in.substr(p + 4); } return h;
}
static S field(const S &j, const S &k) { auto p = j.find("\"" + k + "\":\""); if (p == S::npos) return ""; p += k.size() + 4; return j.substr(p, j.find('"', p) - p); }

// 7z files come ready made, since the SDK subset cannot write them: tests/data/make_archives.py
static void test_archives() {
    Paths p{tmp + "/arc"}; p.create(); Library l(p); GameDb db; Importer imp(l, db);
    auto ncsd = [](bool open, size_t size) { S d(size, 0); uint32_t x = 5; for (auto &c : d) { x = x * 1664525 + 1013904223; c = char(x >> 28); } poke(d, 0x100, "NCSD"); poke(d, 0x120, le(0x20, 4)); poke(d, 0x4100, "NCCH"); d[0x418f] = open ? 4 : 0; return d; };
    auto send = [&](const S &name, const S &data, Platform f = Platform::Unknown) { auto t = put("up.part", data); auto r = imp.import_file(t, name, f); CHECK(!exists(t + ".game")); return r; };
    auto stored = [&](const ImportResult &r) { S b; auto g = l.find(r.game_id); if (g) read_file(p.games() + "/" + g->file, b); return b; };
    auto game = ncsd(true, 300000), locked = ncsd(false, 300000);
    auto r = send("Kart.cci", game); CHECK(r.status == ImportStatus::Added && l.find(r.game_id)->platform == Platform::N3DS); l.remove(r.game_id);
    CHECK(send("Kart.3ds", locked).error == "encrypted_3ds"); CHECK(send("Kart.3ds", locked, Platform::N3DS).error == "encrypted_3ds"); CHECK(send("Kart.zip", zip({{"Kart.3ds", locked}})).error == "encrypted_3ds");
    r = send("Any Name.zip", zip({{"readme.txt", "hi"}, {"dir/Kart 7 (Europe).cci", game}})); CHECK(r.status == ImportStatus::Added && stored(r) == game && l.find(r.game_id)->file == "3ds/Kart 7 (Europe).cci" && !exists(tmp + "/up.part")); l.remove(r.game_id);
    CHECK(send("a.zip", zip({{"a.cci", game}, {"b.cci", game}})).error == "multiple_roms_in_archive"); CHECK(send("a.zip", zip({{"a.cue", "FILE"}, {"a.bin", "x"}})).error == "unpack_first"); CHECK(send("a.rar", S("Rar!\x1a\x07\x01\0", 8) + S(99, 1)).error == "rar_unsupported");
    imp.free_space = [] { return uint64_t(1000); }; CHECK(send("a.zip", zip({{"a.cci", game}})).error == "no_space"); imp.free_space = nullptr;
    imp.go_on = [] { return false; }; CHECK(send("a.zip", zip({{"a.cci", game}})).error == "stopped"); imp.go_on = nullptr;
    S dir = TEST_DATA;
    for (auto n : {"lzma2.7z", "lzma.7z", "copy.7z", "solid.7z"}) {
        S a; CHECK(read_file(dir + "/" + n, a)); r = send(n, a); auto g = l.find(r.game_id);
        CHECK(r.status == ImportStatus::Added && g && g->platform == Platform::N3DS && g->file == "3ds/Kärt 7.cci"); auto b = stored(r); CHECK(b.size() == 262144 && b.compare(0x100, 4, "NCSD") == 0 && uint8_t(b.back()) == 0x5a); l.remove(r.game_id);
        uint32_t x = 9; for (int k = 0; k < 250; k++) { S c = a; for (int q = 0; q < 3; q++) { x = x * 1664525 + 1013904223; size_t at = (x >> 4) % (k & 1 ? c.size() : std::min<size_t>(c.size(), 200)); if (k % 3 == 0) at = c.size() - 1 - at % 200; c[at] = char(x >> 20); } auto q = send("f.7z", c); if (q.status == ImportStatus::Added) l.remove(q.game_id); }
    }
    S a; read_file(dir + "/unknown.7z", a); r = send("Kart.7z", a); CHECK(r.status == ImportStatus::NeedsPlatform && std::count(r.candidates.begin(), r.candidates.end(), Platform::N3DS) == 1 && std::count(r.candidates.begin(), r.candidates.end(), Platform::WiiU) == 1); r = send("Kart.7z", a, Platform::N3DS); CHECK(r.status == ImportStatus::Added && l.find(r.game_id)->platform == Platform::N3DS);
    read_file(dir + "/nds.7z", a); r = send("DS.7z", a); CHECK(r.status == ImportStatus::Added && l.find(r.game_id)->platform == Platform::NDS);
    for (auto n : {"bcj2.7z", "locked.7z"}) { read_file(dir + "/" + n, a); CHECK(send(n, a).error == "unpack_first"); }
}

static void test_server() {
    Paths p{tmp + "/web"}; p.create(); Library l(p); GameDb db; Importer imp(l, db);
    WebServerConfig c; c.port = 0; c.ip = "127.0.0.1"; c.index_html = "<html>VERTEX"; uint64_t space = 1ull << 40; c.free_space = [&] { return space; };
    write_file_atomic(p.incoming() + "/stale.part", "x"); WebServer w(l, imp, c); CHECK(w.start()); port = w.port(); CHECK(!exists(p.incoming() + "/stale.part"));
    CHECK(http("GET", "/").body == "<html>VERTEX"); CHECK(http("GET", "/api/state").code == 401); CHECK(http("GET", "/", "", "", "evil.example:80").code == 403);
    S pin = w.pin(), bad = pin == "0000" ? "1111" : "0000"; CHECK(pin.size() == 4);
    CHECK(http("POST", "/api/session", "{\"pin\":\"" + pin + "\"}", "", "", false).code == 403);
    CHECK(http("POST", "/api/session", "{\"pin\":\"" + bad + "\"}").code == 401);
    auto s = http("POST", "/api/session", "{\"pin\":\"" + pin + "\"}"); CHECK(s.code == 200); auto cp = s.head.find("vertex_session="); cookie = s.head.substr(cp, s.head.find(';', cp) - cp); CHECK(s.head.find("HttpOnly") != S::npos); CHECK(w.client_connected());
    CHECK(http("GET", "/api/state").code == 200);
    {   // running out of memory fails one request, not the whole menu
        write_file_atomic(p.covers() + "/big.png", "\x89PNG" + S(3u << 20, 1)); Game g; g.id = "x-1"; g.platform = Platform::GBA; g.file = "gba/none.gba"; g.cover = "big.png"; CHECK(l.upsert(g));
        CHECK(http("GET", "/api/games/x-1/cover").code == 200); largest_block = 1u << 20; auto oom = http("GET", "/api/games/x-1/cover"); largest_block = SIZE_MAX;
        CHECK(oom.code == 500 && oom.body == "{\"error\":\"out_of_memory\"}"); CHECK(http("GET", "/api/state").code == 200); l.remove("x-1"); remove_tree(p.covers() + "/big.png");
    }
    S rom = gba(); rom.resize(700000, 7);
    auto up = http("POST", "/api/uploads", "{\"name\":\"../../../Web Game (USA).gba\",\"size\":" + std::to_string(rom.size()) + "}"); CHECK(up.code == 201); S uid = field(up.body, "id");
    CHECK(http("POST", "/api/uploads/" + uid + "/finish").code == 409); CHECK(http("PUT", "/api/uploads/" + uid + "?offset=5", "abc").code == 409);
    http("PUT", "/api/uploads/" + uid + "?offset=0", rom, "", "", true, 400000); // connection drops
    usleep(100000); auto re = http("POST", "/api/uploads", "{\"name\":\"Web Game (USA).gba\",\"size\":" + std::to_string(rom.size()) + "}"); CHECK(field(re.body, "id") == uid); uint64_t off = strtoull(re.body.c_str() + re.body.find("\"offset\":") + 9, nullptr, 10); CHECK(off > 0 && off <= 400000);
    CHECK(http("PUT", "/api/uploads/" + uid + "?offset=" + std::to_string(off), rom.substr(off)).code == 200);
    auto f = http("POST", "/api/uploads/" + uid + "/finish"); CHECK(field(f.body, "status") == "added"); S gid = field(f.body, "game"); auto g = l.find(gid); S back; CHECK(g && read_file(p.games() + "/" + g->file, back) && back == rom); CHECK(w.take_results().size() == 1);
    CHECK(http("PATCH", "/api/games/" + gid, "{\"title\":\"Neu\",\"year\":1999}").code == 200); CHECK(l.find(gid)->title == "Neu" && l.find(gid)->edited);
    CHECK(http("PUT", "/api/games/" + gid + "/cover", "<svg>").code == 400); CHECK(http("PUT", "/api/games/" + gid + "/cover", S("\x89PNG\r\n\x1a\n", 8) + "data").code == 200); CHECK(http("GET", "/api/games/" + gid + "/cover").body.size() == 12);
    CHECK(http("DELETE", "/api/games/" + gid, "{}").code == 400); CHECK(http("DELETE", "/api/games/" + gid, "{\"confirm\":\"" + gid + "\"}").code == 200); CHECK(!l.find(gid) && list_dir(p.covers()).empty());
    Game n; n.id = "sw-1"; n.platform = Platform::Switch; l.set_native_games({n}); CHECK(http("DELETE", "/api/games/sw-1", "{\"confirm\":\"sw-1\"}").code == 403);
    // disc set, sheet first
    S track = iso("PLAYSTATION", "BOOT = cdrom:\\A", true), cue = "FILE \"T.bin\" BINARY\n"; auto send = [&](const S &name, const S &d) { auto u = http("POST", "/api/uploads", "{\"name\":\"" + name + "\",\"set\":\"Disc\",\"size\":" + std::to_string(d.size()) + "}"); auto i = field(u.body, "id"); http("PUT", "/api/uploads/" + i + "?offset=0", d); return http("POST", "/api/uploads/" + i + "/finish"); };
    CHECK(field(send("T.cue", cue).body, "status") == "staged"); CHECK(field(send("T.bin", track).body, "status") == "added");
    // rejects
    auto x = http("POST", "/api/uploads", "{\"name\":\"x.nsp\",\"size\":" + std::to_string(pfs0("0100000000010000000000000000000b.tik").size()) + "}"); S xi = field(x.body, "id"); http("PUT", "/api/uploads/" + xi + "?offset=0", pfs0("0100000000010000000000000000000b.tik")); CHECK(field(http("POST", "/api/uploads/" + xi + "/finish").body, "error") == "switch_package_unsupported"); CHECK(!exists(p.incoming() + "/" + xi + ".part"));
    CHECK(http("POST", "/api/uploads", "{\"name\":\"big.iso\",\"size\":5000000000}").code == 413); space = 1000; CHECK(http("POST", "/api/uploads", "{\"name\":\"a.gb\",\"size\":32768}").code == 507); space = 1ull << 40;
    auto cu = http("POST", "/api/uploads", "{\"name\":\"c.gb\",\"size\":32768}"); CHECK(http("DELETE", "/api/uploads/" + field(cu.body, "id")).code == 200); CHECK(list_dir(p.incoming()).empty());
    CHECK(http("GET", "/api/../../etc/passwd").code == 404); CHECK(http("GET", "/api/games/..%2f..%2fx/cover").code == 404);
    cookie.clear(); S old = w.pin(); for (int i = 0; i < 5; i++) http("POST", "/api/session", "{\"pin\":\"" + bad + "x\"}"); CHECK(http("POST", "/api/session", "{\"pin\":\"" + w.pin() + "\"}").code == 429);
    w.stop(); CHECK(http("GET", "/").code == 0); CHECK(!w.running());
}

static void test_db(const char *path) {
    GameDb db; DbEntry e; if (!db.open(path)) { printf("  (game database not built, skipped)\n"); return; }
    CHECK(db.size() > 10000); CHECK(db.lookup(Platform::GB, 0x46DF91AD, e) && e.name == "Tetris (World) (Rev 1)" && e.year == 1989 && e.genre == "Puzzle"); CHECK(!db.lookup(Platform::SNES, 0x46DF91AD, e)); CHECK(!db.lookup(Platform::GB, 0x12345678, e));
    CHECK(db.lookup_set(Platform::NeoGeo, "mslug", e) && e.name == "Metal Slug - Super Vehicle-001" && e.year == 1996 && e.developer == "Nazca"); CHECK(db.lookup_set(Platform::Arcade, "sf2", e)); CHECK(!db.lookup_set(Platform::Arcade, "mslug", e));
    // The name of an arcade set wins over the chip names in it, a cartridge in the archive wins over both.
    Paths p{tmp + "/adb"}; CHECK(p.create()); Library l(p); l.load(); Importer imp(l, db);
    { S a; read_file(S(TEST_DATA) + "/set.7z", a); auto q = imp.import_file(put("s0", a), "mslug.7z"); auto h = l.find(q.game_id); CHECK(q.status == ImportStatus::Added && h && h->platform == Platform::NeoGeo && h->file == "neogeo/mslug.7z"); CHECK(imp.import_file(put("s0", a), "nothing known.7z").error == "no_rom_in_archive"); }
    auto r = imp.import_file(put("s1", zip({{"a.bin", "1"}, {"b.bin", "2"}})), "sf2.zip"); auto g = l.find(r.game_id); CHECK(r.status == ImportStatus::Added && g && g->platform == Platform::Arcade && g->title.starts_with("Street Fighter II"));
    CHECK(imp.import_file(put("s2", zip({{"Tetris.gb", gb(false)}})), "tetris.zip").ident.platform == Platform::GB);
}

static void test_update() {
    auto lt = [](const char *a, const char *b) { return compare_versions(a, b) < 0 && compare_versions(b, a) > 0; };
    CHECK(lt("0.1.0-alpha.4", "0.1.0-alpha.10") && lt("0.1.0-alpha.9", "0.1.0-beta.1") && lt("0.1.0-beta.2", "0.1.0") && lt("0.1.0", "0.1.1-alpha.1") && lt("0.9", "0.10") && compare_versions("1.0", "1.0.0") == 0);
    CHECK(file_sha256(put("sha", "abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"); CHECK(file_sha256(put("sha", S(1000, 'a'))) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
    auto sha = [](const S &d) { return file_sha256(put("sha", d)); };
    Paths p{tmp + "/card/vertex"}; CHECK(p.create()); const S exe = "atmosphere/contents/0100000000001000/exefs.nsp"; S big; for (int i = 0; i < 700000; i++) big += char(uint32_t(i) * 7919u >> 5);
    auto pack = [&](std::vector<std::pair<S, S>> f, const S &v, std::vector<std::pair<S, S>> rest = {}) { S sums; for (auto &[n, d] : f) sums += sha(d) + "  " + n + "\n"; for (auto &[n, d] : rest) sums += sha(d) + "  " + n + "\n"; f.push_back({"vertex/version.txt", v + "\n"}); f.push_back({"vertex/SHA256SUMS", sums}); f.push_back({"vertex/whats_new.de.txt", "- Eins\n- **Zwei**\n"}); return put("pkg.zip", zip(f)); };
    auto stage = [&](const S &z) { return stage_update(p, z, "0.1.0-alpha.4", nullptr); };
    auto z = pack({{exe, "sys"}, {"vertex/bin/shell/main", big}, {"lib/uamrt.dnro", "u"}}, "0.1.0-alpha.5");
    auto i = read_package(z); CHECK(i && i->version == "0.1.0-alpha.5" && i->notes_de == "Eins\nZwei"); CHECK(!read_package(put("no.zip", zip({{"a.gb", gb(false)}})))); CHECK(!read_package(put("no.zip", "PK")));
    CHECK(stage(z).empty()); S a, l; CHECK(read_file(p.update() + "/files/vertex/bin/shell/main", a) && a == big); CHECK(read_file(p.update() + "/list.txt", l) && l.ends_with(exe + "\n") && exists(p.update() + "/ready"));
    CHECK(!exists(p.card() + "/" + exe));                               // nothing is moved while the console runs
    // small package: fits only on top of the files it leaves out
    auto small = pack({{"vertex/bin/shell/main", "v6"}}, "0.1.0-alpha.6", {{exe, "sys"}}); CHECK(stage(small) == "wrong_base" && !exists(p.update() + "/ready"));
    make_dirs(p.card() + "/atmosphere/contents/0100000000001000"); write_file_atomic(p.card() + "/" + exe, "sys"); write_file_atomic(p.root + "/SHA256SUMS", sha("sys") + "  " + exe + "\n"); CHECK(stage(small).empty()); CHECK(read_file(p.update() + "/list.txt", l) && l.find(exe) == S::npos);
    for (S n : {"atmosphere/package3", "bootloader/hekate_ipl.ini", "vertex/games/x.gb", "vertex/../atmosphere/package3", "vertex/bin/../../x", "switch/other.nro", "atmosphere/contents/0100152000022000/exefs.nsp"}) CHECK(stage(pack({{n, "x"}}, "0.1.0-alpha.5")) == "foreign_file");
    CHECK(stage(pack({{"vertex/bin/a", "x"}}, "0.1.0-alpha.3")) == "older_version"); CHECK(!exists(p.update() + "/ready"));
    S raw; auto bad = pack({{"vertex/bin/a", big}}, "0.1.0-alpha.5"); read_file(bad, raw); raw[raw.size() / 3] ^= 1; CHECK(stage(put("bad.zip", raw)) == "damaged_package" && !exists(p.update() + "/ready") && !exists(p.update() + "/files"));
    uint32_t rng = 7; for (int k = 0; k < 300; k++) { S x = raw; for (int q = 0; q < 4; q++) { rng = rng * 1664525 + 1013904223; x[x.size() - 1 - (rng >> 8) % 600] = char(rng >> 3); } read_package(put("fz.zip", x)); stage(tmp + "/fz.zip"); }
    CHECK(stage_update(p, bad, "0.1.0-alpha.4", [](uint64_t, uint64_t) { return false; }) == "cancelled");
    auto rel = [](const S &v, const S &extra = "") { return "{\"tag_name\":\"v" + v + "\",\"prerelease\":true,\"body\":\"Intro\\n### Highlights\\n- One\\n- Two\\n### Downloads\\n- no\\n<!-- de\\n- Eins\\n-->\",\"assets\":[{\"name\":\"VERTEX-" + v + ".zip\",\"size\":9,\"digest\":\"sha256:ab\",\"browser_download_url\":\"https://github.com/o/" + v + "\"}" + extra + "]}"; };
    auto r = newest_release("[" + rel("0.1.0-alpha.3") + "," + rel("0.1.0-alpha.6") + "," + rel("0.1.0-alpha.5") + "]", "0.1.0-alpha.4"); CHECK(r && r->info.version == "0.1.0-alpha.6" && r->info.notes_en == "One\nTwo" && r->info.notes_de == "Eins" && r->sha256 == "ab" && r->info.size == 9);
    r = newest_release("[" + rel("0.1.0-alpha.5", ",{\"name\":\"VERTEX-0.1.0-alpha.5-update-from-0.1.0-alpha.4.zip\",\"browser_download_url\":\"https://github.com/o/small\"}") + "]", "0.1.0-alpha.4"); CHECK(r && r->url == "https://github.com/o/small");
    CHECK(!newest_release("[" + rel("0.1.0-alpha.4") + "]", "0.1.0-alpha.4")); CHECK(!newest_release("{\"message\":\"Not Found\"}", "0.1.0-alpha.4")); CHECK(!newest_release("x", "1"));
}

int main(int argc, char **argv) {
    char t[] = "/tmp/vertex-test-XXXXXX"; tmp = mkdtemp(t);
    struct { const char *n; std::function<void()> f; } tests[] = {{"names", test_names}, {"identify", test_identify}, {"library", test_library}, {"archives", test_archives}, {"server", test_server}, {"update", test_update}, {"database", [&] { test_db(argc > 1 ? argv[1] : "out/data/games.vxdb"); }}};
    for (auto &x : tests) { int b = failures; x.f(); printf("%s %s\n", failures == b ? "ok  " : "FAIL", x.n); }
    remove_tree(tmp);
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
