// SPDX-License-Identifier: GPL-2.0-only
// Boot sound, menu music and menu tones, mixed in software. The platform pulls
// samples with render() from a thread of its own; everything else is called by
// the shell. Without a platform that pulls, nothing happens.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct stb_vorbis;

namespace vertex {

class Audio {
public:
    static constexpr int kRate = 48000;
    // Shape of menu_music.ogg, see audio/tools/make_audio.py
    static constexpr int kBeat = 31300, kSection = 32 * kBeat, kSections = 8;
    static constexpr int kLoop = kSections * kSection, kFade = 4096;
    static constexpr int kPickup = 4 * kBeat;      // from the impact to the first bar of the music
    static constexpr float kLatency = .045f;       // sounds are started this much ahead of the picture

    Audio();
    ~Audio();
    bool load_boot(const std::string &dir);        // boot_rise.ogg, boot_hit.ogg
    bool load_music(const std::string &dir, int section);

    // The music waits while a boot sound is under way and then starts on the
    // exact sample where the pick-up of the boot sound ends, however long the
    // system keeps loading.
    void boot_rise(float animation_time);
    void boot_hit();
    void boot_end();                               // the animation is over, with or without an impact

    void music(bool on, float volume);             // fades; cheap enough for every frame
    void silence(bool on);                         // something else takes over: fades the boot sound too
    void tone(int id);                             // 0 move, 1 accept, 2 back, 3 notify

    void render(int16_t *stereo, size_t frames);   // any thread

    int64_t music_position() const;                // in samples, -1 before the start

private:
    struct Stream;
    struct Voice { int id = -1; size_t pos = 0; };
    void mix(float *out, size_t frames);
    void mix_music(float *out, size_t frames);

    mutable std::mutex m_;
    std::unique_ptr<Stream> rise_, hit_, cur_, next_;
    std::vector<float> tones_[4];
    Voice voices_[4];
    bool rise_on_ = false, hit_on_ = false, waiting_ = false, started_ = false, on_ = false;
    int64_t since_hit_ = 0, pos_ = 0;
    float gain_ = 0, target_ = 0, boot_gain_ = 1;
    bool silent_ = false;
};

}
