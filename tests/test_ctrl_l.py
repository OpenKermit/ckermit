"""
Tests for Ctrl-L (formfeed) in the command parser, gtword() in ckucmd.c.

At the keyboard it clears the screen and redraws the partial command.  In
a command file or redirected input it clears the screen and ends the
command.
"""
import contextlib
import os
import pty
import re
import subprocess

import pytest

from conftest import PROMPT, PtyReader, _make_controlling_tty

CTRL_L = b"\x0c"
CTRL_P = b"\x10"
CTRL_R = b"\x12"

# The result differs from the typed text, so we can tell a command that
# ran from the echo of one that didn't.
COMMAND = rb"echo r\fupper(ab)"
RESULT = b"rAB"

# From terminfo, or the ANSI default in ck_cls().  NUL padding is
# removed before the comparison.
CLEAR = re.compile(rb"\x1b\[;?H\x1b\[2?J")


class Session:
    """An interactive wermit on a pty."""

    def __init__(self, master):
        self.master = master
        self.reader = PtyReader(master)

    def type(self, text, expect):
        """Type text and return the output through expect."""
        os.write(self.master, text)
        return self.reader.until(expect, 10)

    def clear(self, line, key=CTRL_L):
        """Type Ctrl-L and check that line is all that gets redrawn."""
        out = self.type(key, line).replace(b"\0", b"")
        cleared = CLEAR.search(out)
        assert cleared, out
        assert RESULT not in out
        # The default prompt starts with the directory.
        assert b"\n" not in out[cleared.end():], out


@contextlib.contextmanager
def _session(wermit_path, cwd):
    """Start wermit on a pty and yield a Session at its first prompt."""
    master, slave = pty.openpty()
    proc = subprocess.Popen([wermit_path, "-H", "-Y"], stdin=slave,
                            stdout=slave, stderr=slave, cwd=cwd,
                            env=dict(os.environ, TERM="vt100"),
                            preexec_fn=_make_controlling_tty)
    os.close(slave)
    try:
        session = Session(master)
        session.reader.until(PROMPT, 10)
        yield session
    finally:
        # Close the master before the wait.  See test_completion.py.
        proc.kill()
        os.close(master)
        proc.wait()


@pytest.mark.parametrize("before, after", [
    (b"", COMMAND),
    (b"ec", COMMAND[2:]),
    (b"echo", COMMAND[4:]),
    (b"echo ", COMMAND[5:]),
    (b"  echo ", COMMAND[5:]),
    (COMMAND[:-3], COMMAND[-3:]),
    (COMMAND, b""),
    (COMMAND + b" ", b""),
    (b"echo {" + COMMAND[5:], b"}"),
    (COMMAND + b" ; no", b"te"),
], ids=["empty", "mid-keyword", "keyword", "space", "leading-space",
        "mid-field", "complete", "trailing-space", "brace", "comment"])
@pytest.mark.parametrize("presses", [1, 2])
def test_partial_command_kept(wermit_path, tmp_path, before, after, presses):
    """Verify Ctrl-L keeps the partial command, which then runs once."""
    with _session(wermit_path, tmp_path) as session:
        if before:
            session.type(before, before)
        for _ in range(presses):
            session.clear(PROMPT + before)
        out = session.type(after + b"\r", PROMPT)
        assert out.count(RESULT) == 1, out
        assert b"?" not in out, out


def test_recalled_command(wermit_path, tmp_path):
    """Verify Ctrl-L keeps a command fetched with Ctrl-P."""
    with _session(wermit_path, tmp_path) as session:
        session.type(COMMAND + b"\r", PROMPT)
        session.type(CTRL_P, PROMPT + COMMAND)
        session.clear(PROMPT + COMMAND)
        out = session.type(b"\r", PROMPT)
        assert out.count(RESULT) == 1, out


