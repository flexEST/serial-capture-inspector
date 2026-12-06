#!/bin/sh
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -pedantic inspector.cpp -o "$work/inspect"
inspect="$work/inspect"
run() {
    expected=$1
    shift
    code=0
    "$inspect" "$@" >"$work/out" 2>"$work/err" || code=$?
    [ "$code" -eq "$expected" ] || { cat "$work/out" "$work/err"; exit 1; }
}
has() { grep -F -- "$1" "$work/out" >/dev/null; }
run 0 100 10 examples/baseline.tsv
has "channel=fan accepted=4 intervals=3 gaps=0"
has "min_ms=100 mean_ms=100.00 max_ms=100"
run 1 100 10 examples/faulty.tsv examples/baseline.tsv
has "line=6 issue=malformed"
has "issue=duplicate-time channel=fan"
has "issue=gap channel=temp elapsed_ms=300"
has "compare channel=temp mean_delta_ms=100.00 capture_gaps=1 baseline_gaps=0"
printf '0\ttemp\t1\r\n90\ttemp\t2\r\n200\ttemp\t2\r\n' > "$work/bounds"
run 0 100 10 "$work/bounds"
has 'min_ms=90 mean_ms=100.00 max_ms=110'
printf '0\ttemp\t1\n89\ttemp\t2\n88\ttemp\t3\n189\ttemp\t4\n' > "$work/order"
run 1 100 10 "$work/order"
has 'issue=early channel=temp elapsed_ms=89'
has 'issue=out-of-order channel=temp time_ms=88 last_ms=89'
has 'accepted=3 intervals=2 gaps=0 early=1 sequence_errors=1'
printf '0\ttemp\t3\n' > "$work/short"
run 1 100 10 "$work/short" examples/baseline.tsv
has 'channel=fan status=missing-capture'
has 'channel=temp status=insufficient-intervals'
printf '0\ttemp\tnan\n' > "$work/bad"
run 2 100 10 "$work/bad"
grep -F 'no usable readings' "$work/err" >/dev/null
run 2 100 100 examples/baseline.tsv
run 2 100 10 "$work/no-file"
printf '0\ttemp\t1\n9223372036854775807\ttemp\t2\n' > "$work/large"
run 1 9223372036854775806 2 "$work/large" examples/baseline.tsv
has 'capture channel=temp accepted=2 intervals=1 gaps=0'
echo '9 CLI scenarios passed'
