// SPDX-License-Identifier: GPL-2.0-only
#include <vertex/settings.hpp>
#include <vertex/util.hpp>
#include <json.hpp>
#include <algorithm>

using nlohmann::json;

namespace vertex {

void Settings::load(const Paths &p) {
    std::string t;
    auto path = p.config() + "/settings.json";
    json j;
    for (auto &f : {path, path + ".bak"}) if (read_file(f, t)) { j = json::parse(t, nullptr, false); if (j.is_object()) break; }
    if (!j.is_object()) return;
    auto b = [&](const char *k, bool &v) { if (j.contains(k) && j[k].is_boolean()) v = j[k].get<bool>(); };
    b("sounds", sounds); b("music", music); b("boot_sound", boot_sound); b("boot_animation", boot_animation); b("online_metadata", online_metadata); b("setup_done", setup_done); b("show_internal_games", show_internal_games);
    b("auto_save_state", auto_save_state); b("crt_filter", crt_filter); b("integer_scale", integer_scale); b("show_fps", show_fps); b("rewind", rewind); b("nds_turbo", nds_turbo); b("auto_update_check", auto_update_check);
    if (j.contains("language") && j["language"].is_string()) language = j["language"].get<std::string>();
    if (j.contains("accent") && j["accent"].is_number_unsigned()) accent = j["accent"].get<uint32_t>() & 0xffffff;
    if (j.contains("music_volume") && j["music_volume"].is_number()) music_volume = std::clamp(j["music_volume"].get<float>(), 0.f, 1.f);
    if (j.contains("aspect") && j["aspect"].is_number_integer()) aspect = j["aspect"].get<int>() == 1;
}

bool Settings::save(const Paths &p) const {
    json j{{"version", 1}, {"language", language}, {"accent", accent}, {"sounds", sounds}, {"music", music}, {"music_volume", music_volume}, {"boot_sound", boot_sound}, {"boot_animation", boot_animation},
           {"online_metadata", online_metadata}, {"setup_done", setup_done}, {"show_internal_games", show_internal_games}, {"auto_save_state", auto_save_state}, {"crt_filter", crt_filter},
           {"integer_scale", integer_scale}, {"show_fps", show_fps}, {"rewind", rewind}, {"nds_turbo", nds_turbo}, {"auto_update_check", auto_update_check}, {"aspect", aspect}};
    return write_file_atomic(p.config() + "/settings.json", j.dump(1));
}

}
