// SPDX-License-Identifier: GPL-2.0-only
// A web page cannot listen for connections. This stand-in keeps the interface
// of core/src/webserver.cpp and feeds dropped files to the real importer.
#include "imports.hpp"
#include <vertex/util.hpp>
#include <vertex/webserver.hpp>
#include <json.hpp>

namespace vertex {

struct WebServer::Upload {};
struct WebServer::Conn {};

WebServer::WebServer(Library &lib, Importer &imp, WebServerConfig cfg) : lib_(lib), imp_(imp), cfg_(std::move(cfg)) {}
WebServer::~WebServer() { stop(); }
bool WebServer::start() {
    char b[8]; snprintf(b, sizeof b, "%06u", unsigned(random_u32() % 1000000));
    pin_ = b; port_ = cfg_.port; running_ = true;
    return true;
}
void WebServer::stop() { running_ = false; }
std::string WebServer::pin() const { return pin_; }
bool WebServer::client_connected() const { return false; }
std::vector<UploadInfo> WebServer::uploads() const { return {}; }
bool WebServer::busy() const { return false; }

std::vector<ImportResult> WebServer::take_results() {
    std::vector<ImportResult> out;
    auto &w = WebImports::get();
    while (!w.todo.empty()) {
        auto f = std::move(w.todo.front()); w.todo.pop_front();
        auto r = f.disc ? imp_.import_disc_set(f.path, f.name, f.forced) : imp_.import_file(f.path, f.name, f.forced);
        if (r.status == ImportStatus::NeedsPlatform) {
            nlohmann::json j{{"path", f.path}, {"name", f.name}, {"disc", f.disc}, {"systems", nlohmann::json::array()}};
            for (auto p : r.candidates) j["systems"].push_back({{"key", info(p).key}, {"name", info(p).name}});
            if (r.candidates.empty()) for (auto &p : all_platforms()) if (p.id != Platform::Unknown && p.id != Platform::Switch) j["systems"].push_back({{"key", p.key}, {"name", p.name}});
            w.answer = j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
            break;                           // the page asks, the rest waits
        }
        if (r.status == ImportStatus::Staged) { r.status = ImportStatus::Rejected; if (!r.missing.empty()) r.error += ": " + r.missing[0]; }
        if (r.status != ImportStatus::Added && r.status != ImportStatus::BiosAdded) remove_tree(f.path);
        out.push_back(std::move(r));
    }
    return out;
}

}
