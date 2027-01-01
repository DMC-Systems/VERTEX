// SPDX-License-Identifier: GPL-2.0-only
// Runs the boot guard of the system service against a folder: applying an
// update, repairing an interrupted one and going back to the old version.
#include <ul/ul_Result.hpp>
#include <ul/os/os_System.hpp>
#include <cstring>
#include <vertex/update.hpp>
#include <vertex/util.hpp>
std::string g_root; bool g_combo = false;
#define fopen sd_fopen
#define stat(a, b) sd_stat(a, b)
#define rename sd_rename
#define remove sd_remove
#define mkdir sd_mkdir
#include "../system/overlay/projects/uSystem/source/ul/system/vertex/vertex_Guard.cpp"
#undef fopen
#undef stat
#undef rename
#undef remove
#undef mkdir

static int failed = 0, total = 0;
#define CHECK(c) do { total++; if (!(c)) { failed++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
static void put(const std::string &n, const std::string &d) { auto p = g_root + "/" + n; vertex::make_dirs(p.substr(0, p.rfind('/'))); vertex::write_file_atomic(p, d); }
static std::string get(const std::string &n) { std::string s; return vertex::read_file(g_root + "/" + n, s) ? s : "-"; }
static bool boot() { try { ul::system::vertex::RunBootGuard(); } catch (Rebooted &) { return false; } return true; }

int main() {
    char t[] = "/tmp/vertex-guard-XXXXXX"; g_root = mkdtemp(t);
    const std::string exefs = "atmosphere/contents/0100000000001000/exefs.nsp", u = "vertex/update/";
    auto stage = [&] { put(u + "files/vertex/bin/shell/main", "new"); put(u + "files/vertex/emulators/x.nro", "new"); put(u + "files/" + exefs, "new"); put(u + "list.txt", "vertex/bin/shell/main\nvertex/emulators/x.nro\n" + exefs + "\n"); put(u + "ready", "2\n"); };
    auto old = [&] { put("vertex/bin/shell/main", "old"); put(exefs, "old"); };
    old(); put("vertex/games/a.gb", "game");
    CHECK(boot()); CHECK(get("vertex/bin/shell/main") == "old"); ul::system::vertex::OnShellLaunch(); ul::system::vertex::OnShellHealthy();
    // apply: everything is replaced, the console restarts once
    stage(); CHECK(!boot());
    CHECK(get("vertex/bin/shell/main") == "new" && get("vertex/emulators/x.nro") == "new" && get(exefs) == "new" && get("vertex/games/a.gb") == "game");
    CHECK(get(u + "ready") == "-" && get(u + "old/" + exefs) == "old");
    // three starts that never become healthy bring the old version back, a fourth failure the original HOME menu
    CHECK(boot()); CHECK(boot()); CHECK(boot()); CHECK(!boot());
    CHECK(get("vertex/bin/shell/main") == "old" && get(exefs) == "old" && get("vertex/games/a.gb") == "game" && get(u + "undone") != "-");
    CHECK(boot()); CHECK(boot()); CHECK(boot()); CHECK(!boot()); CHECK(get(exefs) == "-" && get(exefs + ".vertex-off") == "old");
    // power loss between any two files: the next start finishes the job
    for (int cut = 0; cut < 3; cut++) {
        vertex::remove_tree(g_root + "/vertex/update"); vertex::remove_tree(g_root + "/" + exefs + ".vertex-off"); vertex::remove_tree(g_root + "/vertex/emulators"); put("vertex/state/failed_starts", "0\n");
        old(); stage();
        if (cut > 0) { put(u + "old/vertex/bin/shell/main", "old"); vertex::remove_tree(g_root + "/vertex/bin/shell/main"); }
        if (cut > 1) { rename((g_root + "/" + u + "files/vertex/bin/shell/main").c_str(), (g_root + "/vertex/bin/shell/main").c_str()); }
        CHECK(!boot()); CHECK(get("vertex/bin/shell/main") == "new" && get(exefs) == "new" && get(u + "old/vertex/bin/shell/main") == "old"); CHECK(boot());
    }
    // L + Minus still wins after an update
    g_combo = true; CHECK(!boot()); CHECK(get(exefs + ".vertex-off") == "new");
    vertex::remove_tree(g_root);
    printf("%d checks, %d failed\n", total, failed);
    return failed != 0;
}
