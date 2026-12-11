"""
Tests for the name a TLS client checks against the server certificate
and sends as SNI.

The client checks the name given to SET HOST.  TLS ignores the
reverse-DNS name of the server's address.  By default, fakerdns.so
returns FAKE_NAME as the reverse-DNS name for every address.  FAKE_NAME
never matches a test certificate.

A Telnet connection over IPv4 looks up the reverse-DNS name with SET
TCP REVERSE-DNS-LOOKUP ON, and with AUTO for a host name.  /SSL, /TLS,
/SSL-RAW, /TLS-RAW, and HTTP proxy connections do no reverse lookup.
The tests force IPv4 when the build has SET TCP ADDRESS-FAMILY.
"""
import os
import platform
import shutil
import socket
import ssl
import subprocess
import threading
import time

import pytest

from conftest import (
    assert_ok, kermit_wait, PROTOCOL_STARTUP_OFF, scaled,
    ssl_client_setup_cmds, SSL_CONNECT_FAILURE_CODE, TCP_TIMEOUT_MARGIN,
    TELNET_REFUSE_KERMIT_CLAUSE,
)
from test_iksd_login import _elf_info

HERE = os.path.dirname(os.path.abspath(__file__))
FAKE_NAME = "rdns.invalid"
MISMATCH = "does not match"

IAC, SB, SE, WILL, DO = 255, 250, 240, 251, 253
START_TLS, FOLLOWS = 46, 1

pytestmark = pytest.mark.skipif(
    shutil.which("openssl") is None,
    reason="openssl CLI not found on PATH"
)


@pytest.fixture(autouse=True)
def _require_ssl(wermit_ssl_available):
    """Skip each test when wermit has no SSL/TLS support."""
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")


@pytest.fixture(scope="session")
def fakerdns(tmp_path_factory, wermit_path, wermit_sanitized):
    """Build fakerdns.so and return its path, or skip.

    Skip on unsupported platforms, when cc is unavailable or fails, or
    when LD_PRELOAD cannot load fakerdns.so into wermit (static,
    sanitizer, or cross-architecture builds).
    """
    if wermit_sanitized:
        pytest.skip("LD_PRELOAD does not run with a sanitizer build")
    system = platform.system()
    if (system not in ("Linux", "FreeBSD", "NetBSD", "OpenBSD")
            or not shutil.which("cc")):
        pytest.skip("fakerdns needs cc on Linux or a BSD")
    machine, dynamic = _elf_info(wermit_path)
    if not dynamic:
        pytest.skip("LD_PRELOAD does not run with a static wermit")
    lib = tmp_path_factory.mktemp("fakerdns") / "fakerdns.so"
    cmd = ["cc", "-O1", "-shared", "-fPIC", "-o", str(lib),
           os.path.join(HERE, "fakerdns.c")]
    if system == "Linux":
        cmd.append("-ldl")
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        pytest.skip("cannot build fakerdns.so: " + result.stderr[-200:])
    if _elf_info(str(lib))[0] != machine:
        pytest.skip("fakerdns.so and wermit differ in machine type")
    return str(lib)


@pytest.fixture(scope="session")
def ipv4_cmd(wermit_path):
    """Return a command that makes the client use IPv4, or "".

    A build without CK_IPV6 has no SET TCP ADDRESS-FAMILY and connects
    over IPv4 only.
    """
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-C",
         "set command more-prompting off, show tcp, exit"],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10))
    if "address-family:" in result.stdout:
        return "set tcp address-family ipv4"
    return ""


def _run_client(wermit_path, host, port, protocol, rdns, setup,
                cmds="remote pwd", lib=None, fake=FAKE_NAME):
    """Connect a wermit client to host and port and run cmds.

    rdns is the SET TCP REVERSE-DNS-LOOKUP value.  setup runs before
    SET HOST.  When lib is not None, set LD_PRELOAD to lib and
    FAKERDNS_NAME to fake.  Return the CompletedProcess.
    """
    proto = f" /{protocol}" if protocol else ""
    setup = f"{setup}, " if setup else ""
    cmd = [wermit_path, "-H", "-Y", "-C",
           "set command more-prompting off, "
           f"{PROTOCOL_STARTUP_OFF}, "
           f"set tcp reverse-dns-lookup {rdns}, "
           "set authentication ssl verbose on, "
           f"{setup}"
           f"set host {host} {port}{proto}, "
           f"if failure exit {SSL_CONNECT_FAILURE_CODE}, "
           f"{cmds}, close, exit"]
    env = dict(os.environ)
    if lib:
        env["LD_PRELOAD"] = lib
        env["FAKERDNS_NAME"] = fake
    return subprocess.run(cmd, env=env, stdin=subprocess.DEVNULL,
                          capture_output=True, text=True,
                          start_new_session=True,
                          timeout=scaled(10 + TCP_TIMEOUT_MARGIN))


