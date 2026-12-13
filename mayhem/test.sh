#!/usr/bin/env bash
# mayhem/test.sh — run the known-answer self-test that mayhem/build.sh built with the engine's
# normal flags (mayhem/harnesses/selftest.cpp): OBJ loading incl. faces missing UVs/normals,
# image decoding to exact pixels, SVG rasterizing, and the .sdat shader write/read round trip.
# Upstream ships no test suite of its own. Emits a CTRF report; exit non-zero iff a check failed.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

BIN="$SRC/mayhem/build/test/doriax_selftest"
EXPECTED=9   # number of checks in selftest.cpp
if [ ! -x "$BIN" ]; then
  echo "missing $BIN — mayhem/build.sh did not build the self-test" >&2
  emit_ctrf "doriax-selftest" 0 "$EXPECTED"
  exit 1
fi

work="$(mktemp -d)"
out="$(cd "$work" && "$BIN" 2>&1)"; rc=$?
rm -rf "$work"
echo "$out" | grep -E '^(PASS|FAIL) ' || true
passed=$(echo "$out" | grep -c '^PASS ' || true)
failed=$(echo "$out" | grep -c '^FAIL ' || true)
# A run that stops early, or exits non-zero without naming a failure, still fails the missing checks.
missing=$(( EXPECTED - passed - failed ))
[ "$missing" -gt 0 ] && failed=$(( failed + missing ))
[ "$rc" -ne 0 ] && [ "$failed" -eq 0 ] && failed=1
emit_ctrf "doriax-selftest" "$passed" "$failed"
