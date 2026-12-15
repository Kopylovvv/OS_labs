#!/bin/sh
set -eu
export LC_ALL=C

labs=$(cd "$(dirname "$0")/../.." && pwd)
dir=$(mktemp -d "${1:-/tmp}/course.XXXXXX")
out=$(cd "$dir" && pwd)
echo "$out"
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT

for lab in 2 3 4 5 6_7_8; do
    cmake -S "$labs/$lab/src" -B "$build/$lab" \
        -DCMAKE_BUILD_TYPE=Release > "$out/$lab.build"
    cmake --build "$build/$lab" -j 2 >> "$out/$lab.build"
done

trace() {
    name=$1
    shift
    echo "== $name =="
    strace -ff -y -s 96 -o "$out/$name.trace" "$@" \
        > "$out/$name.out" 2> "$out/$name.err" || {
        cat "$out/$name.err" >&2
        exit 1
    }
    cat "$out/$name.out" "$out/$name.err"
}

for lab in 2 4; do
    cd "$build/$lab"
    printf 'a   b\n' | trace "lab$lab" ./parent ./child1 ./child2
done
printf 'A B\n' | cmp - "$out/lab2.out"
cmp "$out/lab2.out" "$out/lab4.out"

cd "$build/3"
for n in 1 4; do
    trace "lab3-t$n" ./determinant -t "$n" -w 1 \
        "$labs/3/src/tests/data/matrix3.txt"
    grep -qx "threads=$n" "$out/lab3-t$n.out"
    grep -qx 'determinant=-306' "$out/lab3-t$n.out"
    for log in "$out/lab3-t$n.trace."*; do
        echo "TID=${log##*.}"
    done
done

cd "$build/5"
printf '2 10\n' | trace linked ./program1
printf '2 10\n0\n2 10\n' | trace dynamic ./program2
printf '1010\n' | cmp - "$out/linked.out"
printf '1010\n101\n' | cmp - "$out/dynamic.out"

cd "$build/6_7_8"
{
    printf 'create 10\ncreate 20\nheartbit 200\n'
    printf 'exec 20 A1 7\nexec 20 A1\n'
    sleep 1
    printf 'exit\n'
} | trace nodes ./controller
grep -qx 'Ok:20: 7' "$out/nodes.out"
grep -q '20 2 beat' "$out"/nodes.trace.*