def _check_lookup(result, expect_lookup, fake=FAKE_NAME):
    """Verify whether the client looked up fake as the reverse-DNS name.

    Skip the test when expect_lookup is true and fakerdns.so did not
    supply fake.  A missing fake name means the C library bypassed the
    preloaded functions.
    """
    looked_up = f"{fake} connected on port" in result.stdout
    if expect_lookup and not looked_up:
        pytest.skip("fakerdns.so did not replace the reverse lookup: "
                    + result.stdout[-300:])
    if not expect_lookup:
        assert not looked_up, result.stdout


def _server_cert_cmds(ssl_pki, cert):
    """Return SET AUTHENTICATION commands for ssl_pki leaf cert."""
    return ("set authentication ssl rsa-cert-file "
            f"{ssl_pki[cert + '_crt']}, "
            "set authentication ssl rsa-key-file "
            f"{ssl_pki[cert + '_key']}")


# (SET HOST switch, server setup, client setup, Telnet).  auth-ssl
# refuses START-TLS on both sides.  The AUTHENTICATION option's SSL
# type then runs the handshake.
PATHS = {
    "start-tls": ("telnet", TELNET_REFUSE_KERMIT_CLAUSE,
                  TELNET_REFUSE_KERMIT_CLAUSE, True),
    "auth-ssl": ("telnet",
                 f"{TELNET_REFUSE_KERMIT_CLAUSE}, "
                 "set telopt /server start-tls refused",
                 f"{TELNET_REFUSE_KERMIT_CLAUSE}, "
                 "set telopt start-tls refused", True),
    "ssl": ("ssl", "", "", False),
    "tls": ("tls", "", "", False),
}


def _start_server(wermit_tcp_loopback, server_dir, ssl_pki, path, cert):
    """Start a wermit server for PATHS[path] with leaf cert."""
    protocol, server_setup, _, _ = PATHS[path]
    setup = _server_cert_cmds(ssl_pki, cert)
    if server_setup:
        setup += ", " + server_setup
    return wermit_tcp_loopback(server_dir, protocol=protocol,
                               setup_cmds=setup)


def _client_setup(ssl_pki, ipv4_cmd, path, extra=""):
    """Return the client setup commands for PATHS[path]."""
    parts = [ssl_client_setup_cmds(ssl_pki), ipv4_cmd, PATHS[path][2],
             extra]
    return ", ".join(p for p in parts if p)


@pytest.mark.parametrize("path", list(PATHS))
@pytest.mark.parametrize("rdns", ["on", "auto", "off"])
def test_name_check_uses_typed_hostname(server_dir, wermit_tcp_loopback,
                                        ssl_pki, fakerdns, ipv4_cmd,
                                        wermit_path, path, rdns):
    """Verify the name check uses the host name given to SET HOST.

    The certificate names localhost.  The client connects to localhost.
    The reverse-DNS name of 127.0.0.1 is FAKE_NAME.  The session must
    complete with no name warning.
    """
    protocol, _, _, telnet = PATHS[path]
    session = _start_server(wermit_tcp_loopback, server_dir, ssl_pki,
                            path, "server")
    result = _run_client(wermit_path, "localhost", session.port, protocol,
                         rdns, _client_setup(ssl_pki, ipv4_cmd, path),
                         lib=fakerdns)
    _check_lookup(result, telnet and rdns != "off")
    assert "[SSL - OK]" in result.stdout or "[TLS - " in result.stdout, (
        result.stdout)
    assert MISMATCH not in result.stdout, result.stdout
    assert_ok(result)
    assert str(server_dir) in result.stdout, result.stdout


@pytest.mark.parametrize("path", ["start-tls", "auth-ssl", "ssl"])
@pytest.mark.parametrize("rdns", ["on", "auto", "off"])
def test_ip_literal_checks_ip_san(server_dir, wermit_tcp_loopback, ssl_pki,
                                  fakerdns, ipv4_cmd, wermit_path, path,
                                  rdns):
    """Verify an address given to SET HOST matches an iPAddress entry.

    The certificate names only IP addresses, including 127.0.0.1.  AUTO
    does no reverse lookup for an address literal.  ON looks up
    FAKE_NAME on a Telnet connection.  The client must check 127.0.0.1
    in each case.
    """
    protocol, _, _, telnet = PATHS[path]
    session = _start_server(wermit_tcp_loopback, server_dir, ssl_pki,
                            path, "ip_server")
    result = _run_client(wermit_path, "127.0.0.1", session.port, protocol,
                         rdns, _client_setup(ssl_pki, ipv4_cmd, path),
                         lib=fakerdns)
    _check_lookup(result, telnet and rdns == "on")
    assert "[SSL - OK]" in result.stdout or "[TLS - " in result.stdout, (
        result.stdout)
    assert MISMATCH not in result.stdout, result.stdout
    assert_ok(result)


