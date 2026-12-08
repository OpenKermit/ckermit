"""Tests for syslog support: levels and IKSD records.

wermit opens syslog only as an IKSD or in a build with -DSYSLOGLEVEL.
fakeshadow.so captures the records in a file through FAKESHADOW_SYSLOG.
"""
import os
import re
import select
import socket
import subprocess
import time

import pytest

from conftest import scaled
from test_iksd_banner import _conf_env, _read_banner, _refuse_options
from test_iksd_login import fakeshadow  # noqa: F401  (fixture)

# Syslog levels from ckcdeb.h.
SYSLG_FA = 6
SYSLGMAX = 9

USER = "syslog-level-user"


def _features(wermit_path):
    """Return the SHOW FEATURES output of wermit_path."""
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-Q", "-C",
         "set command more-prompting off, show features, exit"],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10))
    assert result.returncode == 0, result
    return result.stdout


def _has_syslog(wermit_path):
    """Return True if wermit_path has syslog support."""
    return re.search(r"\bCKSYSLOG\b", _features(wermit_path)) is not None


def _require_syslog(wermit_path):
    """Skip unless wermit_path has syslog support."""
    if not _has_syslog(wermit_path):
        pytest.skip("build has no syslog support")


def _forced_level(wermit_path):
    """Return the level of a -DSYSLOGLEVEL build, or None.

    A -DSYSLOGLEVEL build ignores --syslog and SET IKS SYSLOG.
    """
    m = re.search(r"\bSYSLOGLEVEL=(\d+)", _features(wermit_path))
    return int(m.group(1)) if m else None


def _show_level(wermit_path, arg):
    """Run wermit with --syslog:arg and return (returncode, level)."""
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-Q", "--syslog:" + arg, "-C",
         "set command more-prompting off, show iks, exit"],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10))
    m = re.search(r"Syslog:\s+(\d+)", result.stdout)
    return result.returncode, (int(m.group(1)) if m else None)


@pytest.mark.parametrize("arg,level", [
    ("0", 0),
    ("1", 1),
    ("5", 5),
    ("6", SYSLG_FA),
    ("000006", SYSLG_FA),
    ("7", SYSLG_FA),
    ("9", SYSLG_FA),
    ("10", SYSLG_FA),
    ("2147483647", SYSLG_FA),
    ("2147483648", SYSLG_FA),
    ("99999999999999999999", SYSLG_FA),
    ("yes", SYSLG_FA),
    ("on", SYSLG_FA),
    ("true", SYSLG_FA),
    ("no", 0),
    ("off", 0),
])
def test_syslog_option_level(wermit_path, arg, level):
    """Verify --syslog sets the level and caps it for ordinary users.

    A user that is not an IKSD gets at most the file-access level.  A
    yes keyword selects the default level (file-access).  A
    -DSYSLOGLEVEL build keeps the forced level.
    """
    _require_syslog(wermit_path)
    forced = _forced_level(wermit_path)
    if forced is not None:
        level = forced
    rc, got = _show_level(wermit_path, arg)
    assert rc == 0
    assert got == level


@pytest.mark.parametrize("arg", ["", "abc", "5x", "-1", "1 2"])
def test_syslog_option_invalid(wermit_path, arg):
    """Verify --syslog rejects a value that is not a number or keyword."""
    _require_syslog(wermit_path)
    rc, got = _show_level(wermit_path, arg)
    assert rc != 0
    assert got is None


def test_syslog_not_opened_outside_iksd(wermit_path, fakeshadow, tmp_path):
    """Verify an ordinary user writes no syslog records.

    The user asks for the highest level and reads and writes files.
    """
    _require_syslog(wermit_path)
    if _forced_level(wermit_path) is not None:
        pytest.skip("build forces the syslog level")
    log = tmp_path / "syslog"
    src = tmp_path / "src.txt"
    src.write_text("hello\n")
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-Q", "--syslog:9", "-C",
         "set command more-prompting off, set syslog all, "
         "type src.txt, copy src.txt dst.txt, delete dst.txt, exit"],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        cwd=tmp_path, timeout=scaled(10),
        env=dict(os.environ, LD_PRELOAD=fakeshadow,
                 FAKESHADOW_SYSLOG=str(log)))
    assert result.returncode == 0, result
    assert "hello" in result.stdout, result.stdout
    assert not log.exists(), log.read_text()


def _read_until(sock, marks, deadline):
    """Read from sock until data holds one of marks, EOF, or deadline.

    Refuse each Telnet option request.  Return the bytes read.
    """
    data = b""
    while not any(m in data for m in marks):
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


