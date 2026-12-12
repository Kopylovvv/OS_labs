import os
import select
import signal
import subprocess
import sys
import time


app = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                       start_new_session=True, bufsize=0)


def send(command):
    app.stdin.write((command + "\n").encode())


def read():
    if not select.select([app.stdout], [], [], 5)[0]:
        raise AssertionError("no response in 5 seconds")
    return app.stdout.readline().decode().rstrip("\n")


def check(command, expected):
    send(command)
    actual = read()
    if actual != expected:
        raise AssertionError(f"{command}: expected {expected!r}, got {actual!r}")


def create(node, parent=None):
    send(f"create {node}" if parent is None else f"create {node} {parent}")
    reply = read()
    if not reply.startswith("Ok: "):
        raise AssertionError(f"create {node}: {reply}")
    pid = int(reply[4:])
    if pid <= 1 or pid == app.pid or os.getpgid(pid) != app.pid:
        raise AssertionError(f"unexpected worker PID {pid}")
    return pid


def check_removed(pid):
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return
    raise AssertionError(f"worker {pid} still exists")


try:
    root = create(10, 999)
    middle = create(20)
    create(30)
    create(40)
    check("create 10", "Error: Already exists")
    check("remove 99", "Error: Not found")
    check("exec 99 A1", "Error:99: Not found")
    check("exec 10 A1 7", "Ok:10")
    check("exec 30 A1", "Ok:30: 'A1' not found")
    check("exec 10 A1 -5", "Ok:10")
    check("exec 10 A1", "Ok:10: -5")
    check("exec 40 A1 42", "Ok:40")
    check("remove 20", "Ok")
    check_removed(middle)
    check("exec 40 A1", "Ok:40: 42")
    check("remove 10", "Ok")
    check_removed(root)
    check("exec 40 A1", "Ok:40: 42")
    check("exec 10 A1", "Error:10: Not found")
    check("remove 30", "Ok")
    check("remove 40", "Ok")
    print("PASS: local dictionaries, errors and tree removal")

    root = create(10)
    left = create(20)
    right = create(30)
    check("exec 10 A1", "Ok:10: 'A1' not found")
    os.kill(left, signal.SIGSTOP)
    try:
        send("exec 20 A1 8")
        check("exec 30 A1 9", "Ok:30")
    finally:
        os.kill(left, signal.SIGCONT)
    if read() != "Ok:20":
        raise AssertionError("missing delayed result")
    check("exec 20 A1", "Ok:20: 8")
    print("PASS: asynchronous requests")

    check("heartbit 100", "Ok")
    time.sleep(0.6)
    check("exec 30 A1", "Ok:30: 9")
    start = time.monotonic()
    os.kill(left, signal.SIGKILL)
    notice = read()
    if notice != "Heartbit: node 20 is unavailable now":
        raise AssertionError(f"wrong heartbit notification: {notice!r}")
    if time.monotonic() - start < 0.2:
        raise AssertionError("heartbit notification arrived too early")
    check("exec 20 A1", "Error:20: Node is unavailable")
    check("exec 10 A1 3", "Ok:10")
    check("exec 30 A1", "Ok:30: 9")
    print("PASS: heartbit and surviving nodes")

    app.stdin.close()
    if app.wait(timeout=5) != 0:
        raise AssertionError("controller failed at EOF")
    for pid in (root, left, right):
        check_removed(pid)
    print("PASS: EOF and process cleanup")
except BaseException:
    try:
        os.killpg(app.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    app.wait()
    raise
