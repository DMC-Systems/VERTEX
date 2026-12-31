// SPDX-License-Identifier: GPL-2.0-only
// Files dropped onto the page, handed to the shell through the WebServer class.
#pragma once
#include <vertex/platform.hpp>
#include <deque>
#include <string>

namespace vertex {

struct WebImport { std::string path, name; bool disc = false; Platform forced = Platform::Unknown; };
struct WebImports {
    std::deque<WebImport> todo;
    std::string answer;                      // JSON for the page when a system has to be chosen
    static WebImports &get() { static WebImports i; return i; }
};

}
