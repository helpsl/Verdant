#!/bin/bash
# compare_hashes.sh old.html new.html workdir: hashes every preset's meshes (positions,
# normals, colours, UVs, indices; not wind) under both generators, using the OLD file's
# preset values, one preset per process. Prints the presets that differ, or IDENTICAL.
# A new parameter that is off by default must leave every preset IDENTICAL.
# HASH_SEASON=1 (passed on to hashrun.js): leaves at each plant's season, so spruce fits
# in memory (both pages must take the season in expandLeafInstances: 2026-11-30 on).
# Keep the old page as one file before changing src/ (node tools/build_page.js old.html):
# the page loads src/ beside it, so a copy of index.html alone would read the new src/.
T=$(cd "$(dirname "$0")" && pwd); old=$1; new=$2; W=$3; mkdir -p "$W"
ulimit -v 24000000
node "$T/extract.js" "$old" "$W/a.js"; node "$T/extract.js" "$new" "$W/b.js"
node "$T/presets_dump.js" "$W/a.js" > "$W/presets.json"
: > "$W/a.txt"; : > "$W/b.txt"
for k in $(node -e "console.log(Object.keys(require('$W/presets.json')).join(' '))"); do
  for x in a b; do timeout 900 node --max-old-space-size=14000 "$T/hashrun.js" "$W/$x.js" "$W/presets.json" "$k" >> "$W/$x.txt" 2>&1 || echo "$k FAILED" >> "$W/$x.txt"; done
done
echo "$(wc -l < "$W/b.txt") presets"
diff "$W/a.txt" "$W/b.txt" | grep '^>' | awk '{print "differs:",$2}'
diff -q "$W/a.txt" "$W/b.txt" >/dev/null && echo IDENTICAL
