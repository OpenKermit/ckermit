"""Tests for the IKSD greeting banner and server-mode options.

Covers ikslogin() in ckcmai.c, prescan() in ckuus4.c, and cmdlin() in
ckuusy.c.  ikslogin() prints the "Internet Kermit Service ready" banner
in IKSD mode.  wermit enters IKSD mode when passed -A or invoked as
"iksd".  wermit rejects -7 as an invalid option.
"""
import os
import re
import select
import socket
import subprocess
import time

import pytest

from conftest import kermit_wait, scaled
from test_iksd_login import (  # noqa: F401  (fakeshadow is a fixture)
    PASSWORD, _iksd_conf_path, _iksd_session, fakeshadow)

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


def _iksd_greeting(argv, tmp_path, env=None):
    """Start an IKSD with argv on a socket and return its initial output.

    Pass one end of a socket pair as stdin, stdout, and stderr to
    emulate inetd.  Kill the IKSD process after reading the Username:
    prompt or reaching the timeout.  When given, env adds extra
    environment variables.
    """
    ours, theirs = socket.socketpair()
    proc = subprocess.Popen(
        argv + ["--dbfile=" + str(tmp_path / "iksd.db")],
        stdin=theirs.fileno(), stdout=theirs.fileno(),
        stderr=theirs.fileno(), close_fds=True, cwd=tmp_path,
        env=dict(os.environ, HOME=str(tmp_path), **(env or {})))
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


SB, SE = 250, 240
PROMPT = b"Username:"
GREETBUFL = 1024                        # IKSGRBUFL in ckcdeb.h
# IKSGRDEF in ckcdeb.h: the greeting text used by default
DEFAULT_TEXT = ("\\13\\10Internet Kermit Service ready at \\fcvtdate(,4)"
                "\\13\\10\\v(herald)\\13\\10\\v(host)\\13\\10\\13\\10")


def _strip_telnet(data):
    """Return data without Telnet commands.

    Convert IAC IAC to a single 0xFF byte.  Remove option requests and
    subnegotiations.
    """
    out = bytearray()
    i = 0
    while i < len(data):
        if data[i] != IAC or i + 1 >= len(data):
            out.append(data[i])
            i += 1
        elif data[i + 1] == IAC:
            out.append(IAC)
            i += 2
        elif data[i + 1] in (DO, DONT, WILL, WONT):
            i += 3
        elif data[i + 1] == SB:
            end = data.find(bytes([IAC, SE]), i)
            i = len(data) if end < 0 else end + 2
        else:
            i += 2
    return bytes(out)


def _greeting_text(data):
    """Return the text that the IKSD sent before the Username: prompt.

    The login prompt starts with a carriage return.  Telnet NVT sends a
    NUL after that carriage return.  Neither byte is part of the
    greeting.
    """
    text = _strip_telnet(data)
    assert PROMPT in text, data
    text = text[:text.index(PROMPT)]
    assert text.endswith(b"\r\0"), data
    return text[:-2]


def _greet(wermit_path, tmp_path, args=(), conf=None, fakeshadow=None):
    """Start an IKSD with -A and args and return its greeting text.

    conf, when given, is the text of the IKSD configuration file.
    fakeshadow.so substitutes that file for the built-in path.
    """
    if not _has_iksd_option(wermit_path):
        pytest.skip("build has no IKSD support")
    env = None
    if conf is not None:
        initfile = tmp_path / "iksd.conf"
        initfile.write_text(conf)
        env = {"LD_PRELOAD": fakeshadow,
               "FAKESHADOW_IKSDCONF": str(initfile),
               "FAKESHADOW_IKSDPATH": _iksd_conf_path(wermit_path)}
    data = _iksd_greeting([wermit_path, "-A"] + list(args), tmp_path, env)
    return _greeting_text(data)


def _host(wermit_path):
    """Return \\v(host) of this machine as bytes."""
    out = subprocess.run(
        [wermit_path, "-H", "-Y", "-C", "echo [\\v(host)], exit"],
        capture_output=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10)).stdout.strip()
    return out[1:-1]


