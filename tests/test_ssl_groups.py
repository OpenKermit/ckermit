"""Tests for SET AUTHENTICATION { SSL, TLS } GROUPS.

GROUPS sets the TLS key exchange groups that Kermit offers as a client
and accepts as a server.  With no GROUPS setting, the SSL library
default applies.  OpenSSL 3.5 and later prefer X25519MLKEM768 by
default.
"""

import getpass
import re
import shutil
import socket
import ssl
import subprocess
import threading

import pytest

from conftest import TELNET_REFUSE_KERMIT_CLAUSE, assert_ok, scaled
from test_ftp_tls import TlsFtpPeer, _session
from test_iksd_login import _iksd_session, fakeshadow  # noqa: F401
from test_ssl_cert_chain import _StartTlsProbe, _telnet_server

pytestmark = pytest.mark.skipif(
    shutil.which("openssl") is None,
    reason="openssl CLI not found on PATH"
)

HYBRID = "X25519MLKEM768"


@pytest.fixture(autouse=True)
def _require_ssl(wermit_ssl_available):
    """Skip each test when wermit has no SSL/TLS support."""
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")


def _library(wermit_path):
    """Return the SSL library name and (major, minor) that wermit uses."""
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-C",
         "set command more-prompting off, show authentication, exit"],
        capture_output=True, text=True, timeout=scaled(10),
        stdin=subprocess.DEVNULL)
    m = re.search(r"SSL/TLS \((\S+) (\d+)\.(\d+)", result.stdout)
    if not m:
        return None, (0, 0)
    return m.group(1), (int(m.group(2)), int(m.group(3)))


def _cli_is_libressl():
    """Return True when the openssl CLI comes from LibreSSL."""
    result = subprocess.run(["openssl", "version"], capture_output=True,
                            text=True, stdin=subprocess.DEVNULL,
                            timeout=scaled(10))
    return result.stdout.startswith("LibreSSL")


def _cli_groups(names):
    """Return the groups in names that the openssl CLI supports.

    LibreSSL and OpenSSL 3.0 lack "list -tls-groups".  With
    these CLIs, s_client validates each name with -groups before
    attempting a connection to a closed port.
    """
    result = subprocess.run(["openssl", "list", "-tls-groups"],
                            capture_output=True, text=True,
                            stdin=subprocess.DEVNULL, timeout=scaled(10))
    if result.returncode == 0:
        return set(names) & set(result.stdout.strip().split(":"))
    have = set()
    for name in names:
        probe = subprocess.run(
            ["openssl", "s_client", "-groups", name,
             "-connect", "127.0.0.1:1"],
            capture_output=True, text=True, stdin=subprocess.DEVNULL,
            timeout=scaled(10))
        out = probe.stdout + probe.stderr
        # LibreSSL prints the first message.  OpenSSL prints the second
        # message.  A CLI without -groups prints the third message.
        if not re.search(r"Failed to set groups|SSL_CONF_cmd|"
                         r"unknown option", out, re.I):
            have.add(name)
    return have


@pytest.fixture(scope="module")
def mlkem(wermit_path, wermit_ssl_available):
    """Return the ML-KEM groups that both wermit and the CLI support.

    OpenSSL 3.5 and later support X25519MLKEM768, SecP384r1MLKEM1024,
    and MLKEM1024.  LibreSSL 4.3 and later support X25519MLKEM768 only.
    """
    if not wermit_ssl_available:
        return set()
    name, version = _library(wermit_path)
    if name == "OpenSSL" and version >= (3, 5):
        have = {HYBRID, "SecP384r1MLKEM1024", "MLKEM1024"}
    elif name == "LibreSSL" and version >= (4, 3):
        have = {HYBRID}
    else:
        have = set()
    return _cli_groups(have)


def _need(mlkem, *groups):
    """Skip the test unless every group in groups is in mlkem."""
    missing = [g for g in groups if g not in mlkem]
    if missing:
        pytest.skip(f"wermit or the openssl CLI lacks {missing}")


