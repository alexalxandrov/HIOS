#!/usr/bin/env python3
"""Run seL4Test's interactive QEMU simulator non-interactively in CI.

The upstream `./simulate` script starts QEMU in an interactive terminal and
expects a human to press Ctrl-A, then X to exit. This wrapper watches the
serial output for seL4Test's documented success marker, sends that escape
sequence, and reports failure if the marker is absent or QEMU does not exit.
"""
from __future__ import annotations

import argparse
import errno
import os
import pty
import select
import signal
import subprocess
import sys
import time
import tty

SUCCESS_MARKER = b"All is well in the universe"


def send_qemu_exit(master_fd: int) -> None:
    """Send QEMU's -nographic Ctrl-A/X exit sequence to the PTY."""
    try:
        os.write(master_fd, b"\x01x")
    except OSError:
        pass


def stop_process_group(process: subprocess.Popen[bytes], grace: float = 5.0) -> None:
    """Stop the simulator and any QEMU child processes it started."""
    if process.poll() is not None:
        return
    try:
        os.killpg(process.pid, signal.SIGTERM)
    except ProcessLookupError:
        pass
    try:
        process.wait(timeout=grace)
        return
    except subprocess.TimeoutExpired:
        pass
    try:
        os.killpg(process.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    try:
        process.wait(timeout=grace)
    except subprocess.TimeoutExpired:
        print("[HIOS] ERROR: simulator did not terminate after SIGKILL", file=sys.stderr)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--timeout",
        type=float,
        default=900.0,
        help="maximum seconds to wait for the success marker (default: 900)",
    )
    parser.add_argument(
        "--exit-grace",
        type=float,
        default=20.0,
        help="seconds to wait for QEMU to exit after the success marker (default: 20)",
    )
    args = parser.parse_args()
    if args.timeout <= 0 or args.exit_grace <= 0:
        parser.error("--timeout and --exit-grace must be positive")

    master_fd, slave_fd = pty.openpty()
    tty.setraw(slave_fd)
    try:
        process = subprocess.Popen(
            ["./simulate"],
            stdin=slave_fd,
            stdout=slave_fd,
            stderr=slave_fd,
            close_fds=True,
            start_new_session=True,
        )
    except Exception:
        os.close(master_fd)
        os.close(slave_fd)
        raise
    os.close(slave_fd)

    deadline = time.monotonic() + args.timeout
    exit_deadline: float | None = None
    recent_output = b""
    success_seen = False
    return_code: int | None = None

    print("[HIOS] Started upstream ./simulate under a pseudo-terminal.", flush=True)
    try:
        while True:
            now = time.monotonic()
            if not success_seen and now >= deadline:
                print(
                    f"\n[HIOS] ERROR: success marker not seen within {args.timeout:.0f}s; stopping QEMU.",
                    flush=True,
                )
                send_qemu_exit(master_fd)
                stop_process_group(process)
                return 1

            if success_seen and exit_deadline is not None and now >= exit_deadline:
                print(
                    f"\n[HIOS] ERROR: QEMU did not exit within {args.exit_grace:.0f}s after success; stopping it.",
                    flush=True,
                )
                stop_process_group(process)
                return 1

            wait_time = 0.2
            if not success_seen:
                wait_time = min(wait_time, max(0.0, deadline - now))
            elif exit_deadline is not None:
                wait_time = min(wait_time, max(0.0, exit_deadline - now))

            readable, _, _ = select.select([master_fd], [], [], wait_time)
            if readable:
                try:
                    chunk = os.read(master_fd, 65536)
                except OSError as exc:
                    if exc.errno == errno.EIO:
                        chunk = b""
                    else:
                        raise
                if chunk:
                    sys.stdout.buffer.write(chunk)
                    sys.stdout.buffer.flush()
                    recent_output = (recent_output + chunk)[-8192:]
                    if not success_seen and SUCCESS_MARKER in recent_output:
                        success_seen = True
                        print(
                            "\n[HIOS] SUCCESS marker observed; sending Ctrl-A/X to close QEMU.",
                            flush=True,
                        )
                        send_qemu_exit(master_fd)
                        exit_deadline = time.monotonic() + args.exit_grace

            return_code = process.poll()
            if return_code is not None:
                # Drain output already buffered before closing the PTY.
                while True:
                    ready, _, _ = select.select([master_fd], [], [], 0)
                    if not ready:
                        break
                    try:
                        chunk = os.read(master_fd, 65536)
                    except OSError as exc:
                        if exc.errno == errno.EIO:
                            break
                        raise
                    if not chunk:
                        break
                    sys.stdout.buffer.write(chunk)
                    sys.stdout.buffer.flush()
                    recent_output = (recent_output + chunk)[-8192:]
                    if not success_seen and SUCCESS_MARKER in recent_output:
                        success_seen = True
                break

        if not success_seen:
            print(
                f"\n[HIOS] ERROR: ./simulate exited with status {return_code} before the success marker.",
                file=sys.stderr,
                flush=True,
            )
            return 1
        if return_code != 0:
            print(
                f"\n[HIOS] ERROR: QEMU exited with status {return_code} after the success marker.",
                file=sys.stderr,
                flush=True,
            )
            return 1
        print("[HIOS] PASS: seL4Test success marker observed and QEMU exited cleanly.", flush=True)
        return 0
    finally:
        if process.poll() is None:
            stop_process_group(process)
        os.close(master_fd)


if __name__ == "__main__":
    raise SystemExit(main())