def _assert_default_greeting(wermit_path, text):
    """Verify text matches DEFAULT_TEXT after expansion.

    The expanded greeting holds the banner line with a timestamp,
    \\v(herald), \\v(host), and a blank line.
    """
    herald = subprocess.run(
        [wermit_path, "-H", "-Y", "-C", "echo [\\v(herald)], exit"],
        capture_output=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10)).stdout.strip()[1:-1]
    lines = text.split(b"\r\n")
    assert lines[0] == b"", text
    assert re.fullmatch(
        rb"Internet Kermit Service ready at "
        rb"\w{3} \w{3} [ \d]\d \d\d:\d\d:\d\d \d{4}", lines[1]), text
    assert lines[2:] == [herald, _host(wermit_path), b"", b""], text


def test_greeting_default(wermit_path, tmp_path):
    """Verify the IKSD sends expanded DEFAULT_TEXT by default."""
    _assert_default_greeting(wermit_path, _greet(wermit_path, tmp_path))


def test_greeting_option_default_text(wermit_path, tmp_path):
    """Verify --greeting with DEFAULT_TEXT matches the default greeting."""
    _assert_default_greeting(
        wermit_path,
        _greet(wermit_path, tmp_path, ["--greeting:" + DEFAULT_TEXT]))


@pytest.mark.parametrize("conf", [
    "set iks greeting default\n",
    "set iks greeting none\nset iks greeting default\n",
    "set iks greeting text {X}\nset iks greeting default\n",
], ids=["default", "after-none", "after-text"])
def test_greeting_conf_default(wermit_path, fakeshadow, tmp_path, conf):
    """Verify SET IKS GREETING DEFAULT restores DEFAULT_TEXT."""
    _assert_default_greeting(
        wermit_path,
        _greet(wermit_path, tmp_path, conf=conf, fakeshadow=fakeshadow))


def test_greeting_conf_default_after_option(wermit_path, fakeshadow,
                                            tmp_path):
    """Verify SET IKS GREETING DEFAULT replaces --greeting text."""
    _assert_default_greeting(
        wermit_path,
        _greet(wermit_path, tmp_path, ["--greeting:OPTION"],
               conf="set iks greeting default\n", fakeshadow=fakeshadow))


@pytest.mark.parametrize("arg,expect", [
    ("HELLO\\13\\10", b"HELLO\r\n"),
    ("HELLO", b"HELLO"),
    ("", b""),
    ("none", b"none"),
    ("default", b"default"),
    ("A\\10B", b"A\r\nB"),
    ("  spaced  ", b"  spaced  "),
    ("\\\\v(host)", b"\\v(host)"),
    ("caf\\233", b"caf\xe9"),
    ("ff\\255ff", b"ff\xffff"),
], ids=["crlf", "no-newline", "empty", "word-none", "word-default", "lf",
        "spaces", "escaped-backslash", "8bit", "iac"])
def test_greeting_option(wermit_path, tmp_path, arg, expect):
    """Verify --greeting:<text> replaces the banner with <text>.

    The IKSD expands backslash escapes once.  An empty <text> sends no
    greeting.  NONE and DEFAULT are literal text on the command line.
    The IKSD sends a bare LF as CR LF and doubles each IAC byte.
    """
    text = _greet(wermit_path, tmp_path, ["--greeting:" + arg])
    assert text == expect, text
    assert BANNER not in text


def test_greeting_option_equals_form(wermit_path, tmp_path):
    """Verify --greeting=<text> works like --greeting:<text>."""
    text = _greet(wermit_path, tmp_path, ["--greeting=EQ"])
    assert text == b"EQ", text


def test_greeting_option_variable(wermit_path, tmp_path):
    """Verify the IKSD expands \\v(host) in --greeting text."""
    text = _greet(wermit_path, tmp_path,
                  ["--greeting:[\\v(host)]\\13\\10"])
    assert text == b"[" + _host(wermit_path) + b"]\r\n", text