def _groups_cmd(groups, family="tls"):
    """Return a SET AUTHENTICATION GROUPS command."""
    return f"set authentication {family} groups {groups}".rstrip()


def _take_file(d, lines):
    """Write lines to a TAKE file in d and return its path."""
    path = d / "cmds.ksc"
    path.write_text("\n".join(lines) + "\n")
    return path


def _show_groups(stdout):
    """Return the Groups line values from SHOW AUTHENTICATION output."""
    return re.findall(r"^ Groups: (.*)$", stdout, re.M)


class OpenSslServer:
    """An openssl s_server that accepts one TLS connection.

    Pass groups and extra to s_server.  output() returns the combined
    stdout and stderr.
    """

    def __init__(self, ssl_pki, groups=None, extra=()):
        # LibreSSL s_server accepts only a numeric port for -accept and
        # does not print the bound port.  Pick a free port explicitly.
        self.port = None
        accept = "127.0.0.1:0"
        if _cli_is_libressl():
            with socket.socket() as sock:
                sock.bind(("127.0.0.1", 0))
                self.port = sock.getsockname()[1]
            accept = str(self.port)
        args = ["openssl", "s_server", "-accept", accept,
                "-cert", str(ssl_pki["server_crt"]),
                "-key", str(ssl_pki["server_key"]), "-naccept", "1"]
        if groups:
            args += ["-groups", groups]
        args += list(extra)
        self.proc = subprocess.Popen(
            args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True)
        self.lines = []
        for line in self.proc.stdout:
            self.lines.append(line)
            m = re.match(r"ACCEPT(?: .*:(\d+))?$", line.strip())
            if m:
                if m.group(1):
                    self.port = int(m.group(1))
                break
        else:
            raise RuntimeError("".join(self.lines))
        if self.port is None:
            raise RuntimeError("".join(self.lines))

    def output(self):
        """Wait for the server to exit and return its output.

        s_server exits after its one connection.  Kill s_server if the
        process does not exit before the timeout.
        """
        try:
            self.proc.wait(timeout=scaled(5))
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        rest = self.proc.stdout.read()
        self.proc.stdout.close()
        self.proc.stdin.close()
        return "".join(self.lines) + rest

    def stop(self):
        """Kill s_server if the process is still running."""
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()


@pytest.fixture
def s_server(ssl_pki):
    """Return a factory for OpenSslServer and stop servers at teardown."""
    servers = []

    def _start(groups=None, extra=()):
        server = OpenSslServer(ssl_pki, groups, extra)
        servers.append(server)
        return server

    yield _start
    for server in servers:
        server.stop()


def _client_connects(run_wermit, ssl_pki, server, setup=()):
    """Connect wermit to server over /TLS and return the process result."""
    result = run_wermit(", ".join([
        "set command more-prompting off",
        f"set authentication tls verify-file {ssl_pki['ca_crt']}",
        *setup,
        f"set host localhost {server.port} /tls",
        "if success echo CONNECT-OK", "if fail echo CONNECT-FAIL",
        "close", "exit"]), timeout=30)
    return result


def _wermit_server(wermit_tcp_loopback, server_dir, ssl_pki, setup=(),
                   protocol="tls"):
    """Start a raw wermit /TLS server with setup commands."""
    return wermit_tcp_loopback(server_dir, protocol=protocol,
                               setup_cmds=", ".join([
                                   "set authentication tls rsa-cert-file "
                                   f"{ssl_pki['server_crt']}",
                                   "set authentication tls rsa-key-file "
                                   f"{ssl_pki['server_key']}", *setup]))


def _s_client(port, groups=None, extra=()):
    """Run openssl s_client against port and return its output."""
    args = ["openssl", "s_client", "-connect", f"127.0.0.1:{port}"]
    if groups:
        args += ["-groups", groups]
    args += list(extra)
    result = subprocess.run(args, input=b"", capture_output=True,
                            timeout=scaled(20))
    return (result.stdout + result.stderr).decode(errors="replace")


