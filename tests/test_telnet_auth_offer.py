"""Tests for the Telnet AUTHENTICATION request that a server sends.

A server requests AUTHENTICATION only when it has an authentication
method to offer.  SSL is the only method in a build without Kerberos or
SRP.  The server offers SSL when it has a certificate and TLS is not
active.
"""

import getpass
import shutil
import socket
import time

import pytest

from conftest import (
    DO, DONT, IAC, SB, SE, START_TLS, TELNET_REFUSE_KERMIT_CLAUSE, WILL,
    WONT, assert_ok, scaled,
)
from test_iksd_login import _iksd_session, fakeshadow  # noqa: F401
from test_ssl_cert_chain import _telnet_server

pytestmark = pytest.mark.skipif(
    shutil.which("openssl") is None,
    reason="openssl CLI not found on PATH"
)

AUTHENTICATION = 37
SGA = 3
SSL_METHOD = bytes([7, 0])
NO_METHOD = "No authentication method available"
SERVER = "set telopt /server "


@pytest.fixture(autouse=True)
def _require_ssl(wermit_ssl_available):
    """Skip each test when wermit has no SSL/TLS support."""
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")


@pytest.fixture(autouse=True)
def _require_no_other_method(run_wermit):
    """Skip each test when wermit supports Kerberos or SRP."""
    result = run_wermit("set command more-prompting off, "
                        "show features, exit")
    if "CK_KERBEROS" in result.stdout or "CK_SRP" in result.stdout:
        pytest.skip("wermit supports Kerberos or SRP")


def _cert_cmds(ssl_pki):
    """Return commands to load the server certificate and private key."""
    return [f"set authentication tls rsa-cert-file {ssl_pki['server_crt']}",
            f"set authentication tls rsa-key-file {ssl_pki['server_key']}"]


def _probe(port, offer=False):
    """Negotiate Telnet options with a server on port.

    Return (commands, lists).  commands is the set of received
    (command, option) pairs.  lists holds the body of each received
    SB AUTHENTICATION SEND.  Accept DO AUTHENTICATION, DO
    SUPPRESS-GO-AHEAD, and all WILL offers.  Refuse all other DO
    requests.  When offer is True, send WILL AUTHENTICATION first.

    Stop when the server answers AUTHENTICATION or requests an option
    that follows AUTHENTICATION in tn_start().
    """
    commands, lists, buf = set(), [], b""
    deadline = time.monotonic() + scaled(10)
    with socket.create_connection(("127.0.0.1", port),
                                  timeout=scaled(10)) as sock:
        if offer:
            sock.sendall(bytes([IAC, WILL, AUTHENTICATION]))
        while time.monotonic() < deadline:
            try:
                got = sock.recv(4096)
            except OSError:
                break
            if not got:
                break
            buf += got
            while len(buf) >= 3:
                if buf[0] != IAC:
                    buf = buf[1:]
                    continue
                if buf[1] == SB:
                    end = buf.find(bytes([IAC, SE]))
                    if end < 0:
                        break
                    if buf[2:4] == bytes([AUTHENTICATION, 1]):
                        lists.append(buf[4:end])
                    buf = buf[end + 2:]
                    continue
                cmd, opt = buf[1], buf[2]
                buf = buf[3:]
                commands.add((cmd, opt))
                if cmd == DO:
                    ok = opt in (AUTHENTICATION, SGA)
                    if not (offer and opt == AUTHENTICATION):
                        sock.sendall(bytes([IAC, WILL if ok else WONT,
                                            opt]))
                elif cmd == WILL:
                    sock.sendall(bytes([IAC, DO, opt]))
            if lists or (DONT, AUTHENTICATION) in commands:
                break
            if (DO, SGA) in commands and not offer and \
                    (DO, AUTHENTICATION) not in commands:
                break
    return commands, lists