def test_greeting_option_nul(wermit_path, tmp_path):
    """Verify a NUL in the expanded greeting ends the greeting."""
    text = _greet(wermit_path, tmp_path, ["--greeting:AB\\0CD"])
    assert text == b"AB", text


@pytest.mark.parametrize("count,sent", [
    (GREETBUFL - 1, GREETBUFL - 1),
    (GREETBUFL, GREETBUFL),
    (GREETBUFL + 1, GREETBUFL),
    (4 * GREETBUFL, GREETBUFL),
], ids=["under", "at", "over", "far-over"])
def test_greeting_length_limit(wermit_path, tmp_path, count, sent):
    """Verify the IKSD sends at most GREETBUFL bytes of greeting.

    The IKSD discards the expanded text past the limit and then sends
    the login prompt.
    """
    text = _greet(wermit_path, tmp_path, ["--greeting:" + "x" * count])
    assert text == b"x" * sent, len(text)


def test_greeting_length_limit_after_expansion(wermit_path, tmp_path):
    """Verify the limit applies to the expanded text, not the raw text.

    A short \\frepeat() call expands past the limit.
    """
    text = _greet(wermit_path, tmp_path,
                  ["--greeting:\\frepeat(y,%d)" % (3 * GREETBUFL)])
    assert text == b"y" * GREETBUFL, len(text)


def test_greeting_limit_with_line_feeds(wermit_path, tmp_path):
    """Verify a greeting of GREETBUFL line feeds reaches the client.

    The IKSD sends each LF as CR LF.  The client receives twice
    GREETBUFL bytes.
    """
    text = _greet(wermit_path, tmp_path,
                  ["--greeting:" + "\\10" * GREETBUFL])
    assert text == b"\r\n" * GREETBUFL, len(text)


def test_greeting_option_outside_iksd(wermit_path, tmp_path):
    """Verify --greeting prints nothing when wermit is not an IKSD."""
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "--greeting:GREETME", "-C",
         "echo RAN, exit"],
        capture_output=True, stdin=subprocess.DEVNULL, cwd=tmp_path,
        timeout=scaled(10))
    assert result.returncode == 0, result
    assert b"RAN" in result.stdout, result
    assert b"GREETME" not in result.stdout + result.stderr, result


@pytest.mark.parametrize("conf,expect", [
    ("set iks greeting none\n", b""),
    ("set iks greeting text {HELLO\\13\\10}\n", b"HELLO\r\n"),
    ("set iks greeting text HELLO\n", b"HELLO"),
    ("set iks greeting text {  spaced  }\n", b"  spaced  "),
    ("set iks greeting text\n", b""),
    ("set iks greeting text {}\n", b""),
    ("set iks greeting text {\\\\v(host)}\n", b"\\v(host)"),
    ("set iks greeting text {none}\n", b"none"),
    ("set iks g t {ABBR}\n", b"ABBR"),
    ("set iks greeting none\nset iks greeting text {LAST}\n", b"LAST"),
], ids=["none", "crlf", "bare", "braces-keep-spaces", "empty",
        "empty-braces", "escaped-backslash", "word-none", "abbreviated",
        "last-wins"])
def test_greeting_conf(wermit_path, fakeshadow, tmp_path, conf, expect):
    """Verify SET IKS GREETING in iksd.conf sets the greeting.

    TEXT stores the text without expansion and strips outer braces.
    The IKSD expands the text once when the client connects.
    """
    text = _greet(wermit_path, tmp_path, conf=conf, fakeshadow=fakeshadow)
    assert text == expect, text


def test_greeting_conf_variable(wermit_path, fakeshadow, tmp_path):
    """Verify the IKSD expands \\v(host) in SET IKS GREETING TEXT."""
    text = _greet(wermit_path, tmp_path,
                  conf="set iks greeting text {<\\v(host)>}\n",
                  fakeshadow=fakeshadow)
    assert text == b"<" + _host(wermit_path) + b">", text


