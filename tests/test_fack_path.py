"""Tests for SET F-ACK-PATH and SET F-ACK-BUG.

The receiver of a file acknowledges the file-header (F) packet.  The
acknowledgment holds the name of the output file.  SET F-ACK-PATH
selects how much of the output pathname the acknowledgment includes.
SET F-ACK-BUG ON sends an empty acknowledgment.

Each test reads the acknowledgment from the client packet log.  The
client is in local mode.  The far end of wermit_loopback is in remote
mode.  Both ends use a 1-byte block check and disable repeat counts.
Each data field decodes with control prefixes only.
"""
import pytest

from conftest import assert_ok, make_loopback_dirs

# Limit packet encoding to a 1-byte block check and control prefixes.
PACKET_SETUP = "set block-check 1, set repeat counts off"


def _decode(data):
    """Return the packet data field with control prefixes decoded.

    The control prefix is '#'.  A prefixed '#', '&', or '~' stands for
    itself.  A prefixed character of any other value is a control
    character.  The caller turns off repeat counts.
    """
    out = []
    i = 0
    while i < len(data):
        c = data[i]
        if c == "#" and i + 1 < len(data):
            i += 1
            c = data[i]
            if c not in "#&~":
                c = chr(ord(c) ^ 64)
        out.append(c)
        i += 1
    return "".join(out)


def _fields(line):
    """Return (type, data) for one packet log entry.

    An entry looks like "s-00-00-^A" followed by LEN, SEQ, TYPE, the
    data field, and a 1-byte block check.  A LEN of ' ' marks an
    extended packet.  LX1, LX2, and a header check then follow TYPE.
    """
    pkt = line[10:]
    if pkt[0] == " ":
        total = (ord(pkt[3]) - 32) * 95 + (ord(pkt[4]) - 32)
        return pkt[2], pkt[6:6 + total - 1]
    total = ord(pkt[0]) - 32
    return pkt[2], pkt[3:3 + total - 3]


def _f_ack(plog, receiver):
    """Return the decoded acknowledgment to the first F packet.

    receiver is "s" when the client receives the file and "r" when the
    far end receives the file.
    """
    sender = "r" if receiver == "s" else "s"
    lines = plog.read_text(errors="replace").splitlines()
    for i, line in enumerate(lines):
        if not line.startswith(sender + "-") or len(line) < 13:
            continue
        if _fields(line)[0] != "F":
            continue
        for later in lines[i + 1:]:
            if later.startswith(receiver + "-") and len(later) >= 13:
                ptype, data = _fields(later)
                assert ptype == "Y", lines
                return _decode(data)
    raise AssertionError(f"no F packet acknowledged: {lines}")


def _local_get(tmp_path, wermit_loopback, settings, get="get f.txt"):
    """Run a GET from the far end.  Return (result, client_dir, ack)."""
    client_dir, server_dir = make_loopback_dirs(tmp_path)
    (server_dir / "f.txt").write_text("payload\n")
    plog = tmp_path / "p.log"
    prefix = f"{settings}, " if settings else ""
    result = wermit_loopback(
        server_dir, PACKET_SETUP,
        f"{PACKET_SETUP}, cd {client_dir}, {prefix}"
        f"log packets {plog}, {get}, close")
    assert_ok(result)
    return result, client_dir, _f_ack(plog, "s")


def _remote_receive(tmp_path, wermit_loopback, settings, as_dir=None):
    """Send f.txt to the far end.  Return the far end's acknowledgment.

    settings supplies commands that run on the far end.  as_dir, if
    given, is a directory that the client names in an absolute
    as-name.  The far end then stores the file in as_dir instead of
    the current directory.
    """
    client_dir, server_dir = make_loopback_dirs(tmp_path)
    (client_dir / "f.txt").write_text("payload\n")
    plog = tmp_path / "p.log"
    setup = PACKET_SETUP
    send = f"send {client_dir / 'f.txt'}"
    if as_dir is not None:
        as_dir.mkdir(parents=True, exist_ok=True)
        setup += ", set receive pathnames absolute"
        send = f"send /as-name:{as_dir / 'f.txt'} {client_dir / 'f.txt'}"
    if settings:
        setup += f", {settings}"
    result = wermit_loopback(
        server_dir, setup,
        f"{PACKET_SETUP}, log packets {plog}, {send}, close")
    assert_ok(result)
    if as_dir is not None:
        assert (as_dir / "f.txt").read_text() == "payload\n"
    return _f_ack(plog, "r")


