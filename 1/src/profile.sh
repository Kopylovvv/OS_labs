#!/bin/sh
set -eu
export LC_ALL=C

dir=$(mktemp -d "${1:-/tmp}/grep.XXXXXX")
cd "$dir"
pwd

awk 'BEGIN {
    for (i = 1; i <= 32768; i++) {
        if (i == 2) print "ERROR A"
        else if (i == 32768) print "ERROR B"
        else printf "OK%05d\n", i
    }
}' > events.log

run() {
    name=$1
    expected=$2
    shift 2
    status=0
    strace -f -y -o "$name.trace" grep -n "$@" \
        > "$name.out" 2> "$name.err" || status=$?
    cat "$name.out" "$name.err"
    if [ "$status" -ne "$expected" ]; then
        echo "$name: unexpected exit code $status" >&2
        exit 1
    fi
    printf '%-8s exit=%d  ' "$name" "$status"
    awk '$2 ~ /^read\([0-9]+<.*\/events\.log>,/ {
        calls++
        if ($NF > 0) bytes += $NF
    }
    END {printf "reads=%d  bytes=%d\n\n", calls, bytes}' "$name.trace"
}

run all     0 ERROR events.log
run first   0 -m 1 ERROR events.log
run last    0 -m 1 "ERROR B" events.log
run none    1 WARN events.log
run missing 2 ERROR absent.log

printf '2:ERROR A\n32768:ERROR B\n' | cmp - all.out
printf '2:ERROR A\n' | cmp - first.out
printf '32768:ERROR B\n' | cmp - last.out
test ! -s none.out
test ! -s missing.out
grep -q 'absent.log.*ENOENT' missing.trace

awk '$2 ~ /^[a-z0-9_]+\(/ {
    sub(/\(.*/, "", $2)
    count[$2]++
}
END {for (name in count) print name, count[name]}' all.trace | sort
grep -E 'events\.log>|write\(1<|exit_group' all.trace