@pytest.mark.parametrize("conf", [
    "set iks greeting text {X}\nset iks greeting default\n",
    "set iks greeting bogus\n",
    "set iks greeting\n",
], ids=["reset", "bad-keyword", "no-keyword"])
def test_greeting_conf_default_banner(wermit_path, fakeshadow, tmp_path,
                                      conf):
    """Verify DEFAULT or an invalid command keeps the default greeting.

    The IKSD sends no error message for an invalid iksd.conf command.
    """
    _assert_default_greeting(
        wermit_path,
        _greet(wermit_path, tmp_path, conf=conf, fakeshadow=fakeshadow))


def _conf_env(wermit_path, fakeshadow, tmp_path, conf):
    """Write conf to iksd.conf and return the environment for the IKSD."""
    if not _has_iksd_option(wermit_path):
        pytest.skip("build has no IKSD support")
    initfile = tmp_path / "iksd.conf"
    initfile.write_text(conf)
    return {"LD_PRELOAD": fakeshadow,
            "FAKESHADOW_IKSDCONF": str(initfile),
            "FAKESHADOW_IKSDPATH": _iksd_conf_path(wermit_path)}


def test_greeting_conf_overrides_option(wermit_path, fakeshadow, tmp_path):
    """Verify iksd.conf overrides --greeting.

    The IKSD reads iksd.conf after parsing the command line.
    """
    text = _greet(wermit_path, tmp_path, ["--greeting:OPTION"],
                  conf="set iks greeting text {CONF}\n",
                  fakeshadow=fakeshadow)
    assert text == b"CONF", text


def test_greeting_option_none_in_conf_keeps_option(wermit_path, fakeshadow,
                                                   tmp_path):
    """Verify an iksd.conf without SET IKS GREETING keeps --greeting."""
    text = _greet(wermit_path, tmp_path, ["--greeting:OPTION"],
                  conf="set iks cdmessage off\n", fakeshadow=fakeshadow)
    assert text == b"OPTION", text


def _run_take(wermit_path, tmp_path, cmds):
    """Run cmds from a command file in wermit and return stdout."""
    script = tmp_path / "cmds.ksc"
    script.write_text("set command more-prompting off\n" + cmds + "exit\n")
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-C", "take " + str(script)],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        cwd=tmp_path, timeout=scaled(10))
    assert result.returncode == 0, result
    return result.stdout


@pytest.mark.parametrize("cmds,expect", [
    ("", "{" + DEFAULT_TEXT + "}"),
    ("set iks greeting none\n", "none"),
    ("set iks greeting text {a \\v(host)}\n", "{a \\v(host)}"),
    ("set iks greeting text\n", "{}"),
    ("set iks greeting text {X}\nset iks greeting default\n",
     "{" + DEFAULT_TEXT + "}"),
], ids=["initial", "none", "text-raw", "text-empty", "reset"])
def test_greeting_show_iks(wermit_path, tmp_path, cmds, expect):
    """Verify SHOW IKS reports none or the unexpanded greeting text."""
    if not _has_iksd_option(wermit_path):
        pytest.skip("build has no IKSD support")
    out = _run_take(wermit_path, tmp_path, cmds + "show iks\n")
    assert "  Greeting:            " + expect + "\n" in out, out


@pytest.mark.parametrize("args,expect", [
    ([], " --greeting:" + DEFAULT_TEXT + "\n"),
    (["--greeting:"], " --greeting:\n"),
    (["--greeting:a\\v(host)"], " --greeting:a\\v(host)\n"),
], ids=["default", "empty", "text-raw"])
def test_greeting_show_extended_options(wermit_path, tmp_path, args,
                                        expect):
    """Verify SHOW EXTENDED-OPTIONS reports --greeting."""
    if not _has_iksd_option(wermit_path):
        pytest.skip("build has no IKSD support")
    result = subprocess.run(
        [wermit_path, "-H", "-Y"] + args +
        ["-C", "set command more-prompting off, "
         "show extended-options, exit"],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        cwd=tmp_path, timeout=scaled(10))
    assert expect in result.stdout, result.stdout