def _handshake_ok(out):
    """Return True when s_client output shows a completed handshake."""
    return re.search(r"Cipher is (?!\(NONE\))\S+", out) is not None


# Command parsing and SHOW AUTHENTICATION.

def test_show_default(run_wermit):
    """SHOW AUTHENTICATION reports the library default."""
    result = run_wermit("set command more-prompting off, "
                        "show authentication, exit")
    assert_ok(result)
    assert _show_groups(result.stdout) == ["(library default)"]


def _optional_names_ok(wermit_path):
    """Return True when the SSL library skips unknown "?" names.

    OpenSSL 3.3.0 and later support the "?" prefix.  LibreSSL rejects
    the prefix.
    """
    name, version = _library(wermit_path)
    return name == "OpenSSL" and version >= (3, 3)


@pytest.fixture
def need_tls13(run_wermit, tmp_path):
    """Skip unless wermit's SSL library supports TLS 1.3.

    MINIMUM-VERSION TLS1.3 exists only with TLS 1.3 support.  With TLS
    1.2 only, a server without a shared group picks a suite without
    ECDHE instead of failing the handshake.
    """
    d = tmp_path / "tls13probe"
    d.mkdir()
    path = _take_file(d, ["set authentication tls minimum-version tls1.3",
                          "if fail echo NO-TLS13"])
    result = run_wermit(f"set command more-prompting off, take {path}, "
                        "exit")
    if "NO-TLS13" in result.stdout:
        pytest.skip("the SSL library lacks TLS 1.3")


@pytest.mark.parametrize("family", ["ssl", "tls"])
@pytest.mark.parametrize("groups", ["P-521", "P-521:P-256:P-384",
                                    "?NoSuchGroup:P-521"])
def test_set_and_clear(run_wermit, wermit_path, tmp_path, family, groups):
    """Verify GROUPS stores a valid list and an empty GROUPS resets it.

    A name with a "?" prefix is optional where the library supports the
    prefix.  Libraries without "?" support reject the list.
    """
    lines = [_groups_cmd(groups, family), "if fail echo SET-FAILED",
             "show authentication", _groups_cmd("", family),
             "if fail echo CLEAR-FAILED", "show authentication"]
    result = run_wermit("set command more-prompting off, take "
                        f"{_take_file(tmp_path, lines)}, exit")
    if groups.startswith("?") and not _optional_names_ok(wermit_path):
        assert "SET-FAILED" in result.stdout, result.stdout
        assert "?Invalid group list" in result.stdout, result.stdout
        assert _show_groups(result.stdout) == ["(library default)"] * 2
        return
    assert "FAILED" not in result.stdout, result.stdout
    assert _show_groups(result.stdout) == [groups, "(library default)"]


@pytest.mark.parametrize("groups", [
    "NoSuchGroup", "P-521:NoSuchGroup", ":P-521", "P-521:",
    "P-521::P-256", ":", "?NoSuchGroup",
], ids=["unknown", "unknown-second", "leading-separator",
        "trailing-separator", "empty-element", "separator-only",
        "only-optional-unknown"])
def test_bad_list_rejected(run_wermit, tmp_path, groups):
    """Verify an invalid or unusable list fails without changing GROUPS."""
    lines = [_groups_cmd("P-521"), _groups_cmd(groups),
             "if fail echo REFUSED", "show authentication"]
    result = run_wermit("set command more-prompting off, take "
                        f"{_take_file(tmp_path, lines)}, exit")
    assert "REFUSED" in result.stdout, result.stdout
    assert "?" in result.stdout.split("REFUSED")[0], result.stdout
    assert _show_groups(result.stdout) == ["P-521"]


