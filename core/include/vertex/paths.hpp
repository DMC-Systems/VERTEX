// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>

namespace vertex {

// All VERTEX data lives below one root ("sdmc:/vertex" on the console).
struct Paths {
    std::string root;
    std::string games() const { return root + "/games"; }
    std::string bios() const { return root + "/bios"; }
    std::string covers() const { return root + "/covers"; }
    std::string incoming() const { return root + "/incoming"; }
    std::string saves() const { return root + "/saves"; }
    std::string cores() const { return root + "/cores"; }
    std::string emulators() const { return root + "/emulators"; }
    std::string card() const { return root.substr(0, root.rfind('/')); }   // where /switch lies
    std::string state() const { return root + "/state"; }
    std::string update() const { return root + "/update"; }
    std::string config() const { return root + "/config"; }
    std::string profiles() const { return root + "/profiles"; }
    std::string library_file() const { return root + "/library.json"; }
    bool create() const;
};

}