def test_bannerfile_abbreviation_unchanged(wermit_path, tmp_path):
    """Verify SET IKS BANNER still abbreviates SET IKS BANNERFILE."""
    if not _has_iksd_option(wermit_path):
        pytest.skip("build has no IKSD support")
    banner = tmp_path / "motd"
    banner.write_text("hello\n")
    out = _run_take(wermit_path, tmp_path,
                    "set iks banner " + str(banner) + "\n"
                    "show extended-options\n")
    assert " --bannerfile=" + str(banner) + "\n" in out, out


def test_bannerfile_option_abbreviation_unchanged(wermit_path, tmp_path):
    """Verify --banner still abbreviates --bannerfile."""
    banner = tmp_path / "motd"
    banner.write_text("hello\n")
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "--banner:" + str(banner), "-C",
         "set command more-prompting off, show extended-options, exit"],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        cwd=tmp_path, timeout=scaled(10))
    assert " --bannerfile=" + str(banner) + "\n" in result.stdout, result


def test_greeting_locked_after_conf(wermit_path, fakeshadow, tmp_path):
    """Verify a logged-in user cannot change SET IKS GREETING.

    The IKSD refuses SET IKS commands after reading iksd.conf.  SHOW
    IKS still reports the greeting from iksd.conf.  The IKSD builds
    REFUSED with \\fupper() so the echoed command line does not match.
    """
    conf = tmp_path / "iksd.conf"
    conf.write_text("set iks greeting text {CONFTEXT}\n")
    wait = kermit_wait()
    login = (f"input {wait} Password:, output {PASSWORD}\\13, "
             f"input {wait} IKSD>, "
             "output set iks greeting none\\13, input {w} IKSD>, "
             "output if fail echo REF\\\\fupper(used)\\13, "
             "input {w} REFUSED, "
             "if success echo GOTREFUSED, input {w} IKSD>, "
             "output show iks\\13, input {w} IKSD>").replace(
                 "{w}", str(wait))
    result = _iksd_session(wermit_path, fakeshadow, tmp_path, "echo DONE",
                           initfile=conf, login=login)
    assert "GOTREFUSED" in result.stdout, result.stdout
    assert "Greeting:            {CONFTEXT}" in result.stdout, (
        result.stdout)


HELP_TEMPLATE = (
    "set iks greeting text {\\13\\10Internet Kermit Service ready at "
    "\\fcvtdate(,4)-\n"
    "\\13\\10\\v(herald)\\13\\10\\v(host)\\13\\10\\13\\10}\n")


def test_greeting_help_template(wermit_path, fakeshadow, tmp_path):
    """Verify the command in HELP SET IKS sets DEFAULT_TEXT.

    The command continues onto a second line with a trailing hyphen.
    """
    out = _run_take(wermit_path, tmp_path, HELP_TEMPLATE + "show iks\n")
    assert "  Greeting:            {" + DEFAULT_TEXT + "}\n" in out, out
    _assert_default_greeting(
        wermit_path,
        _greet(wermit_path, tmp_path, conf=HELP_TEMPLATE,
               fakeshadow=fakeshadow))


SECRET = "s3cr3t-c0nf-w0rd"


def _conf_session(wermit_path, fakeshadow, tmp_path, conf, syslog=None):
    """Run an IKSD with -d and conf as iksd.conf.

    Return the bytes received up to the Username: prompt and the text of
    debug.log.  When given, syslog is a file path that receives syslog
    records.
    """
    env = _conf_env(wermit_path, fakeshadow, tmp_path, conf)
    if syslog is not None:
        env["FAKESHADOW_SYSLOG"] = str(syslog)
    data = _iksd_greeting([wermit_path, "-A", "-d"], tmp_path, env)
    log = tmp_path / "debug.log"
    return data, (log.read_text(errors="replace") if log.exists() else "")


