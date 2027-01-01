// SPDX-License-Identifier: GPL-2.0-only
#include "audio.hpp"
#include <vertex/util.hpp>
#define STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include <stb_vorbis.c>
#include <algorithm>
#include <cmath>

namespace vertex {

namespace { constexpr size_t kBlock = 512; }

// The compressed file stays in memory, so playing never waits for the SD card.
struct Audio::Stream {
    std::shared_ptr<const std::string> data;
    stb_vorbis *v = nullptr;

    static std::unique_ptr<Stream> open(std::shared_ptr<const std::string> d) {
        auto s = std::make_unique<Stream>();
        int err = 0;
        s->data = std::move(d);
        s->v = stb_vorbis_open_memory(reinterpret_cast<const unsigned char *>(s->data->data()), int(s->data->size()), &err, nullptr);
        if (!s->v) return nullptr;
        auto i = stb_vorbis_get_info(s->v);
        return i.sample_rate == kRate && i.channels == 2 ? std::move(s) : nullptr;
    }
    static std::unique_ptr<Stream> open(const std::string &path) {
        auto d = std::make_shared<std::string>();
        return read_file(path, *d, 16u << 20) ? open(std::move(d)) : nullptr;
    }
    ~Stream() { if (v) stb_vorbis_close(v); }

