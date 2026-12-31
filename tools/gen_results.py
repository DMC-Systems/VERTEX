#!/usr/bin/env python3
"""Generate uLaunch's ul_Results.gen.hpp offline.

Upstream downloads Atmosphere's result headers from the GitHub API. For a
reproducible build we read them from the pinned Atmosphere-libs submodule.
"""
import glob, os, runpy, sys, types

UL = os.path.abspath(sys.argv[1])
# arc.py imports requests at module level but we never let it reach the network.
sys.modules.setdefault("requests", types.ModuleType("requests"))
sys.path.insert(0, os.path.join(UL, "arc"))
import arc_db_gen  # noqa: E402

RESULTS = os.path.join(UL, "libs/Atmosphere-libs/libvapours/include/vapours/results")
arc_db_gen.query_ams_rc_hpps = lambda: sorted(glob.glob(RESULTS + "/*_results.hpp"))
arc_db_gen.load_remote_rc_hpp = arc_db_gen.load_local_rc_hpp

INC = os.path.join(UL, "libs/uCommon/include/ul")
for argv in (["arc.py", "gen_db", "default+" + os.path.join(INC, "ul_Results.rc.hpp")],
             ["arc.py", "gen_cpp", "rc", "UL", os.path.join(INC, "ul_Results.gen.hpp")]):
    sys.argv = argv
    runpy.run_path(os.path.join(UL, "arc", "arc.py"), run_name="__main__")
