import os
import random
import re
import signal
import subprocess
import sys
from pathlib import Path


parent, child1, child2 = map(str, map(Path, sys.argv[1:]))
command = [parent, child1, child2]
checks = 0


def check(condition, name):
    global checks
    if not condition:
        raise AssertionError(name)
    checks += 1
    print(f"PASS: {name}")


def check_resources(log):
    match = re.search(rb"child1=(\d+) child2=(\d+) file=(\S+)", log)
    if not match:
        return
    for value in match.group(1, 2):
        try:
            os.kill(int(value), 0)
        except ProcessLookupError:
            pass
        else:
            raise AssertionError(f"worker {value!r} still exists")
    if Path(os.fsdecode(match[3])).exists():
        raise AssertionError("temporary file still exists")


def run_case(name, data):
    result = subprocess.run(command, input=data, capture_output=True, timeout=15)
    expected = re.sub(b" +", b" ", data.upper())
    check(result.returncode == 0, f"{name}: exit status")
    check(result.stdout == expected, f"{name}: result")
    check_resources(result.stderr)


for name, data in [
    ("empty input", b""),
    ("empty lines", b"\n\n\n"),
    ("ordinary text", b"hello   world\n"),
    ("edge spaces", b"    hello   world    \n"),
    ("spaces only", b"        \n"),
    ("tabs stay unchanged", b"a\t\tb   c\n"),
    ("last line without newline", b"first  line\nlast   line"),
    ("digits and punctuation", b"abc123!?  xyz-42\n"),
    ("long-short-long", b"a " * 600_000 + b"\nx\n" + b"b " * 700_000 + b"\n"),
]:
    run_case(name, data)

rng = random.Random(12)
data = bytes(rng.choice(b"abcXYZ09 !?\t\n") for _ in range(80_000))
run_case("random input", data)

for i in range(40):
    result = subprocess.run(command, input=b"", capture_output=True, timeout=5)
    if result.returncode != 0:
        raise AssertionError(result.stderr)
    check_resources(result.stderr)
check(True, "40 immediate shutdowns without race")

for position in (1, 2):
    args = command.copy()
    args[position] = "/no/such/worker"
    result = subprocess.run(args, input=b"hello\n", capture_output=True, timeout=5)
    check(result.returncode != 0, f"missing child{position}: error detected")
    check_resources(result.stderr)

for stop_signal in (signal.SIGINT, signal.SIGTERM):
    process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE)
    prefix = b""
    while b"file=" not in prefix:
        part = process.stderr.readline()
        if not part:
            raise AssertionError("parent did not start")
        prefix += part
    os.kill(process.pid, stop_signal)
    output, log = process.communicate(timeout=5)
    check(process.returncode != 0, f"{stop_signal.name}: interrupted")
    check_resources(prefix + log)

for worker_index in (1, 2):
    process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE)
    prefix = b""
    while b"file=" not in prefix:
        prefix += process.stderr.readline()
    match = re.search(rb"child1=(\d+) child2=(\d+)", prefix)
    os.kill(int(match[worker_index]), signal.SIGKILL)
    output, log = process.communicate(b"hello   world\n", timeout=5)
    check(process.returncode != 0, f"child{worker_index} crash: detected")
    check_resources(prefix + log)

if sys.platform.startswith("linux"):
    with open("/dev/full", "wb") as full:
        result = subprocess.run(command, input=b"hello\n", stdout=full,
                                stderr=subprocess.PIPE, timeout=5)
    check(result.returncode != 0, "output error: detected")
    check_resources(result.stderr)

result = subprocess.run([parent, "extra"], capture_output=True, timeout=5)
check(result.returncode != 0, "invalid arguments")
for worker in (child1, child2):
    result = subprocess.run([worker, "bad", "2"], capture_output=True, timeout=5)
    check(result.returncode != 0, "invalid worker arguments")

result = subprocess.run([parent], input=b"default  paths\n", capture_output=True, timeout=5)
check(result.returncode == 0 and result.stdout == b"DEFAULT PATHS\n", "default worker paths")
check_resources(result.stderr)
print(f"All {checks} checks passed")