@pytest.fixture
def home_dir(tmp_path, monkeypatch):
    """Set HOME to a new directory and return the directory.

    The far end of wermit_loopback inherits HOME from the client.
    """
    home = tmp_path / "home"
    home.mkdir()
    monkeypatch.setenv("HOME", str(home))
    return home


# Local mode: the client receives the file.

@pytest.mark.parametrize("settings", [
    "",
    "set f-ack-path automatic",
    "set f-ack-path auto",
    "set f-ack-path a",
    "set f-ack-path off",
], ids=["default", "automatic", "auto", "a", "off"])
def test_local_receiver_sends_filename(tmp_path, wermit_loopback,
                                       settings):
    """Verify a local receiver sends only the filename.

    AUTOMATIC is the default.  In local mode AUTOMATIC acts as OFF.
    """
    result, client_dir, ack = _local_get(tmp_path, wermit_loopback,
                                         settings)
    assert ack == "f.txt", ack
    assert (client_dir / "f.txt").read_text() == "payload\n"


@pytest.mark.parametrize("settings", [
    "set f-ack-path on",
    "set f-ack-path",
    "set f-ack-path off, set f-ack-path on",
], ids=["on", "bare", "off-then-on"])
def test_local_receiver_on_sends_full_path(tmp_path, wermit_loopback,
                                           settings):
    """Verify F-ACK-PATH ON sends the full path in local mode.

    A bare SET F-ACK-PATH selects ON.  The output file is in the
    current directory.  Local mode does not shorten the pathname.
    """
    result, client_dir, ack = _local_get(tmp_path, wermit_loopback,
                                         settings)
    assert ack == str(client_dir / "f.txt"), ack


def test_local_receiver_automatic_strips_as_name_directory(
        tmp_path, wermit_loopback):
    """Verify AUTOMATIC strips a directory given in the as-name."""
    sub = tmp_path / "client" / "sub"
    sub.mkdir(parents=True)
    result, client_dir, ack = _local_get(
        tmp_path, wermit_loopback, "",
        get=f"get f.txt {sub / 'g.txt'}")
    assert ack == "g.txt", ack
    assert (sub / "g.txt").read_text() == "payload\n"


def test_local_receiver_on_keeps_as_name_directory(tmp_path,
                                                   wermit_loopback):
    """Verify ON sends the full path of an as-name in another directory."""
    sub = tmp_path / "client" / "sub"
    sub.mkdir(parents=True)
    result, client_dir, ack = _local_get(
        tmp_path, wermit_loopback, "set f-ack-path on",
        get=f"get f.txt {sub / 'g.txt'}")
    assert ack == str(sub / "g.txt"), ack


@pytest.mark.parametrize("path_setting", ["automatic", "on", "off"])
def test_local_receiver_f_ack_bug_sends_empty(tmp_path, wermit_loopback,
                                              path_setting):
    """Verify F-ACK-BUG ON sends an empty acknowledgment.

    F-ACK-BUG ON overrides each F-ACK-PATH value.
    """
    result, client_dir, ack = _local_get(
        tmp_path, wermit_loopback,
        f"set f-ack-path {path_setting}, set f-ack-bug on")
    assert ack == "", ack
    assert (client_dir / "f.txt").read_text() == "payload\n"


def test_local_receiver_on_does_not_shorten_home(
        tmp_path, wermit_loopback, home_dir):
    """Verify ON sends the full path of a file under HOME in local mode.

    Only remote mode shortens a path under the home directory to "~/".
    """
    sub = home_dir / "sub"
    sub.mkdir()
    result, client_dir, ack = _local_get(
        tmp_path, wermit_loopback, "set f-ack-path on",
        get=f"get f.txt {sub / 'g.txt'}")
    assert ack == str(sub / "g.txt"), ack


# Remote mode: the far end receives the file.