@pytest.mark.parametrize("reps,ok", [(4500, True), (6000, False)])
def test_long_list(run_wermit, tmp_path, reps, ok):
    """Verify a long group list is accepted and an oversized list fails.

    \\frepeat() builds the list because a TAKE file line cannot hold
    it.  4500 elements produce 27005 characters.  6000 elements exceed
    the function result buffer and pass an error string to GROUPS
    instead.  The list repeats P-521.  OpenSSL 3.0 rejects repeated
    groups.  Skip when a short repeated list fails.
    """
    probe_dir = tmp_path / "probe"
    probe_dir.mkdir()
    probe_file = _take_file(probe_dir, [_groups_cmd("P-521:P-521"),
                                        "if fail echo NO-REPEATS"])
    probe = run_wermit("set command more-prompting off, "
                       f"take {probe_file}, exit")
    if "NO-REPEATS" in probe.stdout:
        pytest.skip("the SSL library rejects a repeated group")
    lines = [_groups_cmd("P-256"),
             f".g := \\frepeat(P-521:,{reps})P-521",
             _groups_cmd("\\m(g)"), "echo S=\\v(status)",
             "show authentication"]
    result = run_wermit("set command more-prompting off, take "
                        f"{_take_file(tmp_path, lines)}, exit", timeout=30)
    want = ":".join(["P-521"] * (reps + 1)) if ok else "P-256"
    assert _show_groups(result.stdout) == [want], result.stdout[-500:]
    assert ("S=0" in result.stdout) is ok, result.stdout[-500:]


def test_mlkem_names_accepted(run_wermit, tmp_path, mlkem):
    """Each ML-KEM group that the library supports is accepted."""
    _need(mlkem, HYBRID)
    for groups in sorted(mlkem):
        lines = [_groups_cmd(groups), "if fail echo REFUSED",
                 "show authentication"]
        result = run_wermit("set command more-prompting off, take "
                            f"{_take_file(tmp_path, lines)}, exit")
        assert "REFUSED" not in result.stdout, result.stdout
        assert _show_groups(result.stdout) == [groups]


# wermit as a client against openssl s_server.

def test_client_default_negotiates_hybrid(run_wermit, wermit_path, ssl_pki,
                                          mlkem, s_server):
    """With no GROUPS setting, the client negotiates X25519MLKEM768.

    The server accepts only X25519MLKEM768.  With OpenSSL 3.0 and
    later, the TLS status line names the group.
    """
    _need(mlkem, HYBRID)
    server = s_server(groups=HYBRID)
    result = _client_connects(run_wermit, ssl_pki, server)
    server.output()
    assert "CONNECT-OK" in result.stdout, result.stdout
    name, version = _library(wermit_path)
    if name == "OpenSSL" and version >= (3, 0):
        assert f"Key exchange group: {HYBRID}" in result.stdout, \
            result.stdout


@pytest.mark.parametrize("group", ["SecP384r1MLKEM1024", "MLKEM1024"])
def test_client_groups_reach_mlkem1024_server(run_wermit, ssl_pki, mlkem,
                                              s_server, group):
    """A server that accepts only an ML-KEM-1024 group needs GROUPS.

    A classical-only GROUPS setting cannot reach the server; a GROUPS
    setting naming the server's group can.  The library's default
    list is not a reliable negative control: a system crypto policy
    may already include the group (Fedora's DEFAULT policy adds
    SecP384r1MLKEM1024 to the OpenSSL default groups).
    """
    _need(mlkem, group)
    server = s_server(groups=group)
    result = _client_connects(run_wermit, ssl_pki, server,
                              [_groups_cmd("X25519")])
    server.output()
    assert "CONNECT-FAIL" in result.stdout, result.stdout
    server = s_server(groups=group)
    result = _client_connects(run_wermit, ssl_pki, server,
                              [_groups_cmd(group)])
    server.output()
    assert "CONNECT-OK" in result.stdout, result.stdout
    assert f"Key exchange group: {group}" in result.stdout, result.stdout


