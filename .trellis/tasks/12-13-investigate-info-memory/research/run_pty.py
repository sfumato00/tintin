#!/usr/bin/env python3
"""Run a command on a fresh pseudo-terminal and save everything it writes.

tt++ refuses to start without a terminal (reset_terminal: tcsetattr fails on
a pipe), so the offline runs in this task go through this wrapper.

usage: run_pty.py TIMEOUT_SECONDS OUTPUT_FILE COMMAND [ARG...]

- The child gets an 80x24 pty and TERM=xterm. Nothing is ever typed into it.
- OUTPUT_FILE receives the bytes read from the pty, unmodified.
- The exit code and wall time of the child are reported on stderr.
- If the child is still alive after TIMEOUT_SECONDS it is killed (only the
  child this wrapper started) and the wrapper exits 124.
"""
import fcntl
import os
import pty
import select
import signal
import struct
import sys
import termios
import time


def main():
    if len(sys.argv) < 4:
        sys.stderr.write(__doc__)
        return 2

    limit = float(sys.argv[1])
    out_path = sys.argv[2]
    cmd = sys.argv[3:]

    pid, fd = pty.fork()

    if pid == 0:
        os.environ["TERM"] = "xterm"
        os.execvp(cmd[0], cmd)

    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))

    started = time.monotonic()
    deadline = started + limit
    timed_out = False
    status = None

    with open(out_path, "wb") as out:
        while True:
            remaining = deadline - time.monotonic()

            if remaining <= 0:
                timed_out = True
                break

            ready, _, _ = select.select([fd], [], [], min(remaining, 0.5))

            if ready:
                try:
                    data = os.read(fd, 65536)
                except OSError:
                    data = b""

                if not data:
                    break

                out.write(data)
            else:
                done, status = os.waitpid(pid, os.WNOHANG)

                if done:
                    break

                status = None

    if timed_out:
        os.kill(pid, signal.SIGKILL)

    if status is None:
        _, status = os.waitpid(pid, 0)

    os.close(fd)

    if timed_out:
        sys.stderr.write("run_pty: timeout after %gs, child %d killed\n" % (limit, pid))
        return 124

    if os.WIFEXITED(status):
        code = os.WEXITSTATUS(status)
    else:
        code = 128 + os.WTERMSIG(status)

    sys.stderr.write("run_pty: child %d exited %d after %.2fs\n" % (pid, code, time.monotonic() - started))

    return code


if __name__ == "__main__":
    sys.exit(main())
