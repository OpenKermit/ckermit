"""
Tests for SET TCP HTTP-PROXY name handling in netopen(), http_open()
and ftp_hookup().
"""
import socket
import threading
import time

import pytest

from conftest import kermit_wait, scaled


@pytest.mark.parametrize("command", [
    "set host 127.0.0.1 9",
    "http open 127.0.0.1 9",
    "ftp open 127.0.0.1 9",
], ids=["set_host", "http_open", "ftp_open"])
def test_long_proxy_name_without_port(run_wermit, wermit_http_available,
                                      command):
    """A proxy name that fills the hostname buffer must not overrun it.

    With no port in the proxy name, the default service name is stored
    after the name in the same buffer.
    """
    if command.startswith("http") and not wermit_http_available:
        pytest.skip("wermit built with NOHTTP")
    result = run_wermit(
        f"set tcp http-proxy {'p' * 1100}, {command}, "
        "echo DONE=[\\v(status)]"
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert "DONE=[1]" in result.stdout, result.stdout


@pytest.mark.parametrize("host,target", [
    ("localhost", "localhost"),
    ("127.0.0.1", "127.0.0.1"),
    ("::1", "[::1]"),
], ids=["name", "ipv4", "ipv6"])
def test_set_host_connects_to_proxy_port(run_wermit, wermit_http_available,
                                         host, target):
    """SET HOST through an HTTP proxy connects to the proxy port.

    The client asks the proxy for port 1 of host.  Nothing listens
    there.  The proxy answers the CONNECT request and sends a line.  The
    client must read that line.
    """
    if not wermit_http_available:
        pytest.skip("wermit built with NOHTTP")
    requests = []
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    srv.settimeout(scaled(20))

    def run():
        try:
            conn, _ = srv.accept()
        except OSError:
            return
        with conn:
            conn.settimeout(scaled(20))
            req = b""
            try:
                while b"\r\n\r\n" not in req:
                    data = conn.recv(4096)
                    if not data:
                        return
                    req += data
                requests.append(req.split(b"\r\n")[0].decode("latin-1"))
                conn.sendall(b"HTTP/1.0 200 Connection established\r\n\r\n"
                             b"HELLO\r\n")
                time.sleep(1)
            except OSError:
                pass

    thread = threading.Thread(target=run, daemon=True)
    thread.start()
    try:
        result = run_wermit(
            f"set tcp http-proxy 127.0.0.1:{srv.getsockname()[1]}, "
            f"set host {host} 1 /raw-socket, if fail exit 3, "
            f"input {kermit_wait()} HELLO, if fail exit 4, close",
            timeout=30)
    finally:
        srv.close()
        thread.join(timeout=scaled(5))
    assert requests and requests[0].startswith(f"CONNECT {target}:1 "), (
        requests, result.stdout, result.stderr)
    assert result.returncode == 0, result.stdout + result.stderr
