#!/usr/bin/env bash
# Exercise the hook with a conflicting shell interpreter and a relocated build.
set -euo pipefail
hook=$1
python=$2
fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT
cd "$fixture"
git init --quiet
mkdir -p build/dev tools/vanguard bin
printf '#!/bin/sh\nexit 42\n' >bin/python3
chmod +x bin/python3
export PATH="$fixture/bin:$PATH"
cat >tools/vanguard/vanguard.py <<'PY'
import os
import sys

assert sys.executable == os.environ["EXPECTED_PYTHON"]
assert sys.argv[1:] == ["hook-run", "pre-push", os.getcwd()]
sys.exit(int(os.environ["GATE_RESULT"]))
PY

export EXPECTED_PYTHON="$python" GATE_RESULT=0
printf '%s\n%s\n' "$python" "$fixture/tools/vanguard/vanguard.py" >build/dev/pre-push.paths
"$hook"
export GATE_RESULT=17
result=0
"$hook" || result=$?
test "$result" = 17
mv build/dev/pre-push.paths build/dev/saved.paths
if "$hook" 2>error; then exit 1; fi
grep -q 'cmake --preset dev' error
mv build/dev/saved.paths build/dev/pre-push.paths
export GATE_RESULT=0
"$hook"
