#!/usr/bin/env bash
#
# mayhem/test.sh — run revng's own model unit tests (Boost.Test, built by mayhem/build.sh with normal
# flags) and report CTRF counts. The tests assert parsed/serialized model values, diffs and container
# behavior, so a neutered library or test binary fails here.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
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

TEST_DIR="$SRC/mayhem/build-test"
passed=0 failed=0 skipped=0
for t in test_model test_model_type test_keyedobjectscontainers; do
  bin="$TEST_DIR/$t"
  if [ ! -x "$bin" ]; then
    echo "missing test binary $bin (mayhem/build.sh should have built it)" >&2
    failed=$((failed + 1)); continue
  fi
  out="$("$bin" --report_level=short --color_output=no 2>&1)"; rc=$?
  echo "$out" | tail -n 5
  p=$(echo "$out" | sed -nE 's/.* ([0-9]+) test cases? out of [0-9]+ passed.*/\1/p' | head -n1)
  f=$(echo "$out" | sed -nE 's/.* ([0-9]+) test cases? out of [0-9]+ failed.*/\1/p' | head -n1)
  s=$(echo "$out" | sed -nE 's/.* ([0-9]+) test cases? out of [0-9]+ skipped.*/\1/p' | head -n1)
  if [ -z "$p" ]; then
    # No Boost.Test report: the runner did not run its cases.
    echo "$t: no test report (rc=$rc)" >&2
    failed=$((failed + 1)); continue
  fi
  passed=$((passed + p)); failed=$((failed + ${f:-0})); skipped=$((skipped + ${s:-0}))
  [ "$rc" -eq 0 ] || [ -n "$f" ] || failed=$((failed + 1))
done

emit_ctrf "boost-test" "$passed" "$failed" "$skipped"
