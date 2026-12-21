#!/bin/sh
# Integration test against an already-running loopback Wrangler instance.
# The upload contains one invented test value. Delete it again on exit.
set -eu
cd "$(dirname "$0")"
client=../build/pulse-cloud-test
export PULSE_URL="http://127.0.0.1:${PORT:-8787}"
set -a
. ./.dev.vars
set +a
dir=$(mktemp -d)
id=
cleanup() {
  if [ -n "$id" ]; then "$client" delete "$id"; fi
  rm -rf "$dir"
}
trap cleanup EXIT
test "$(curl -s -o /dev/null -w '%{http_code}' "$PULSE_URL/v1/results")" = 401
cat >"$dir/test.csv" <<'DATA'
Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume
time,Processor,Single thread,M iter/s,101,101,,,OK,4,Quick,PRIVATE_CPU,PRIVATE_GPU,PRIVATE_VOLUME
DATA
"$client" preview "$dir/test.csv" | python3 -c 'import json,sys; r=json.load(sys.stdin); assert set(r)=={"platform","profile","values","version"} and r["values"]==[101]+[None]*11'
id=$("$client" upload "$dir/test.csv" | python3 -c 'import sys,json; print(json.load(sys.stdin)["id"])')
"$client" list | python3 -c 'import json,sys; assert any(row["id"]==sys.argv[1] for row in json.load(sys.stdin))' "$id"
echo "Local D1 test passed. Removing synthetic data."
