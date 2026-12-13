#!/usr/bin/env python3
"""Run tt++ under lldb on a real pseudo-terminal and snapshot the string pool.

Round 2 copy of ../lldb_run.py. Changes: it imports the patched
lldb_pool.py that sits next to this file (PR #320 layout and invariants),
or another module next to it named by $POOL_MODULE (lldb_dump for the
diagnostic entry dump).

usage: lldb_run.py TIMEOUT_SECONDS TT_BINARY SCRIPT.tin OUT_PREFIX

Writes:
  OUT_PREFIX.pty.raw          bytes tt++ wrote to its terminal, unmodified
  OUT_PREFIX.snapshots.jsonl  one record per #INFO MEMORY print (lldb_pool.py)
  OUT_PREFIX.lldb.log         lldb's own batch output

The inferior's stdio is pointed at an 80x24 pty created here; with the pty
lldb creates by default (0x0) the baseline binary crashes in add_line_screen.
A single breakpoint sits on the first instruction of tintin_printf2. Its
callback only reads memory and registers, then lets the process continue.
"""
import fcntl
import os
import pty
import signal
import struct
import subprocess
import sys
import termios
import threading


def drain(fd, path, stop):
    with open(path, "wb") as out:
        while True:
            try:
                data = os.read(fd, 65536)
            except OSError:
                break

            if not data:
                break

            out.write(data)
            out.flush()


def main():
    if len(sys.argv) != 5:
        sys.stderr.write(__doc__)
        return 2

    limit = float(sys.argv[1])
    binary = sys.argv[2]
    script = sys.argv[3]
    prefix = sys.argv[4]

    here = os.path.dirname(os.path.abspath(__file__))
    module = os.environ.get("POOL_MODULE", "lldb_pool")

    master, slave = pty.openpty()
    fcntl.ioctl(master, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))
    slave_name = os.ttyname(slave)

    stop = threading.Event()
    reader = threading.Thread(target=drain, args=(master, prefix + ".pty.raw", stop), daemon=True)
    reader.start()

    env = dict(os.environ)
    env["POOL_SNAPSHOT_OUT"] = prefix + ".snapshots.jsonl"

    cmd = [
        "lldb", "-b",
        "-o", "command script import %s" % os.path.join(here, module + ".py"),
        "-o", "settings set target.env-vars TERM=xterm",
        "-o", "breakpoint set -n tintin_printf2 -K false",
        "-o", "breakpoint command add -F %s.on_tintin_printf2 1" % module,
        "-o", "process launch -i %s -o %s -e %s -- -G %s" % (slave_name, slave_name, slave_name, script),
        "-o", "process status",
        "--", binary,
    ]

    with open(prefix + ".lldb.log", "wb") as log:
        proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT, env=env, start_new_session=True)

        try:
            code = proc.wait(timeout=limit)
        except subprocess.TimeoutExpired:
            # only the lldb we started (and the inferior it owns) is signalled
            os.killpg(proc.pid, signal.SIGKILL)
            proc.wait()
            sys.stderr.write("lldb_run: timeout after %gs, lldb %d killed\n" % (limit, proc.pid))
            code = 124

    os.close(slave)
    reader.join(timeout=2)
    os.close(master)

    sys.stderr.write("lldb_run: lldb exited %d\n" % code)

    return code


if __name__ == "__main__":
    sys.exit(main())
