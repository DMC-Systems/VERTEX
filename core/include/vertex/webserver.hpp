// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <vertex/importer.hpp>
#include <vertex/library.hpp>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace vertex {

struct UploadInfo { std::string id, name; uint64_t size = 0, received = 0; double bytes_per_second = 0; bool active = false; };

struct WebServerConfig {
    uint16_t port = 8080;
    std::string ip;                                 // own address, for the Host check
    std::string index_html;
    std::function<uint64_t()> free_space;           // bytes on the SD card
    // Creates an empty file able to hold `size` bytes. On FAT32 the console
    // uses Horizon's concatenation files above 4 GiB. Null: not possible.
    std::function<bool(const std::string &, uint64_t)> create_big_file;
    // A VERTEX package arrived. Takes the file over or returns an error code.
    std::function<std::string(const std::string &path)> on_package;
    bool allow_non_private_clients = false;         // tests only
    uint64_t reserve = 256ull << 20;                // space that always stays free
};

// On-demand LAN server behind the VERTEX Store. Nothing listens unless
// start() was called; stop() closes every connection before it returns.
class WebServer {
public:
    WebServer(Library &lib, Importer &imp, WebServerConfig cfg);
    ~WebServer();
    bool start();
    void stop();
    bool running() const { return running_; }
    uint16_t port() const { return port_; }
    std::string pin() const;
    bool client_connected() const;
    std::vector<UploadInfo> uploads() const;
    bool busy() const;                              // a transfer is running
    // Finished imports since the last call, for notifications.
    std::vector<ImportResult> take_results();

private:
    struct Upload;
    struct Request;
    struct Conn;
    void accept_loop();
    void serve(Conn &c);
    bool handle(Conn &c, Request &rq);
    bool put_chunk(Conn &c, Request &rq, const std::string &id);
    std::string state_json();
    std::string finish_upload(const std::string &id, const std::string &platform, int &status, const std::function<void()> &waiting);
    void new_pin_locked();
    bool authorized(const Request &rq) const;
    void cleanup_stale();

    Library &lib_;
    Importer &imp_;
    WebServerConfig cfg_;
    std::atomic<bool> running_{false};
    std::atomic<int> active_{0};
    int listen_fd_ = -1;
    uint16_t port_ = 0;
    std::thread accept_thread_;
    std::vector<std::unique_ptr<Conn>> conns_;
    mutable std::mutex mutex_;
    std::string pin_, token_;
    int failed_pins_ = 0;
    int64_t locked_until_ = 0;
    mutable int64_t last_seen_ = 0;
    std::map<std::string, std::shared_ptr<Upload>> uploads_;
    std::vector<ImportResult> results_;
    std::mutex import_mutex_;
};

}