def _iksd_syslog(wermit_path, fakeshadow, tmp_path, args, conf):
    """Run an IKSD with args and iksd.conf conf through a login name.

    The client sends USER at the Username: prompt.  zvuser() writes a
    "login: user" record to syslog at any nonzero level.  Return the
    login records from syslog, and True if the IKSD created debug.log.
    """
    _require_syslog(wermit_path)
    env = _conf_env(wermit_path, fakeshadow, tmp_path, conf)
    log = tmp_path / "syslog"
    env["FAKESHADOW_SYSLOG"] = str(log)
    ours, theirs = socket.socketpair()
    proc = subprocess.Popen(
        [wermit_path, "-A"] + args
        + ["--dbfile=" + str(tmp_path / "iksd.db")],
        stdin=theirs.fileno(), stdout=theirs.fileno(),
        stderr=subprocess.DEVNULL, close_fds=True, cwd=tmp_path,
        env=dict(os.environ, HOME=str(tmp_path), **env))
    theirs.close()
    try:
        deadline = time.monotonic() + scaled(20)
        data = _read_banner(ours, deadline)
        assert b"Username:" in data, data
        ours.sendall(USER.encode() + b"\r")
        data = _read_until(ours, [b"Password:"], deadline)
        assert b"Password:" in data, data
    finally:
        ours.close()
        if proc.poll() is None:
            proc.kill()
        proc.wait()
    text = log.read_text(errors="replace") if log.exists() else ""
    lines = [ln for ln in text.splitlines() if "login: user " in ln]
    return lines, (tmp_path / "debug.log").exists()


def _forced_expect(wermit_path, logged, debug):
    """Return (logged, debug) for an IKSD at the build's forced level.

    The requested level still decides whether the IKSD opens debug.log.
    Return logged and debug unchanged if the build forces no level.
    """
    forced = _forced_level(wermit_path)
    if forced is None:
        return logged, debug
    return forced >= 1, debug


@pytest.mark.parametrize("args,logged,debug", [
    ([], True, False),
    (["--syslog:0"], False, False),
    (["--syslog:no"], False, False),
    (["--syslog:1"], True, False),
    (["--syslog:yes"], True, False),
    (["--syslog:8"], True, False),
    (["--syslog:9"], True, True),
    (["--syslog:10"], True, True),
    (["--syslog:2147483648"], True, True),
    (["--syslog:99999999999999999999"], True, True),
], ids=["default", "0", "no", "1", "yes", "8", "9", "10", "2^31",
        "20-digits"])
def test_iksd_syslog_option(wermit_path, fakeshadow, tmp_path, args, logged,
                            debug):
    """Verify an IKSD logs at the level that --syslog selects.

    The IKSD has no cap below the maximum.  A number above the maximum
    selects the maximum (debug).  The debug level opens debug.log.  A
    -DSYSLOGLEVEL build keeps the forced level.
    """
    logged, debug = _forced_expect(wermit_path, logged, debug)
    lines, has_debug = _iksd_syslog(wermit_path, fakeshadow, tmp_path,
                                    args, "")
    if logged:
        assert any(USER in ln for ln in lines), lines
    else:
        assert lines == []
    assert has_debug == debug


@pytest.mark.parametrize("conf,logged", [
    ("set iks syslog yes\n", True),
    ("set iks syslog on\n", True),
    ("set iks syslog no\n", False),
    ("set iks syslog off\n", False),
])
@pytest.mark.parametrize("args", [[], ["--syslog:1"]],
                         ids=["no-option", "option-1"])
def test_iksd_conf_set_iks_syslog(wermit_path, fakeshadow, tmp_path, conf,
                                  logged, args):
    """Verify SET IKS SYSLOG in iksd.conf turns IKSD syslog on or off.

    SET IKS SYSLOG ON selects the default level (file-access).  The
    default level does not open debug.log.  A -DSYSLOGLEVEL build keeps
    the forced level.
    """
    logged, debug = _forced_expect(wermit_path, logged, False)
    lines, has_debug = _iksd_syslog(wermit_path, fakeshadow, tmp_path,
                                    args, conf)
    if logged:
        assert any(USER in ln for ln in lines), lines
    else:
        assert lines == []
    assert has_debug == debug


def test_syslog_help_range(wermit_path):
    """Verify --help gives the IKSD range of --syslog levels."""
    _require_syslog(wermit_path)
    result = subprocess.run(
        [wermit_path, "--help"], capture_output=True, text=True,
        stdin=subprocess.DEVNULL, timeout=scaled(10))
    assert "Syslog recording level, 0-%d." % SYSLGMAX in result.stdout, (
        result.stdout)