@pytest.mark.parametrize("settings", [
    "", "set f-ack-path automatic", "set f-ack-path on",
], ids=["default", "automatic", "on"])
def test_remote_receiver_current_directory(tmp_path, wermit_loopback,
                                           settings):
    """Verify a remote receiver removes its current directory from the path.

    zgtdir() returns the current directory without a trailing slash.
    The acknowledged name keeps the leading slash.
    """
    ack = _remote_receive(tmp_path, wermit_loopback, settings)
    assert ack == "/f.txt", ack


@pytest.mark.parametrize("settings", [
    "", "set f-ack-path automatic", "set f-ack-path on",
], ids=["default", "automatic", "on"])
def test_remote_receiver_sends_full_path(tmp_path, wermit_loopback,
                                         home_dir, settings):
    """Verify a remote receiver sends the full path.

    AUTOMATIC acts as ON in remote mode.  The output directory is
    outside both the current directory and HOME.  The receiver sends
    the unshortened path.
    """
    as_dir = tmp_path / "other"
    ack = _remote_receive(tmp_path, wermit_loopback, settings,
                          as_dir=as_dir)
    assert ack == str(as_dir / "f.txt"), ack


@pytest.mark.parametrize("settings", [
    "", "set f-ack-path automatic", "set f-ack-path on",
], ids=["default", "automatic", "on"])
def test_remote_receiver_shortens_home(tmp_path, wermit_loopback,
                                       home_dir, settings):
    """Verify a remote receiver shortens a path under HOME to "~/"."""
    ack = _remote_receive(tmp_path, wermit_loopback, settings,
                          as_dir=home_dir / "sub")
    assert ack == "~/sub/f.txt", ack


@pytest.mark.parametrize("as_dir", [None, "other", "home"])
def test_remote_receiver_off_sends_filename(tmp_path, wermit_loopback,
                                            home_dir, as_dir):
    """Verify OFF sends only the filename in remote mode."""
    dirs = {None: None, "other": tmp_path / "other",
            "home": home_dir / "sub"}
    ack = _remote_receive(tmp_path, wermit_loopback, "set f-ack-path off",
                          as_dir=dirs[as_dir])
    assert ack == "f.txt", ack


@pytest.mark.parametrize("path_setting", ["automatic", "on", "off"])
def test_remote_server_cd_disabled_sends_filename(tmp_path,
                                                  wermit_loopback,
                                                  home_dir, path_setting):
    """Verify a server with CD disabled sends only the filename.

    DISABLE CD overrides each F-ACK-PATH value.  A server with CD
    disabled refuses an absolute as-name.  The file goes to the current
    directory.  In the current directory, AUTOMATIC and ON send
    "/f.txt" instead of "f.txt" when CD is enabled.
    """
    ack = _remote_receive(
        tmp_path, wermit_loopback,
        f"set f-ack-path {path_setting}, disable cd")
    assert ack == "f.txt", ack


@pytest.mark.parametrize("path_setting", ["automatic", "on", "off"])
def test_remote_receiver_f_ack_bug_sends_empty(tmp_path, wermit_loopback,
                                               home_dir, path_setting):
    """Verify F-ACK-BUG ON sends an empty acknowledgment in remote mode."""
    ack = _remote_receive(
        tmp_path, wermit_loopback,
        f"set f-ack-path {path_setting}, set f-ack-bug on",
        as_dir=tmp_path / "other")
    assert ack == "", ack


# Command parsing.

@pytest.mark.parametrize("keyword,message", [
    ("bogus", "?No keywords match"),
    ("o", "?Ambiguous"),
    ("2", "?No keywords match"),
], ids=["bogus", "ambiguous", "number"])
def test_set_f_ack_path_rejects_bad_keyword(run_wermit, keyword, message):
    """Verify SET F-ACK-PATH rejects an unknown or ambiguous keyword."""
    result = run_wermit(f"set f-ack-path {keyword}")
    output = result.stdout + result.stderr
    assert result.returncode != 0, output
    assert message in output, output


def test_help_set_f_ack_path_lists_automatic(run_wermit):
    """Verify HELP SET F-ACK-PATH documents all three values."""
    result = run_wermit("help set f-ack-path")
    assert "{ AUTOMATIC, ON, OFF }" in result.stdout, result.stdout
