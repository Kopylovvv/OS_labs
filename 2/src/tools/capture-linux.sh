#!/bin/sh
set -eu
task_root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$task_root"
if [ "$(uname -s)" != Linux ]; then
    echo 'Run this script in Linux with CMake, a C compiler and strace.' >&2
    exit 1
fi
output=${1:-/tmp/lab2-evidence}
build=${2:-/tmp/lab2-build}
mkdir -p "$output"
{
    uname -a
    cat /etc/os-release
    cc --version
    cmake --version
    strace --version
} > "$output/environment.txt" 2>&1
cmake -S src -B "$build" -DCMAKE_BUILD_TYPE=Release > "$output/build.txt" 2>&1
cmake --build "$build" --parallel >> "$output/build.txt" 2>&1
ctest --test-dir "$build" --output-on-failure > "$output/tests.txt" 2>&1
printf 'hello   world\n  a    b  \n' > "$output/input.txt"
strace -f -s 256 -o "$output/strace.txt" \
    "$build/parent" "$build/child1" "$build/child2" \
    < "$output/input.txt" > "$output/output.txt" 2> "$output/processes.txt"
printf 'HELLO WORLD\n A B \n' > "$output/expected.txt"
cmp "$output/expected.txt" "$output/output.txt"
{
    printf '$ strace -f -s 256 -o %s/strace.txt %s/parent %s/child1 %s/child2 < %s/input.txt\n' \
        "$output" "$build" "$build" "$build" "$output"
    echo 'Input:'
    cat "$output/input.txt"
    echo 'Output:'
    cat "$output/output.txt"
    echo 'Process diagnostics:'
    cat "$output/processes.txt"
    echo 'Tests:'
    cat "$output/tests.txt"
} > "$output/demo.txt"
grep -E 'pipe2?\(|clone3?\(|fork\(|dup[23]\(|execve\(|read\(|write\(|close\(|wait4\(|poll\(|ppoll\(|fcntl\(' \
    "$output/strace.txt" > "$output/strace-extract.txt" || true
printf 'Linux build, tests and real full strace saved in %s.\n' "$output"
