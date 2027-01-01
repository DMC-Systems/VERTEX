// SPDX-License-Identifier: GPL-2.0-only
#include <vertex/report.hpp>
#include <vertex/util.hpp>
#include <algorithm>
#include <cstdio>

namespace vertex {

namespace {

std::string tail(const std::string &path, size_t max) {
    std::string r;
    auto size = file_size(path);
    FILE *f = size > 0 ? fopen(path.c_str(), "rb") : nullptr;
    if (!f) return r;
    if (size > int64_t(max)) fseeko(f, size - int64_t(max), SEEK_SET);
    r.resize(size_t(std::min<int64_t>(size, int64_t(max))));
    r.resize(fread(r.data(), 1, r.size(), f));
    fclose(f);
    return r;
}

bool is_log(const std::string &name) { auto e = extension(name); return e == "log" || e == "txt"; }

}

std::string emulator_error(const Paths &p, Platform platform) {
    if (platform != Platform::WiiU) return "";
    // Lines of name=value; Cemu removes the file when a start gets further.
    auto log = tail(p.card() + "/switch/cemu/last-core-error.log", 4096);
    auto value = [&](const std::string &name) {
        auto at = log.starts_with(name) ? 0 : log.find("\n" + name);
        if (at == std::string::npos) return std::string();
        at = log.find('=', at) + 1;
        return log.substr(at, std::min<size_t>(log.find('\n', at) - at, 200));
    };
    auto t = value("detail="), stage = value("stage=");
    if (!stage.empty()) t = t.empty() ? stage : stage + ": " + t;
    for (auto &c : t) if (uint8_t(c) < ' ') c = ' ';
    return t;
}

std::string collect_logs(const Paths &p) {
    std::string out = "VERTEX " + tail(p.root + "/version.txt", 40) + "\n";
    auto add = [&](const std::string &path, size_t max = 96 * 1024) {
        auto t = tail(path, max);
        if (t.empty() || out.size() > (3u << 20)) return;
        out += "\n===== " + path.substr(p.card().size()) + " (" + std::to_string(file_size(path)) + " bytes)\n" + t;
        if (out.back() != '\n') out += '\n';
    };
    auto folder = [&](const std::string &dir, size_t newest, const std::string &start = "") {
        std::vector<std::string> v;
        for (auto &n : list_dir(dir)) if (is_log(n) && n.starts_with(start) && !is_dir(dir + "/" + n)) v.push_back(n);
        std::sort(v.begin(), v.end());                      // reports are named by their time
        for (size_t i = v.size() > newest ? v.size() - newest : 0; i < v.size(); i++) add(dir + "/" + v[i]);
    };
    for (auto n : {"shell_error.txt", "failed_starts", "session.json", "frametimes.txt", "logs/retroarch.log"}) add(p.state() + "/" + n);
    for (std::string n : {"uSystem", "uLoader", "vertex-shell"}) for (std::string i : {"", "_1", "_2", "_3"}) add(p.root + "/system/log_" + n + i + ".log", 32 * 1024);
    auto sw = p.card() + "/switch/";
    for (auto n : {"cemu/last-core-error.log", "cemu/launch-error.txt", "cemu/crash.txt", "cemu/log.txt"}) add(sw + n);
    for (auto n : {"dekopon/log", "nezumiiruka/Logs", "nezumiiruka/logs", "yadokari/logs", "yabasanshiro"}) folder(sw + n, 4);
    for (auto n : {"crash_reports", "fatal_reports", "fatal_errors"}) folder(p.card() + "/atmosphere/" + n, 3);
    return out;
}

}
