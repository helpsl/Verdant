#!/bin/bash
# typecheck.sh: checks the worker and the client (plain JS with JSDoc) against the API
# types (api/Verdant.d.ts), and the generator's DEFAULTS and presets against the typed
# parameters (api/PlantParams.d.ts), with tsc, a development tool (npm install in tools/; the page
# never loads it). Two projects: the worker's and the page's globals differ.
T=$(cd "$(dirname "$0")" && pwd)
[ -x "$T/node_modules/.bin/tsc" ] || { echo "run: (cd $T && npm install)"; exit 2; }
rc=0
for p in worker client; do "$T/node_modules/.bin/tsc" -p "$T/tsconfig.$p.json" || rc=1; done
node "$T/ParamsCheck.js" || rc=1   # DEFAULTS and every preset against api/PlantParams.d.ts
node "$T/../cpp/tools/GenerateConstants.mjs" --check || rc=1   # the JS/TS constants are what the C header makes
[ $rc = 0 ] && echo "types OK"
exit $rc
