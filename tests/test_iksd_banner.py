"""Tests for the IKSD greeting banner and server-mode options.

Covers ikslogin() in ckcmai.c, prescan() in ckuus4.c, and cmdlin() in
ckuusy.c.  ikslogin() prints the "Internet Kermit Service ready" banner
in IKSD mode.  wermit enters IKSD mode when passed -A or invoked as
"iksd".  wermit rejects -7 as an invalid option.
"""
import os
import select
import socket
import subprocess
import time

import pytest

from conftest import scaled

BANNER = b"Internet Kermit Service ready at "


def _has_iksd_option(wermit_path):
    """Return True if wermit -h lists the -A option."""
    result = subprocess.run([wermit_path, "-h"], capture_output=True,
                            stdin=subprocess.DEVNULL, timeout=scaled(10))
    return b"\n -A " in result.stdout


IAC, DONT, DO, WONT, WILL = 255, 254, 253, 252, 251


def _refuse_options(data):
    """Return Telnet replies that refuse each option request in data.

    Map each DO request to WONT and each WILL request to DONT.  Ignore
    subnegotiations.
    """
    replies = b""
    i = 0
    while i < len(data) - 2:
        if data[i] == IAC and data[i + 1] in (DO, WILL):
            verb = WONT if data[i + 1] == DO else DONT
            replies += bytes([IAC, verb, data[i + 2]])
            i += 3
        else:
            i += 1
    return replies


def _read_banner(sock, deadline):
    """Read from sock until the Username: prompt, EOF, or deadline.

    Refuse each Telnet option request from the IKSD so negotiation ends
    without waiting for a timeout.  Return the bytes read.
    """
    data = b""
    while b"Username:" not in data:
        left = deadline - time.monotonic()
        if left <= 0:
            break
        ready, _, _ = select.select([sock], [], [], left)
        if not ready:
            break
        chunk = sock.recv(4096)
        if not chunk:
            break
        data += chunk
        replies = _refuse_options(chunk)
        if replies:
            sock.sendall(replies)
    return data


def _iksd_greeting(argv, tmp_path):
    """Start an IKSD with argv on a socket and return its initial output.

    Pass one end of a socket pair as stdin and stdout to emulate inetd.
    Kill the IKSD process after reading the Username: prompt or reaching
    the timeout.
    """
    ours, theirs = socket.socketpair()
    proc = subprocess.Popen(
        argv + ["--dbfile=" + str(tmp_path / "iksd.db")],
        stdin=theirs.fileno(), stdout=theirs.fileno(),
        stderr=subprocess.DEVNULL, close_fds=True, cwd=tmp_path,
        env=dict(os.environ, HOME=str(tmp_path)))
    theirs.close()
    try:
        return _read_banner(ours, time.monotonic() + scaled(20))
    finally:
        ours.close()
        if proc.poll() is None:
            proc.kill()
        proc.wait()


@pytest.mark.parametrize("how", ["dash-A", "named-iksd"])
def test_iksd_banner(wermit_path, tmp_path, how):
    """Verify each IKSD startup mode prints the IKSD banner.

    The IKSD prints the "Internet Kermit Service ready at" banner instead
    of "C-Kermit ready".  The C-Kermit version and the host name follow on
    separate lines.
    """
    if not _has_iksd_option(wermit_path):
        pytest.skip("build has no IKSD support")
    if how == "dash-A":
        argv = [wermit_path, "-A"]
    else:
        link = tmp_path / "iksd"
        os.symlink(wermit_path, str(link))
        argv = [str(link)]
    data = _iksd_greeting(argv, tmp_path)
    assert BANNER in data, data
    assert b"C-Kermit ready" not in data, data
    lines = data[data.index(BANNER):].split(b"\r\n")
    assert lines[1].startswith(b"C-Kermit "), data
    host = subprocess.run(
        [wermit_path, "-H", "-Y", "-C", "echo [\\v(host)], exit"],
        capture_output=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10)).stdout.strip()
    if host != b"[unknown]":
        assert lines[2] == host[1:-1], data


@pytest.mark.parametrize("option", ["-7", "-Y7", "-7Y"])
def test_dash_7_is_invalid(wermit_path, option):
    """Verify wermit rejects -7 alone or bundled as an invalid option.

    wermit exits with status 1 without running the -C commands.  wermit
    prints an invalid command-line option error instead of a banner.
    """
    result = subprocess.run(
        [wermit_path, "-H", option, "-C", "echo RAN, exit"],
        capture_output=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10))
    out = result.stdout + result.stderr
    assert result.returncode == 1, result
    assert b"invalid command-line option" in out, out
    assert b"RAN" not in out, out
    assert b"ready at" not in out, out