def test_client_classical_only_refuses_hybrid_server(run_wermit, ssl_pki,
                                                     mlkem, s_server):
    """GROUPS X25519 does not connect to a hybrid-only server."""
    _need(mlkem, HYBRID)
    server = s_server(groups=HYBRID)
    result = _client_connects(run_wermit, ssl_pki, server,
                              [_groups_cmd("X25519")])
    server.output()
    assert "CONNECT-FAIL" in result.stdout, result.stdout


def test_client_classical_group_shown(run_wermit, wermit_path, ssl_pki,
                                      s_server):
    """A classical group appears in the status line on OpenSSL 3.0+.

    Older libraries and LibreSSL print no group.
    """
    server = s_server(groups="secp384r1")
    result = _client_connects(run_wermit, ssl_pki, server,
                              [_groups_cmd("P-256:secp384r1")])
    server.output()
    assert "CONNECT-OK" in result.stdout, result.stdout
    name, version = _library(wermit_path)
    if name == "OpenSSL" and version >= (3, 0):
        assert "Key exchange group: secp384r1" in result.stdout, \
            result.stdout
    else:
        assert "Key exchange group:" not in result.stdout, result.stdout


# wermit as a /TLS server against openssl s_client.

@pytest.mark.parametrize("protocol", ["ssl", "tls"])
def test_server_hybrid_only_refuses_classical_client(
        server_dir, wermit_tcp_loopback, ssl_pki, mlkem, protocol):
    """A server with GROUPS X25519MLKEM768 refuses an X25519 client."""
    _need(mlkem, HYBRID)
    session = _wermit_server(wermit_tcp_loopback, server_dir, ssl_pki,
                             [_groups_cmd(HYBRID)], protocol)
    out = _s_client(session.port, groups="X25519")
    assert not _handshake_ok(out), (out, session.server_output())


@pytest.mark.parametrize("protocol", ["ssl", "tls"])
def test_server_hybrid_only_accepts_hybrid_client(
        server_dir, wermit_tcp_loopback, ssl_pki, mlkem, protocol):
    """A server with GROUPS X25519MLKEM768 accepts a default client."""
    _need(mlkem, HYBRID)
    session = _wermit_server(wermit_tcp_loopback, server_dir, ssl_pki,
                             [_groups_cmd(HYBRID)], protocol)
    out = _s_client(session.port)
    assert _handshake_ok(out), (out, session.server_output())
    if not _cli_is_libressl():
        assert f"Negotiated TLS1.3 group: {HYBRID}" in out, out


@pytest.mark.parametrize("minver,ok", [("tls1.2", True), ("tls1.3", False)])
def test_server_hybrid_only_with_tls12_client(
        server_dir, wermit_tcp_loopback, ssl_pki, mlkem, minver, ok):
    """GROUPS alone does not stop a TLS 1.2 handshake.

    ML-KEM groups exist only in TLS 1.3.  A TLS 1.2 client that offers
    RSA key transport connects to a server with GROUPS X25519MLKEM768.
    MINIMUM-VERSION TLS1.3 refuses the client.  A LibreSSL server picks
    an ECDHE suite when the client offers one and fails the handshake.
    The client offers only AES256-GCM-SHA384.
    """
    _need(mlkem, HYBRID)
    session = _wermit_server(
        wermit_tcp_loopback, server_dir, ssl_pki,
        [_groups_cmd(HYBRID),
         f"set authentication tls minimum-version {minver}"])
    out = _s_client(session.port, groups=HYBRID,
                    extra=["-tls1_2", "-cipher", "AES256-GCM-SHA384"])
    assert _handshake_ok(out) is ok, (out, session.server_output())
    if ok:
        assert "Server Temp Key" not in out, out


