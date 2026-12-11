"""Tests for answers to TLS client certificate prompts.

A client that finds a problem with a server certificate prompts
"Continue (Y/N)".  Yes continues the connection.  No and end of input
refuse the connection.  Each test supplies its answer on stdin.
"""

import shutil
import subprocess

import pytest

from conftest import scaled

pytestmark = pytest.mark.skipif(
    shutil.which("openssl") is None,
    reason="openssl CLI not found on PATH"
)


@pytest.fixture(autouse=True)
def _require_ssl(wermit_ssl_available):
    """Skip each test when wermit has no SSL/TLS support."""
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")


# stdin data for each answer case.  None gives empty stdin (end of
# input).  Answers repeat because an untrusted CA can prompt twice.
ANSWERS = [(None, False), ("no\n" * 4, False), ("yes\n" * 4, True)]
ANSWER_IDS = ["eof", "no", "yes"]


def _client(run_wermit, connect, answer, setup=()):
    """Run a client using the connect commands and return the result.

    Pass answer on stdin.  The client echoes CONNECT-OK or CONNECT-FAIL.
    """
    cmds = ["set command more-prompting off",
            "set tcp reverse-dns-lookup off", *setup, *connect,
            "if success echo CONNECT-OK", "if fail echo CONNECT-FAIL",
            "exit"]
    return run_wermit(", ".join(cmds), input_data=answer or "",
                      timeout=30)


def _check(result, ok):
    """Assert the client connected when ok is True and refused otherwise."""
    out = result.stdout
    assert "Continue" in out, out
    assert ("CONNECT-OK" in out) is ok, out
    assert ("CONNECT-FAIL" in out) is not ok, out


# Certificate problems that the client verify callback and the
# hostname check find.  Each entry gives the server certificate name in
# ssl_pki, the client verify-file name, and the host name.
PROBLEMS = {
    "untrusted-ca": ("server", "untrusted_ca_crt", "localhost"),
    "expired": ("expired", "ca_crt", "localhost"),
    "self-signed": ("selfsigned_server", "ca_crt", "localhost"),
    "name-mismatch": ("ip_server", "ca_crt", "localhost"),
}


@pytest.mark.parametrize("answer,ok", ANSWERS, ids=ANSWER_IDS)
@pytest.mark.parametrize("problem", list(PROBLEMS))
@pytest.mark.parametrize("protocol", ["ssl", "tls"])
def test_certificate_problem_prompt(server_dir, wermit_tcp_loopback,
                                    run_wermit, ssl_pki, protocol,
                                    problem, answer, ok):
    """Verify the prompt answer controls whether the connection proceeds.

    With the default VERIFY PEER-CERT, the client prompts on each
    certificate problem.  Yes connects.  No and end of input refuse the
    connection.
    """
    cert, verify, host = PROBLEMS[problem]
    session = wermit_tcp_loopback(
        server_dir, protocol=protocol,
        setup_cmds=(
            f"set authentication ssl rsa-cert-file {ssl_pki[cert + '_crt']}, "
            f"set authentication ssl rsa-key-file {ssl_pki[cert + '_key']}"))
    result = _client(
        run_wermit, [f"set host {host} {session.port} /{protocol}"],
        answer, [f"set authentication ssl verify-file {ssl_pki[verify]}"])
    _check(result, ok)


def test_untrusted_ca_second_prompt_eof(server_dir, wermit_tcp_loopback,
                                        run_wermit, ssl_pki):
    """Verify Yes then end of input refuses on two-prompt verification.

    OpenSSL calls the verify callback twice for an untrusted issuer.
    LibreSSL calls the verify callback once.  On LibreSSL, a single Yes
    connects.
    """
    cert, verify, host = PROBLEMS["untrusted-ca"]
    session = wermit_tcp_loopback(
        server_dir, protocol="tls",
        setup_cmds=(
            f"set authentication ssl rsa-cert-file {ssl_pki[cert + '_crt']}, "
            f"set authentication ssl rsa-key-file {ssl_pki[cert + '_key']}"))
    result = _client(
        run_wermit, [f"set host {host} {session.port} /tls"], "yes\n",
        [f"set authentication ssl verify-file {ssl_pki[verify]}"])
    prompts = result.stdout.count("Continue")
    assert prompts in (1, 2), result.stdout
    _check(result, prompts == 1)


@pytest.mark.parametrize("problem", list(PROBLEMS))
def test_verify_no_does_not_prompt(server_dir, wermit_tcp_loopback,
                                   run_wermit, ssl_pki, problem):
    """VERIFY NO connects without prompting when stdin is empty."""
    cert, verify, host = PROBLEMS[problem]
    session = wermit_tcp_loopback(
        server_dir, protocol="tls",
        setup_cmds=(
            f"set authentication ssl rsa-cert-file {ssl_pki[cert + '_crt']}, "
            f"set authentication ssl rsa-key-file {ssl_pki[cert + '_key']}"))
    result = _client(
        run_wermit, [f"set host {host} {session.port} /tls"], None,
        ["set authentication ssl verify no",
         f"set authentication ssl verify-file {ssl_pki[verify]}"])
    assert "Continue" not in result.stdout, result.stdout
    assert "CONNECT-OK" in result.stdout, result.stdout


@pytest.fixture
def anon_server():
    """Return a factory for an openssl s_server with no certificate.

    The server offers anonymous TLS 1.2 suites at security level 0 and
    accepts one connection.  The factory returns the port.
    """
    procs = []

    def _start():
        proc = subprocess.Popen(
            ["openssl", "s_server", "-accept", "127.0.0.1:0", "-nocert",
             "-cipher", "aNULL:@SECLEVEL=0", "-tls1_2", "-naccept", "1"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True)
        procs.append(proc)
        lines = []
        for line in proc.stdout:
            lines.append(line)
            if line.startswith("ACCEPT"):
                port = line.strip().rsplit(":", 1)[-1]
                if port.isdigit():
                    return int(port)
                break
        pytest.skip("this openssl s_server cannot serve anonymous TLS: "
                    + "".join(lines))

    yield _start
    for proc in procs:
        if proc.poll() is None:
            proc.kill()
        proc.wait(timeout=scaled(5))
        proc.stdout.close()
        proc.stdin.close()


@pytest.mark.parametrize("answer,ok", ANSWERS, ids=ANSWER_IDS)
@pytest.mark.parametrize("how", ["tls", "ssl", "http"])
def test_no_server_certificate_prompt(run_wermit, anon_server, how,
                                      answer, ok):
    """Verify the missing-certificate prompt controls the connection.

    ck_ssl_outgoing() prompts for /TLS and /SSL.  ck_ssl_http_client()
    prompts for HTTP OPEN /TLS.
    """
    port = anon_server()
    if how == "http":
        connect = [f"http open /tls 127.0.0.1 {port}"]
    else:
        connect = [f"set host 127.0.0.1 {port} /{how}"]
    result = _client(run_wermit, connect, answer,
                     ["set authentication tls cipher-list "
                      "aNULL:@SECLEVEL=0",
                      "set authentication ssl cipher-list "
                      "aNULL:@SECLEVEL=0"])
    assert "didn't provide a certificate" in result.stdout, result.stdout
    _check(result, ok)