@pytest.mark.parametrize("path", ["start-tls", "auth-ssl"])
def test_reverse_name_does_not_satisfy_check(server_dir,
                                             wermit_tcp_loopback, ssl_pki,
                                             fakerdns, ipv4_cmd,
                                             wermit_path, path):
    """Verify a matching reverse-DNS name does not hide a mismatch.

    The certificate names localhost and no address.  The client
    connects to 127.0.0.1.  The reverse-DNS name of 127.0.0.1 is
    localhost.  The client must warn that 127.0.0.1 does not match.
    """
    session = _start_server(wermit_tcp_loopback, server_dir, ssl_pki,
                            path, "server")
    result = _run_client(wermit_path, "127.0.0.1", session.port, "telnet",
                         "on", _client_setup(ssl_pki, ipv4_cmd, path),
                         lib=fakerdns, fake="localhost")
    _check_lookup(result, True, fake="localhost")
    assert "[SSL - OK]" in result.stdout or "[TLS - " in result.stdout, (
        result.stdout)
    assert '("127.0.0.1") ' + MISMATCH in result.stdout, result.stdout


class _StartTlsServer:
    """Telnet server on 127.0.0.1 that runs START-TLS for one client.

    The server sends DO START-TLS.  After receiving WILL START-TLS, the
    server sends SB START-TLS FOLLOWS.  After receiving the client's SB
    START-TLS FOLLOWS, the server runs a TLS handshake, records the SNI
    name in self.names, and closes the connection.  Reading one byte at
    a time before the handshake leaves the TLS ClientHello unread in the
    socket.
    """

    def __init__(self, ctx):
        self.ctx = ctx
        self.names = []
        ctx.sni_callback = lambda sock, name, c: self.names.append(name)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(1)
        self.sock.settimeout(scaled(20))
        self.port = self.sock.getsockname()[1]
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    @staticmethod
    def _read_until(conn, seq):
        buf = b""
        while not buf.endswith(seq):
            b = conn.recv(1)
            if not b:
                return False
            buf += b
        return True

    def _run(self):
        try:
            conn, _ = self.sock.accept()
        except OSError:
            return
        try:
            conn.settimeout(scaled(20))
            conn.sendall(bytes([IAC, DO, START_TLS]))
            if not self._read_until(conn, bytes([IAC, WILL, START_TLS])):
                return
            conn.sendall(bytes([IAC, SB, START_TLS, FOLLOWS, IAC, SE]))
            if not self._read_until(
                    conn, bytes([IAC, SB, START_TLS, FOLLOWS, IAC, SE])):
                return
            with self.ctx.wrap_socket(conn, server_side=True) as s:
                time.sleep(0.5)
                s.close()
        except (OSError, ssl.SSLError):
            pass
        finally:
            conn.close()

    def close(self):
        self.sock.close()
        self.thread.join(timeout=scaled(5))


@pytest.mark.parametrize("host,fake,sni", [
    ("localhost", FAKE_NAME, ["localhost"]),
    ("127.0.0.1", "localhost", [None]),
], ids=["name", "ip-literal"])
def test_starttls_sni_uses_typed_hostname(ssl_pki, fakerdns, ipv4_cmd,
                                          wermit_path, host, fake, sni):
    """Verify START-TLS sends the SET HOST name as SNI.

    The reverse-DNS name of 127.0.0.1 is fake.  The client sends a host
    name given to SET HOST as SNI.  For an address literal, the client
    omits SNI even when the reverse-DNS name is a host name.  OpenSSL
    passes None to the SNI callback when SNI is absent.
    """
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(ssl_pki["server_crt"], ssl_pki["server_key"])
    srv = _StartTlsServer(ctx)
    try:
        result = _run_client(
            wermit_path, host, srv.port, "telnet", "on",
            ", ".join(p for p in [ssl_client_setup_cmds(ssl_pki),
                                  ipv4_cmd,
                                  "set authentication ssl certs-ok on"]
                      if p),
            cmds=f"input {kermit_wait()} NOTHING", lib=fakerdns,
            fake=fake)
    finally:
        srv.close()
    _check_lookup(result, True, fake=fake)
    assert srv.names == sni, (srv.names, result.stdout)


