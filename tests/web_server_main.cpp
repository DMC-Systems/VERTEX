// SPDX-License-Identifier: GPL-2.0-only
// Runs the VERTEX Store web server on this computer for browser tests:
//   web_server <data root> <index.html> <games.vxdb>
#include <vertex/util.hpp>
#include <vertex/webserver.hpp>
#include <chrono>
#include <cstdio>
using namespace vertex;

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    Paths p{argv[1]};
    p.create();
    Library lib(p);
    lib.load();
    GameDb db;
    db.open(argv[3]);
    Importer imp(lib, db);
    WebServerConfig c;
    c.ip = "127.0.0.1";
    c.allow_non_private_clients = true;
    c.free_space = [] { return 8ull << 30; };
    if (!read_file(argv[2], c.index_html)) return 1;
    WebServer s(lib, imp, c);
    if (!s.start()) return 1;
    printf("http://127.0.0.1:%d PIN %s\n", s.port(), s.pin().c_str());
    fflush(stdout);
    std::this_thread::sleep_for(std::chrono::minutes(5));
}