    // Interleaved floats. Less than asked for: the end of the file.
    size_t read(float *out, size_t frames) {
        size_t n = 0;
        while (n < frames) {
            int got = stb_vorbis_get_samples_float_interleaved(v, 2, out + n * 2, int((frames - n) * 2));
            if (got <= 0) break;
            n += size_t(got);
        }
        return n;
    }
    void rewind() { stb_vorbis_seek_start(v); }
};

Audio::Audio() {
    static constexpr struct { float f0, f1, secs, gain; } t[] = {{1320, 1400, .045f, .075f}, {660, 1180, .11f, .14f}, {820, 520, .10f, .11f}, {990, 1480, .22f, .14f}};
    for (int i = 0; i < 4; i++) {
        size_t n = size_t(t[i].secs * kRate);
        float ph = 0;
        for (size_t k = 0; k < n; k++) {
            float u = float(k) / float(n);
            ph += 6.2831853f * (t[i].f0 + (t[i].f1 - t[i].f0) * u) / kRate;
            tones_[i].push_back((std::sin(ph) + .25f * std::sin(2 * ph)) * std::min(1.f, float(k) / 120) * std::pow(1 - u, 2.5f) * t[i].gain);
        }
    }
}
Audio::~Audio() = default;

bool Audio::load_boot(const std::string &dir) {
    auto r = Stream::open(dir + "/boot_rise.ogg"), h = Stream::open(dir + "/boot_hit.ogg");
    if (!r || !h) return false;
    std::lock_guard l(m_);
    rise_ = std::move(r); hit_ = std::move(h);
    waiting_ = true;
    return true;
}

bool Audio::load_music(const std::string &dir, int section) {
    auto a = Stream::open(dir + "/menu_music.ogg");
    auto b = a ? Stream::open(a->data) : nullptr;
    if (!b || stb_vorbis_stream_length_in_samples(a->v) != unsigned(kLoop + kFade)) return false;
    int64_t at = int64_t(section % kSections) * kSection;
    if (at && !stb_vorbis_seek(a->v, unsigned(at))) { a->rewind(); at = 0; }
    std::lock_guard l(m_);
    cur_ = std::move(a); next_ = std::move(b); pos_ = at;
    return true;
}

void Audio::boot_rise(float t) {
    std::lock_guard l(m_);
    if (!rise_ || rise_on_ || hit_on_) return;
    float skip[256];
    for (auto n = size_t(std::clamp(t + kLatency, 0.f, 1.f) * kRate); n;) { auto k = std::min<size_t>(n, 128); if (!rise_->read(skip, k)) break; n -= k; }
    rise_on_ = true;
}
void Audio::boot_hit() { std::lock_guard l(m_); if (hit_ && !hit_on_ && waiting_) { hit_on_ = true; since_hit_ = 0; } }
void Audio::boot_end() { std::lock_guard l(m_); if (!hit_on_) { waiting_ = false; rise_on_ = false; } }

void Audio::music(bool on, float volume) {
    std::lock_guard l(m_);
    on_ = on && !silent_;
    target_ = on_ ? std::pow(std::clamp(volume, 0.f, 1.f), 1.5f) : 0;
}

void Audio::silence(bool on) { std::lock_guard l(m_); silent_ = on; }

void Audio::tone(int id) {
    if (id < 0 || id > 3) return;
    std::lock_guard l(m_);
    auto *v = &voices_[0];
    for (auto &x : voices_) { if (x.id < 0) { v = &x; break; } if (x.pos > v->pos) v = &x; }
    *v = {id, 0};
}

int64_t Audio::music_position() const { std::lock_guard l(m_); return started_ ? pos_ : -1; }

void Audio::mix_music(float *out, size_t frames) {
    if (!cur_ || waiting_ || (!on_ && gain_ <= 0)) return;     // switched off: the position is kept
    started_ = true;
    float a[kBlock * 2], b[kBlock * 2];
    for (size_t done = 0; done < frames;) {
        bool fade = pos_ >= kLoop;
        size_t n = std::min(frames - done, size_t((fade ? kLoop + kFade : kLoop) - pos_));
        size_t got = cur_->read(a, n);
        std::fill(a + got * 2, a + n * 2, 0.f);
        if (fade) {
            got = next_->read(b, n);
            std::fill(b + got * 2, b + n * 2, 0.f);
            for (size_t i = 0; i < n; i++) { float x = float(pos_ - kLoop + int64_t(i)) / kFade; for (size_t c = 0; c < 2; c++) a[i * 2 + c] += (b[i * 2 + c] - a[i * 2 + c]) * x; }
        }
        for (size_t i = 0; i < n; i++) {
            // 1.5 s up, 0.3 s down
            if (gain_ < target_) gain_ = std::min(target_, gain_ + 1 / (1.5f * kRate));
            else if (gain_ > target_) gain_ = std::max(target_, gain_ - 1 / (.3f * kRate));
            out[(done + i) * 2] += a[i * 2] * gain_; out[(done + i) * 2 + 1] += a[i * 2 + 1] * gain_;
        }
        pos_ += int64_t(n); done += n;
        if (pos_ == kLoop + kFade) { std::swap(cur_, next_); next_->rewind(); pos_ = kFade; }
    }
}

void Audio::mix(float *out, size_t frames) {
    float buf[kBlock * 2];
    auto clip = [&](std::unique_ptr<Stream> &s, bool &on) {
        if (!on) return;
        size_t n = s->read(buf, frames);
        for (size_t i = 0; i < n * 2; i++) out[i] += buf[i];
        if (n < frames) { on = false; s.reset(); }
    };
    clip(rise_, rise_on_);
    bool hit = hit_on_;
    clip(hit_, hit_on_);
    if (silent_ || boot_gain_ < 1) for (size_t i = 0; i < frames; i++) {
        boot_gain_ = std::clamp(boot_gain_ + (silent_ ? -1 : 1) / (.3f * kRate), 0.f, 1.f);
        out[i * 2] *= boot_gain_; out[i * 2 + 1] *= boot_gain_;
    }
    size_t skip = 0;
    if (waiting_ && hit) {
        if (since_hit_ + int64_t(frames) > kPickup) {
            skip = size_t(kPickup - since_hit_);
            waiting_ = false;
            if (cur_ && !started_ && on_) gain_ = target_;             // the pick-up leads in, no fade
        }
        since_hit_ += int64_t(frames);
    }
    mix_music(out + skip * 2, frames - skip);
    for (auto &v : voices_) {
        if (v.id < 0) continue;
        auto &t = tones_[v.id];
        for (size_t i = 0; i < frames && v.pos < t.size(); i++, v.pos++) { out[i * 2] += t[v.pos]; out[i * 2 + 1] += t[v.pos]; }
        if (v.pos >= t.size()) v = {};
    }
}

void Audio::render(int16_t *out, size_t frames) {
    while (frames) {
        size_t n = std::min(frames, kBlock);
        float f[kBlock * 2] = {};
        { std::lock_guard l(m_); mix(f, n); }
        for (size_t i = 0; i < n * 2; i++) out[i] = int16_t(std::lround(std::clamp(f[i], -1.f, 1.f) * 32767));
        out += n * 2; frames -= n;
    }
}

}
