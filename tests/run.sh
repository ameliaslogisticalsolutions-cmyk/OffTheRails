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
inc="-I../src -I.. -I../src/vise -I$sdk/crates/pengvin-mod/include -I$sdk/mods/sdk/include"
for t in freight side_job job_loco waiting signalling ui drive florida placer kept career pay timetable route; do
    ${CXX:-c++} -std=c++17 -O1 -w $inc ${t}_test.cpp -o $out/$t -ldl
done
${CXX:-c++} -std=c++17 -O1 -w $inc limits_test.cpp -o $out/limits -ldl
$out/limits | tail -n 1
$out/florida | tail -n 1
$out/kept | tail -n 1
(rm -rf $out/driver && mkdir -p $out/driver && $out/career $out/driver) | tail -n 1
$out/pay | tail -n 1
$out/timetable | tail -n 1
$out/route | tail -n 1
(cd $out && mkdir -p placed && cd placed && ../placer .) | tail -n 1
$out/freight | tail -n 1
$out/side_job | tail -n 1
$out/job_loco | tail -n 1
${CXX:-c++} -std=c++20 -O1 -w $inc handles_test.cpp -o $out/handles && $out/handles | tail -n 1
$out/waiting | tail -n 1
$out/signalling | tail -n 1
$out/ui | tail -n 1
# With a data folder the train menu and own track run too. This one takes some minutes.
rm -rf $out/data && mkdir -p $out/data
DATA="$(cd $out/data && pwd)" $out/drive ../build/OffTheRails/OffTheRails.so > $out/drive.txt || { grep FAIL $out/drive.txt; exit 1; }
tail -n 1 $out/drive.txt
if [ -n "$LUAU" ]; then
    awk '/^SCRIPT\(\)/ { print "do"; while ((getline line < "../mod/scripts/off_the_rails_stations.luau") > 0) if (line !~ /^--!strict/) print line; print "end"; next } { print }' \
        map_script_test.luau > $out/map.luau
    "$LUAU" $out/map.luau | tail -n 1
    cat uniform_before.luau ../mod/scripts/off_the_rails_office.luau uniform_after.luau > $out/uniform.luau
    "$LUAU" $out/uniform.luau | tail -n 1
    "$LUAU" collect_script_test.luau | tail -n 1
fi
