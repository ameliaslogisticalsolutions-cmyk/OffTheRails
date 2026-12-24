#!/bin/sh
# Runs the tests against what build.sh made. They need no game: each brings a small stand-in for it.
#
#   ./run.sh <PengVIn>        the same folder as for build.sh
#
# With LUAU set to a luau program, the script of the map is tested too.
set -e
[ -f "$1/crates/pengvin-mod/include/pengvin_mod.h" ] || { echo "usage: $0 <PengVIn source folder>"; exit 1; }
sdk="$(cd "$1" && pwd)"
cd "$(dirname "$0")"
out=../build/tests
mkdir -p $out
inc="-I../src -I../src/vise -I$sdk/crates/pengvin-mod/include -I$sdk/mods/sdk/include"
for t in freight waiting signalling ui drive; do
    ${CXX:-c++} -std=c++17 -O1 -w $inc ${t}_test.cpp -o $out/$t -ldl
done
$out/freight | tail -n 1
$out/waiting | tail -n 1
$out/signalling | tail -n 1
$out/ui | tail -n 1
$out/drive ../build/OffTheRails/OffTheRails.so > $out/drive.txt || true
tail -n 1 $out/drive.txt
if [ -n "$LUAU" ]; then
    awk '/^SCRIPT\(\)/ { print "do"; while ((getline line < "../mod/scripts/off_the_rails_stations.luau") > 0) if (line !~ /^--!strict/) print line; print "end"; next } { print }' \
        map_script_test.luau > $out/map.luau
    "$LUAU" $out/map.luau | tail -n 1
fi