@pytest.mark.parametrize("cert,extra,want", [
    (False, [], None),
    (False, [SERVER + "authentication accepted"], None),
    (False, [SERVER + "authentication refused"], None),
    (False, [SERVER + "authentication required"], b""),
    (True, [], SSL_METHOD),
    (True, [SERVER + "authentication refused"], None),
    (True, [SERVER + "start-tls refused"], SSL_METHOD),
    (False, [SERVER + "encryption required required"], b""),
    (True, ["set telnet authentication how-flag mutual"], None),
], ids=["no-cert", "no-cert-accepted", "no-cert-refused",
        "no-cert-required", "cert", "cert-refused", "cert-no-starttls",
        "no-cert-encryption-required", "cert-mutual-only"])
def test_server_request(server_dir, wermit_tcp_loopback, ssl_pki, cert,
                        extra, want):
    """The server requests AUTHENTICATION only with a method to offer.

    want is the expected method list or None when the server sends no
    request.  A server that requires AUTHENTICATION or ENCRYPTION
    requests AUTHENTICATION with an empty list.  SSL supports only
    one-way authentication.
    """
    cmds = (_cert_cmds(ssl_pki) if cert else []) + extra
    cmds.append("set tcp reverse-dns-lookup off")
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             ", ".join(cmds))
    commands, lists = _probe(session.port)
    note = (commands, lists, session.server_output())
    assert ((DO, AUTHENTICATION) in commands) is (want is not None), note
    assert lists == ([] if want is None else [want]), note


@pytest.mark.parametrize("extra", [[], [SERVER + "authentication accepted"]],
                         ids=["default", "accepted"])
@pytest.mark.parametrize("cert", [False, True], ids=["no-cert", "cert"])
def test_client_offers_first(server_dir, wermit_tcp_loopback, ssl_pki, cert,
                             extra):
    """A server without a method refuses WILL AUTHENTICATION."""
    cmds = (_cert_cmds(ssl_pki) if cert else []) + extra
    cmds.append("set tcp reverse-dns-lookup off")
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             ", ".join(cmds))
    commands, lists = _probe(session.port, offer=True)
    note = (commands, lists, session.server_output())
    assert ((DONT, AUTHENTICATION) in commands) is not cert, note
    assert lists == ([SSL_METHOD] if cert else []), note


@pytest.mark.parametrize("cert", [False, True], ids=["plain", "start-tls"])
def test_client_prints_no_failure(server_dir, wermit_tcp_loopback, ssl_pki,
                                  cert):
    """A wermit client connects without an authentication failure message.

    After START-TLS, the server has no method to offer.
    """
    cmds = _cert_cmds(ssl_pki) if cert else [
        "set tcp reverse-dns-lookup off"]
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             ", ".join(cmds))
    result = session.run_client(
        "remote pwd", protocol="telnet",
        setup_cmds="set authentication ssl verbose on, set authentication "
        f"ssl verify-file {ssl_pki['ca_crt']}, "
        f"{TELNET_REFUSE_KERMIT_CLAUSE}")
    assert_ok(result)
    assert ("[TLS - OK]" in result.stdout) is cert, result.stdout
    assert NO_METHOD not in result.stdout, result.stdout


def test_required_still_refuses(server_dir, wermit_tcp_loopback):
    """A server that requires AUTHENTICATION closes the connection.

    When the server has no authentication method to offer, the client
    does not reach the server prompt.
    """
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             SERVER + "authentication required")
    result = session.run_client("remote pwd", protocol="telnet",
                                setup_cmds=TELNET_REFUSE_KERMIT_CLAUSE)
    assert str(server_dir) not in result.stdout, result.stdout


@pytest.mark.parametrize("cert", [False, True], ids=["no-cert", "cert"])
def test_iksd_request(wermit_path, fakeshadow, tmp_path,  # noqa: F811
                      ssl_pki, cert):
    """IKSD requests AUTHENTICATION only with a method to offer."""
    init = tmp_path / "iksd.ini"
    lines = _cert_cmds(ssl_pki) if cert else ["echo"]
    init.write_text("\n".join(lines) + "\n")
    commands, lists = _iksd_session(
        wermit_path, fakeshadow, tmp_path, "", initfile=init,
        client=_probe)
    assert ((DO, AUTHENTICATION) in commands) is cert, (commands, lists)
    assert lists == ([SSL_METHOD] if cert else []), (commands, lists)