@pytest.mark.parametrize("conf", [
    "set iks greeting bogus %s\n" % SECRET,
    "set iks %s on\n" % SECRET,
    "%s\n" % SECRET,
    "echo %s\n" % SECRET,
    "set iks cdfile\nfoo %s\n" % SECRET,
], ids=["bad-value", "bad-keyword", "bad-command", "echo", "two-lines"])
def test_conf_output_not_sent(wermit_path, fakeshadow, tmp_path, conf):
    """Verify the IKSD sends no iksd.conf output to the client.

    An error message quotes the failing iksd.conf line.  The client
    receives neither error messages nor ECHO output.  The client still
    receives the default greeting and the login prompt.
    """
    data, _ = _conf_session(wermit_path, fakeshadow, tmp_path, conf)
    assert SECRET.encode() not in data, data
    _assert_default_greeting(wermit_path, _greeting_text(data))


@pytest.mark.parametrize("conf,expect", [
    ("bogus-command\nset iks greeting text {AFTER}\n", b"AFTER"),
    ("set iks greeting text {BEFORE}\nbogus-command\n", b"BEFORE"),
], ids=["error-first", "error-last"])
def test_conf_continues_after_error(wermit_path, fakeshadow, tmp_path, conf,
                                    expect):
    """Verify the IKSD applies the valid iksd.conf lines around an error."""
    data, _ = _conf_session(wermit_path, fakeshadow, tmp_path, conf)
    assert _greeting_text(data) == expect, data


def test_conf_output_in_debug_log(wermit_path, fakeshadow, tmp_path):
    """Verify the IKSD writes iksd.conf output to the debug log."""
    _, log = _conf_session(wermit_path, fakeshadow, tmp_path,
                           "%s\necho ECHO-%s\n" % (SECRET, SECRET))
    lines = [ln for ln in log.splitlines() if "iksd.conf output" in ln]
    assert any(SECRET in ln and "ECHO-" not in ln for ln in lines), log
    assert any("ECHO-" + SECRET in ln for ln in lines), log


def test_conf_output_in_syslog(wermit_path, fakeshadow, tmp_path):
    """Verify the IKSD writes each iksd.conf output line to syslog."""
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-C",
         "set command more-prompting off, show features, exit"],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10))
    if re.search(r"\bNOSYSLOG\b", result.stdout):
        pytest.skip("build has no syslog support")
    syslog = tmp_path / "syslog"
    _conf_session(wermit_path, fakeshadow, tmp_path,
                  "%s\necho ECHO-%s\n" % (SECRET, SECRET), syslog=syslog)
    lines = [ln for ln in syslog.read_text().splitlines()
             if "iksd.conf: " in ln]
    assert any(SECRET in ln and "ECHO-" not in ln for ln in lines), lines
    assert any("iksd.conf: ECHO-" + SECRET in ln for ln in lines), lines


def test_conf_large_output(wermit_path, fakeshadow, tmp_path):
    """Verify large iksd.conf output does not block the IKSD.

    The output exceeds a pipe buffer.  The client still receives the
    default greeting and no iksd.conf output.
    """
    conf = ("for \\%%i 1 4000 1 { echo %s-\\%%i-%s }\n"
            % (SECRET, "x" * 40))
    data, _ = _conf_session(wermit_path, fakeshadow, tmp_path, conf)
    assert SECRET.encode() not in data, data
    _assert_default_greeting(wermit_path, _greeting_text(data))


def test_conf_output_tmpfile_fails(wermit_path, fakeshadow, tmp_path):
    """Verify iksd.conf output goes to /dev/null if tmpfile() fails.

    The client receives no iksd.conf output.  The debug log records the
    tmpfile() failure and no iksd.conf output.
    """
    env = _conf_env(wermit_path, fakeshadow, tmp_path,
                    "%s\necho %s\nset iks greeting text {OK}\n"
                    % (SECRET, SECRET))
    env["FAKESHADOW_TMPFILE_FAIL"] = "1"
    data = _iksd_greeting([wermit_path, "-A", "-d"], tmp_path, env)
    log = (tmp_path / "debug.log").read_text(errors="replace")
    assert SECRET.encode() not in data, data
    assert _greeting_text(data) == b"OK", data
    assert "ikscfout tmpfile failed" in log, log
    assert "iksd.conf output" not in log, log
