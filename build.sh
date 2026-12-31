#!/bin/sh
# Builds build/OffTheRails, the folder that goes into the mods folder.
#
#   ./build.sh <PengVIn> [<VISE>]
#
# <PengVIn>  a copy of the launcher's source, for its mod headers. They are not in this repository.
# <VISE>     a folder with another vise.h, if you do not want the one in src/vise.
set -e
[ -f "$1/crates/pengvin-mod/include/pengvin_mod.h" ] || { echo "usage: $0 <PengVIn source folder> [<folder with vise.h>]"; exit 1; }
cd_="$(cd "$(dirname "$0")" && pwd)"
sdk="$(cd "$1" && pwd)"
vise="${2:-$cd_/src/vise}"
vise="$(cd "$vise" && pwd)"
out="$cd_/build/OffTheRails"
rm -rf "$out"
mkdir -p "$out"
cp -r "$cd_/mod/." "$out/"
cd "$cd_/src"
${CXX:-c++} -std=c++17 -O2 -Wall -Wextra -fPIC -shared -fvisibility=hidden -fvisibility-inlines-hidden -fno-gnu-unique \
    -Wl,-z,defs -Wl,-z,now -Wl,-z,relro -Wl,--version-script=exports.map -I"$vise" -I"$sdk/crates/pengvin-mod/include" -I"$sdk/mods/sdk/include" \
    main.cpp depot.cpp hirail.cpp placer.cpp -o "$out/OffTheRails.so"
strip --strip-debug "$out/OffTheRails.so"
exports="$(nm -D --defined-only "$out/OffTheRails.so" | awk '{print $3}')"
[ "$exports" = pengvin_mod_entry ] || { echo "the library should export only pengvin_mod_entry, but has:"; echo "$exports"; exit 1; }
echo "built $out"