@pytest.mark.parametrize("protocol", ["ssl-raw", "tls-raw"])
def test_raw_sni_uses_typed_hostname(ssl_pki, fakerdns, wermit_path,
                                     protocol):
    """Verify /SSL-RAW and /TLS-RAW send the SET HOST name as SNI.

    Raw SSL and TLS connections do no reverse lookup even with SET TCP
    REVERSE-DNS-LOOKUP ON.
    """
    names = []
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(ssl_pki["server_crt"], ssl_pki["server_key"])
    ctx.sni_callback = lambda sock, name, c: names.append(name)
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    srv.settimeout(scaled(20))

    def run():
        try:
            conn, _ = srv.accept()
            with ctx.wrap_socket(conn, server_side=True) as s:
                s.sendall(b"HELLO\r\n")
                time.sleep(1)
        except (OSError, ssl.SSLError):
            pass

    thread = threading.Thread(target=run, daemon=True)
    thread.start()
    try:
        result = _run_client(wermit_path, "localhost",
                             srv.getsockname()[1], protocol, "on",
                             ssl_client_setup_cmds(ssl_pki),
                             cmds=f"input {kermit_wait()} HELLO",
                             lib=fakerdns)
    finally:
        srv.close()
        thread.join(timeout=scaled(5))
    _check_lookup(result, False)
    assert names == ["localhost"], (names, result.stdout)
    assert MISMATCH not in result.stdout, result.stdout


class _ConnectProxy:
    """HTTP CONNECT proxy on 127.0.0.1 for one client.

    The proxy records the CONNECT request line in self.requests.
    Regardless of the requested target, the proxy connects to 127.0.0.1
    on target_port and relays bytes both ways.
    """

    def __init__(self, target_port):
        self.target_port = target_port
        self.requests = []
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(1)
        self.sock.settimeout(scaled(20))
        self.port = self.sock.getsockname()[1]
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    def _run(self):
        try:
            conn, _ = self.sock.accept()
        except OSError:
            return
        with conn:
            conn.settimeout(scaled(20))
            req = b""
            while b"\r\n\r\n" not in req:
                data = conn.recv(4096)
                if not data:
                    return
                req += data
            head, _, rest = req.partition(b"\r\n\r\n")
            self.requests.append(head.split(b"\r\n")[0].decode("latin-1"))
            try:
                up = socket.create_connection(
                    ("127.0.0.1", self.target_port), timeout=scaled(20))
            except OSError:
                return
            with up:
                conn.sendall(
                    b"HTTP/1.0 200 Connection established\r\n\r\n")
                if rest:
                    up.sendall(rest)
                t = threading.Thread(target=self._pipe, args=(up, conn),
                                     daemon=True)
                t.start()
                self._pipe(conn, up)
                t.join(timeout=scaled(5))

    @staticmethod
    def _pipe(src, dst):
        try:
            while True:
                data = src.recv(65536)
                if not data:
                    break
                dst.sendall(data)
        except OSError:
            pass
        try:
            dst.shutdown(socket.SHUT_WR)
        except OSError:
            pass

    def close(self):
        self.sock.close()
        self.thread.join(timeout=scaled(5))


@pytest.mark.parametrize("host,cert,target", [
    ("localhost", "server", "localhost"),
    ("127.0.0.1", "ip_server", "127.0.0.1"),
    ("::1", "ip_server", "[::1]"),
], ids=["name", "ipv4", "ipv6"])
def test_http_proxy_checks_target_name(server_dir, wermit_tcp_loopback,
                                       ssl_pki, wermit_path, host, cert,
                                       target):
    """Verify a TLS session through an HTTP proxy checks the target name.

    The client connects to the proxy port and requests host.  The proxy
    connects to the server regardless of the requested target.  The
    server certificate names either localhost or the addresses 127.0.0.1
    and ::1.  The client must check host instead of the proxy address or
    a truncated CONNECT target.
    """
    session = wermit_tcp_loopback(server_dir, protocol="ssl",
                                  setup_cmds=_server_cert_cmds(ssl_pki,
                                                               cert))
    proxy = _ConnectProxy(session.port)
    try:
        result = _run_client(
            wermit_path, host, session.port, "ssl", "auto",
            f"set tcp http-proxy 127.0.0.1:{proxy.port}, "
            f"{ssl_client_setup_cmds(ssl_pki)}")
    finally:
        proxy.close()
    assert len(proxy.requests) == 1, (proxy.requests, result.stdout)
    assert proxy.requests[0].startswith(
        f"CONNECT {target}:{session.port} "), (proxy.requests,
                                               result.stdout)
    assert "[SSL - OK]" in result.stdout, result.stdout
    assert MISMATCH not in result.stdout, result.stdout
    assert_ok(result)
    assert str(server_dir) in result.stdout, result.stdout
