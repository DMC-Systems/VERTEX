// SPDX-License-Identifier: GPL-2.0-only
// Decodes artwork on a worker thread and uploads a few textures per frame.
#pragma once
#include "gfx.hpp"
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace vertex {

struct Art { Texture tex, blur; bool ready = false, failed = false; float fade = 0; };

class Textures {
public:
    using Loader = std::function<bool(const std::string &key, std::string &bytes)>;
    void start(Gfx *g, Loader l);
    void stop();
    // key: "file:<path>", "native:<title id>", "nro:<path>", "user:<id>",
    //      "thumb:<capture>", "capture:<capture>"
    const Art &get(const std::string &key);
    void forget(const std::string &key);
    void pump(float dt, int uploads = 2);      // once per frame, on the GL thread
    size_t pending();
private:
    struct Job { std::string key; std::vector<uint8_t> px, blur; int w = 0, h = 0, bw = 0, bh = 0; bool ok = false; };
    struct Entry { Art art; uint64_t used = 0; size_t bytes = 0; bool drop = false; };
    void run();
    void decode(Job &j);
    Gfx *g_ = nullptr;
    Loader load_;
    std::thread thread_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::string> todo_;
    std::deque<Job> done_;
    int busy_ = 0;
    bool quit_ = false;
    std::unordered_map<std::string, Entry> map_;
    uint64_t frame_ = 0;
    size_t bytes_ = 0;
};

}