@pytest.mark.parametrize("server_groups,curve", [
    ("P-384", "secp384r1|P-384"), ("P-256", "prime256v1|P-256"),
])
def test_server_tls12_ecdhe_curve(server_dir, wermit_tcp_loopback, ssl_pki,
                                  server_groups, curve):
    """A TLS 1.2 server picks its ECDHE curve from GROUPS.

    The client offers P-256 and P-384.  A server limited to one of them
    uses that curve.  OpenSSL 1.0.2 servers need ecdh_auto for ECDHE.
    The OpenSSL CLI prints the curve as secp384r1, LibreSSL as P-384.
    """
    session = _wermit_server(wermit_tcp_loopback, server_dir, ssl_pki,
                             [_groups_cmd(server_groups)])
    out = _s_client(session.port, groups="P-256:P-384",
                    extra=["-tls1_2", "-cipher", "ECDHE"])
    assert _handshake_ok(out), (out, session.server_output())
    assert re.search(rf"(Server|Peer) Temp Key: ECDH, ({curve}),", out), \
        out


def test_server_classical_groups(server_dir, wermit_tcp_loopback, ssl_pki,
                                 need_tls13):
    """A server with GROUPS secp384r1 refuses a client without secp384r1."""
    session = _wermit_server(wermit_tcp_loopback, server_dir, ssl_pki,
                             [_groups_cmd("secp384r1")])
    out = _s_client(session.port, groups="X25519")
    assert not _handshake_ok(out), (out, session.server_output())
    session = _wermit_server(wermit_tcp_loopback, server_dir, ssl_pki,
                             [_groups_cmd("secp384r1")])
    out = _s_client(session.port, groups="X25519:secp384r1")
    assert _handshake_ok(out), (out, session.server_output())


# Telnet START-TLS and AUTHENTICATION SSL, wermit on both ends.

@pytest.mark.parametrize("starttls", [True, False],
                         ids=["start-tls", "auth-ssl"])
@pytest.mark.parametrize("server_groups,client_groups,ok", [
    ("secp384r1", "X25519", False),
    ("secp384r1", "X25519:secp384r1", True),
    ("X25519", "secp384r1", False),
], ids=["disjoint", "overlap", "disjoint-reversed"])
def test_telnet_groups(server_dir, wermit_tcp_loopback, ssl_pki, need_tls13,
                       starttls, server_groups, client_groups, ok):
    """Telnet TLS uses GROUPS on the server and the client.

    The client requires TLS.  A failed handshake fails the connection.
    """
    server_extra = "" if starttls else "set telopt /server start-tls refused"
    cmds = ", ".join([
        f"set authentication tls rsa-cert-file {ssl_pki['server_crt']}",
        f"set authentication tls rsa-key-file {ssl_pki['server_key']}",
        _groups_cmd(server_groups)])
    session = _telnet_server(server_dir, wermit_tcp_loopback, cmds,
                             server_extra)
    client_setup = ", ".join([
        "set authentication ssl verbose on",
        f"set authentication ssl verify-file {ssl_pki['ca_crt']}",
        _groups_cmd(client_groups),
        TELNET_REFUSE_KERMIT_CLAUSE,
        ("set telopt start-tls required" if starttls else
         "set telopt start-tls refused, "
         "set telopt authentication required")])
    result = session.run_client("remote pwd", protocol="telnet",
                                setup_cmds=client_setup)
    label = "[TLS - OK]" if starttls else "[SSL - OK]"
    if ok:
        assert label in result.stdout, result.stdout
        assert str(server_dir) in result.stdout, result.stdout
    else:
        assert label not in result.stdout, result.stdout
        assert str(server_dir) not in result.stdout, result.stdout


