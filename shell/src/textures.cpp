// SPDX-License-Identifier: GPL-2.0-only
#include "textures.hpp"
#include <algorithm>
#include <memory>
#include <new>
#include <stb_image.h>
#include <stb_image_resize2.h>

namespace vertex {

namespace {
constexpr int kMaxSide = 512, kBlur = 64;
constexpr size_t kBudget = 90u << 20;

void box_blur(std::vector<uint8_t> &p, int w, int h, int r) {
    std::vector<uint8_t> t(p.size());
    for (int pass = 0; pass < 6; pass++) {
        bool hor = !(pass & 1);
        int n = hor ? w : h, m = hor ? h : w;
        for (int j = 0; j < m; j++) for (int c = 0; c < 4; c++) {
            auto at = [&](int i) { i = std::clamp(i, 0, n - 1); return size_t((hor ? j * w + i : i * w + j) * 4 + c); };
            int sum = 0;
            for (int i = -r; i <= r; i++) sum += p[at(i)];
            for (int i = 0; i < n; i++) { t[at(i)] = uint8_t(sum / (2 * r + 1)); sum += p[at(i + r + 1)] - p[at(i - r)]; }
        }
        p.swap(t);
    }
}
}

void Textures::start(Gfx *g, Loader l) {
    g_ = g; load_ = std::move(l); quit_ = false;
#ifndef VERTEX_SINGLE_THREAD
    thread_ = std::thread([this] { run(); });
#endif
}

void Textures::stop() {
    { std::lock_guard l(m_); quit_ = true; }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    for (auto &[k, e] : map_) { g_->destroy(e.art.tex); g_->destroy(e.art.blur); }
    map_.clear(); todo_.clear(); done_.clear(); bytes_ = 0;
}

const Art &Textures::get(const std::string &key) {
    auto [it, fresh] = map_.try_emplace(key);
    it->second.used = frame_;
    if (fresh) {
        std::lock_guard l(m_);
        todo_.push_front(key);              // newest request first: what is on screen
        cv_.notify_one();
    }
    return it->second.art;
}

void Textures::forget(const std::string &key) { if (auto it = map_.find(key); it != map_.end()) it->second.drop = true; }

size_t Textures::pending() { std::lock_guard l(m_); return todo_.size() + done_.size() + size_t(busy_); }

void Textures::decode(Job &j) {
    std::string raw;
    if (!load_(j.key, raw) || raw.empty()) return;
    int w, h, n;
    auto *src = reinterpret_cast<const stbi_uc *>(raw.data());
    if (!stbi_info_from_memory(src, int(raw.size()), &w, &h, &n) || w < 1 || h < 1 || w > 8192 || h > 8192 || int64_t(w) * h > 24'000'000) return;
    auto *px = stbi_load_from_memory(src, int(raw.size()), &w, &h, &n, 4);
    if (!px) return;
    std::unique_ptr<stbi_uc, void (*)(void *)> own(px, stbi_image_free);
    int side = j.key.find("-hero.") != j.key.npos || j.key.starts_with("capture:") ? 1600 : kMaxSide;
    float k = std::min(1.f, float(side) / float(std::max(w, h)));
    j.w = std::max(1, int(float(w) * k)); j.h = std::max(1, int(float(h) * k));
    j.px.resize(size_t(j.w * j.h * 4));
    if (k < 1) stbir_resize_uint8_srgb(px, w, h, 0, j.px.data(), j.w, j.h, 0, STBIR_RGBA);
    else std::copy(px, px + j.px.size(), j.px.begin());
    float b = float(kBlur) / float(std::max(w, h));
    j.bw = std::max(4, int(float(w) * b)); j.bh = std::max(4, int(float(h) * b));
    j.blur.resize(size_t(j.bw * j.bh * 4));
    stbir_resize_uint8_srgb(px, w, h, 0, j.blur.data(), j.bw, j.bh, 0, STBIR_RGBA);
    box_blur(j.blur, j.bw, j.bh, 3);
    j.ok = true;
}

void Textures::run() {
    for (;;) {
        Job j;
        {
            std::unique_lock l(m_);
            cv_.wait(l, [&] { return quit_ || !todo_.empty(); });
            if (quit_) return;
            j.key = std::move(todo_.front()); todo_.pop_front(); busy_++;
        }
        try { decode(j); } catch (const std::bad_alloc &) { j.ok = false; j.px = {}; j.blur = {}; }
        std::lock_guard l(m_);
        busy_--;
        done_.push_back(std::move(j));
    }
}

void Textures::pump(float dt, int uploads) {
    frame_++;
#ifdef VERTEX_SINGLE_THREAD
    // The browser build has no threads: decode one picture per frame here.
    if (!todo_.empty()) { Job j; j.key = std::move(todo_.front()); todo_.pop_front(); decode(j); done_.push_back(std::move(j)); }
#endif
    while (uploads-- > 0) {
        Job j;
        { std::lock_guard l(m_); if (done_.empty()) break; j = std::move(done_.front()); done_.pop_front(); }
        auto it = map_.find(j.key);
        if (it == map_.end()) continue;
        auto &e = it->second;
        if (j.ok) {
            e.art.tex = g_->upload(j.px.data(), j.w, j.h, true);
            e.art.blur = g_->upload(j.blur.data(), j.bw, j.bh, false);
            e.bytes = j.px.size() * 4 / 3 + j.blur.size();
            bytes_ += e.bytes;
        } else e.art.failed = true;
        e.art.ready = j.ok;
    }
    for (auto &[k, e] : map_) if (e.art.ready && e.art.fade < 1) e.art.fade = std::min(1.f, e.art.fade + dt * 5);
    auto erase = [&](auto it) { bytes_ -= it->second.bytes; g_->destroy(it->second.art.tex); g_->destroy(it->second.art.blur); return map_.erase(it); };
    for (auto it = map_.begin(); it != map_.end();) it = it->second.drop && (it->second.art.ready || it->second.art.failed) ? erase(it) : std::next(it);
    while (bytes_ > kBudget) {
        auto old = map_.end();
        for (auto it = map_.begin(); it != map_.end(); ++it)
            if (it->second.art.ready && it->second.used + 2 < frame_ && (old == map_.end() || it->second.used < old->second.used)) old = it;
        if (old == map_.end()) break;
        erase(old);
    }
}

}
