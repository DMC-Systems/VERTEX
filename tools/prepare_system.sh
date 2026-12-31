#!/bin/sh
# Put third_party/ulaunch into the VERTEX state: pinned commit + patches + overlay.
set -e
cd "$(dirname "$0")/.."
UL=third_party/ulaunch
git -C $UL checkout -q -- projects libs/uCommon
for p in system/patches/*.patch; do git -C $UL apply "../../$p"; done
git -C $UL/libs/Atmosphere-libs checkout -q -- libvapours libstratosphere
for p in system/patches/atmosphere-libs/*.patch; do git -C $UL/libs/Atmosphere-libs apply "$PWD/$p"; done
cp -r system/overlay/. $UL/
python3 tools/gen_results.py $UL >/dev/null