@pytest.mark.parametrize("server_groups,ok", [
    ("", True), ("secp384r1", False), ("X25519:P-256", True),
], ids=["default", "disjoint", "overlap"])
def test_iksd_groups(wermit_path, fakeshadow, tmp_path,  # noqa: F811
                     ssl_pki, need_tls13, server_groups, ok):
    """IKSD applies GROUPS to START-TLS.

    The probe offers only P-256.
    """
    init = tmp_path / "iksd.ini"
    lines = [
        f"set authentication tls rsa-cert-file {ssl_pki['server_crt']}",
        f"set authentication tls rsa-key-file {ssl_pki['server_key']}",
        "set telopt authentication refused"]
    if server_groups:
        lines.append(_groups_cmd(server_groups))
    init.write_text("\n".join(lines) + "\n")
    user = getpass.getuser()
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname = False
    ctx.load_verify_locations(ssl_pki["ca_crt"])
    ctx.set_ecdh_curve("prime256v1")

    def client(port):
        probe = _StartTlsProbe(port, ctx, [user])
        try:
            return True if probe.wait_tls(timeout=15) else None
        except OSError as e:
            return str(e)
        finally:
            probe.sock.close()

    got = _iksd_session(wermit_path, fakeshadow, tmp_path, "",
                        initfile=init, client=client)
    assert (got is True) is ok, got


# FTP AUTH TLS and HTTPS clients against a Python server limited to one
# curve.

@pytest.mark.parametrize("groups,ok", [
    ("", True), ("X25519", False), ("X25519:secp384r1", True),
], ids=["default", "disjoint", "overlap"])
def test_ftp_groups(run_wermit, ssl_pki, tmp_path, need_tls13, groups,
                    ok):
    """FTP AUTH TLS and PROT P data connections use GROUPS."""
    data = b"groups test\n" * 100
    peer = TlsFtpPeer(ssl_pki, files={"f.bin": data})
    peer.ctx.set_ecdh_curve("secp384r1")
    setup = [_groups_cmd(groups)] if groups else []
    result = _session(run_wermit, ssl_pki, peer,
                      ["ftp get f.bin", "echo S=\\v(status)"], tmp_path,
                      setup=setup)
    assert bool(peer.sent("USER")) is ok, (peer.commands, result.stdout)
    if ok:
        assert "S=0" in result.stdout, result.stdout
        assert (tmp_path / "f.bin").read_bytes() == data


class HttpsPeer:
    """A one-connection HTTPS server limited to the secp384r1 group.

    handshake is True after a TLS handshake completes and False after
    one fails.
    """

    def __init__(self, ssl_pki):
        self.ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.ctx.load_cert_chain(ssl_pki["server_crt"],
                                 ssl_pki["server_key"])
        self.ctx.set_ecdh_curve("secp384r1")
        self.handshake = None
        self.srv = socket.create_server(("127.0.0.1", 0))
        self.srv.settimeout(scaled(20))
        self.port = self.srv.getsockname()[1]
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    def _run(self):
        try:
            conn, _ = self.srv.accept()
        except OSError:
            return
        conn.settimeout(scaled(20))
        try:
            with self.ctx.wrap_socket(conn, server_side=True) as s:
                self.handshake = True
                s.recv(4096)
                body = b"hello\n"
                s.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n"
                          b"Connection: close\r\n\r\n%s"
                          % (len(body), body))
        except (OSError, ssl.SSLError):
            if self.handshake is None:
                self.handshake = False

    def close(self):
        """Close the listener and wait for the server thread."""
        self.srv.close()
        self.thread.join(timeout=scaled(10))


@pytest.mark.parametrize("groups,ok", [
    ("", True), ("X25519", False), ("X25519:secp384r1", True),
], ids=["default", "disjoint", "overlap"])
def test_https_groups(run_wermit, ssl_pki, tmp_path, need_tls13, groups,
                      ok):
    """HTTP OPEN /TLS uses GROUPS."""
    peer = HttpsPeer(ssl_pki)
    setup = [_groups_cmd(groups)] if groups else []
    try:
        result = run_wermit(", ".join([
            "set command more-prompting off", f"cd {tmp_path}",
            f"set authentication tls verify-file {ssl_pki['ca_crt']}",
            *setup,
            f"http open /tls localhost {peer.port}",
            "echo S=\\v(status)", "http close", "exit"]), timeout=30)
    finally:
        peer.close()
    assert peer.handshake is ok, (peer.handshake, result.stdout)
