#!/bin/sh
set -eu
cd "$(dirname "$0")"

build=build/profile
binary=$build/order_book_benchmarks
data=$build/perf.data

usage() {
    cat <<'HELP'
Usage:
  ./perf.sh                      List available benchmarks
  ./perf.sh NAME_OR_NUMBER       Record one benchmark and open the report
  ./perf.sh stat NAME_OR_NUMBER  Count CPU cycles and instructions
  ./perf.sh report               Reopen the last recording

Example: ./perf.sh BM_CancelShuffled/orders:10000
HELP
}

report() {
    if [ ! -s "$data" ]; then
        echo "No recording yet. Run ./perf.sh NAME_OR_NUMBER first." >&2
        exit 1
    fi
    exec perf report -i "$data"
}

case "$#:${1-}" in
    1:-h|1:--help) usage; exit 0 ;;
    1:report) report ;;
    0:|1:list|1:--list) mode=list ;;
    2:stat) mode=stat; shift ;;
    1:stat) usage >&2; exit 2 ;;
    1:*) mode=record ;;
    *) usage >&2; exit 2 ;;
esac

if [ "$mode" != list ] && ! command -v perf >/dev/null 2>&1; then
    echo "Install perf in Ubuntu with: sudo apt install linux-perf" >&2
    exit 1
fi

cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_BENCHMARKS=ON -DBUILD_TESTING=OFF \
    -DCMAKE_CXX_FLAGS="-march=native -g" \
    -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON
cmake --build "$build" --target order_book_benchmarks --parallel 4

names=$("$binary" --benchmark_list_tests)
if [ "$mode" = list ]; then
    usage
    printf '\n%s\n' "$names" | nl -b t
    exit 0
fi

# Resolve a menu number or an exact name before starting perf.
case "$1" in
    ''|*[!0-9]*) name=$1 ;;
    *) name=$(printf '%s\n' "$names" | awk -v n="$1" 'NR == n') ;;
esac
if [ -z "$name" ] || ! printf '%s\n' "$names" | grep -Fxq -- "$name"; then
    echo "Unknown benchmark '$1'. Run ./perf.sh to see the list." >&2
    exit 2
fi

# Anchor the filter so orders:1000 cannot also select orders:10000.
pattern=$(printf '%s\n' "$name" | sed 's/[][\\.^$*+?(){}|]/\\&/g')
set -- "$binary" "--benchmark_filter=^$pattern$" --benchmark_min_time=3s
echo "Profiling $name (perf also samples setup and cleanup)."
if [ "$mode" = stat ]; then
    exec perf stat -e cycles:u,instructions:u -- "$@"
fi

perf record --all-user --user-callchains -e cpu-clock:u -F 499 \
    --call-graph dwarf -o "$data" -- "$@"
echo "Saved $data. Reopen with ./perf.sh report."
report