def test_editing_after_clear(wermit_path, tmp_path):
    """Verify Backspace and Ctrl-U still work on the redrawn line."""
    with _session(wermit_path, tmp_path) as session:
        session.type(COMMAND + b"x", COMMAND + b"x")
        session.clear(PROMPT + COMMAND + b"x")
        out = session.type(b"\x08\r", PROMPT)
        assert re.search(rb"rAB\r", out), out
        session.type(b"nonsense", b"nonsense")
        session.clear(PROMPT + b"nonsense")
        out = session.type(b"\x15" + COMMAND + b"\r", PROMPT)
        assert out.count(RESULT) == 1, out
        assert b"?" not in out, out


def test_block(wermit_path, tmp_path):
    """Verify Ctrl-L inside a { } block does not end the line."""
    with _session(wermit_path, tmp_path) as session:
        session.type(b"if true {\r", b"{\r\n")
        session.type(COMMAND[:-3], COMMAND[:-3])
        session.clear(b"{ " + COMMAND[:-3])
        session.type(COMMAND[-3:] + b"\r", b"\n")
        out = session.type(b"}\r", PROMPT)
        assert out.count(RESULT) == 1, out


def test_quoted(wermit_path, tmp_path):
    """Verify a backslash still puts a Ctrl-L in the command."""
    with _session(wermit_path, tmp_path) as session:
        out = session.type(b"echo x\\" + CTRL_L + b"y\r", PROMPT)
        assert b"x\x0cy" in out, out
        assert not CLEAR.search(out), out


def test_redisplay_does_not_clear(wermit_path, tmp_path):
    """Verify Ctrl-R redraws on a new line without clearing."""
    with _session(wermit_path, tmp_path) as session:
        session.type(COMMAND, COMMAND)
        out = session.type(CTRL_R, PROMPT + COMMAND)
        assert b"\n" in out, out
        assert b"\x1b" not in out, out


@pytest.mark.parametrize("from_file", [False, True],
                         ids=["prompt", "take"])
@pytest.mark.parametrize("command, shown", [
    (rb"ask \%a Q:", b"abc"),
    (rb"askq /echo:* \%a Q:", b"***"),
    (rb"askq \%a Q:", b""),
], ids=["ask", "askq-stars", "askq"])
def test_ask(wermit_path, tmp_path, command, shown, from_file):
    """Verify Ctrl-L keeps an ASK answer and shows no more than before."""
    with _session(wermit_path, tmp_path) as session:
        if from_file:
            (tmp_path / "ask.ksc").write_bytes(command + b"\n")
            command = b"take ask.ksc"
        session.type(command + b"\r", b"\n")
        session.reader.until(b"Q:", 10)
        session.type(b"abc", shown)
        session.clear(b"Q:" + shown)
        out = session.type(b"d\r", PROMPT)
        if shown != b"abc":
            assert b"abc" not in session.reader.out
            assert b"d" not in out.split(b"\n")[0], out
        # IF prompts again before its command runs, so wait for the result.
        session.type(rb'if equal "\%a" "abcd" ' + COMMAND + b"\r", RESULT)


@pytest.mark.parametrize("from_file", [False, True],
                         ids=["stdin", "take"])
def test_not_typed(wermit_path, tmp_path, from_file):
    """Verify a formfeed that wasn't typed still ends the command.

    It has to be in mid-line because TAKE strips it from the end.  What
    follows it on the line doesn't matter here.
    """
    commands = COMMAND + b"\x0c; rest\necho two\nquit\n"
    args = [wermit_path, "-H", "-Y", "-Q"]
    if from_file:
        (tmp_path / "ff.ksc").write_bytes(commands)
        args += ["-C", "take ff.ksc"]
        commands = b""
    proc = subprocess.run(args, input=commands, capture_output=True,
                          cwd=tmp_path, timeout=60,
                          env=dict(os.environ, TERM="vt100"))
    out = proc.stdout.replace(b"\0", b"")
    cleared = CLEAR.search(out)
    assert cleared, out
    assert out[cleared.end():].split() == [RESULT, b"two"], out
