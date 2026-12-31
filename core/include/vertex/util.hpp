// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vertex {

std::string lower(std::string_view s);
std::string extension(std::string_view path);            // lower case, without dot
std::string stem(std::string_view path);                 // file name without extension
std::string basename(std::string_view path);
bool iequals_contains(std::string_view haystack, std::string_view needle);

// Reduces an untrusted name to one safe FAT32 path component. Returns "" when
// nothing usable remains. Never yields separators, "..", or device-like names.
std::string safe_component(std::string_view untrusted);

// "Game (Europe) (En,De).sfc" -> "Game"
std::string display_title(std::string_view file_name);

bool make_dirs(const std::string &path);
bool exists(const std::string &path);
int64_t file_size(const std::string &path);
bool remove_tree(const std::string &path);
bool read_file(const std::string &path, std::string &out, size_t limit = 16u << 20);
bool write_file_atomic(const std::string &path, std::string_view data);
std::vector<std::string> list_dir(const std::string &path);
bool is_dir(const std::string &path);

std::string random_hex(size_t bytes);
uint32_t random_u32();
void set_random_source(void (*fill)(void *, size_t));    // platform CSPRNG

std::string format_size(uint64_t bytes);

}
