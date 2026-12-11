"""Tests for SET AUTHENTICATION SSL {RSA,DSA}-CERT-CHAIN-FILE.

A server with a certificate signed by an intermediate CA must send the
intermediate certificates from the chain file.  A client that trusts
only the root CA then verifies the server.  The chain file may contain
only intermediate certificates, or the server certificate followed by
intermediate certificates (such as fullchain.pem from Let's Encrypt).
"""

import getpass
import shutil
import ssl
import socket

import pytest

from conftest import (
    _make_ca, _make_leaf, _openssl, assert_ok, scaled,
    TELNET_REFUSE_KERMIT_CLAUSE, TelnetTlsClient,
)
from test_iksd_login import _iksd_session, fakeshadow  # noqa: F401

pytestmark = pytest.mark.skipif(
    shutil.which("openssl") is None,
    reason="openssl CLI not found on PATH"
)


@pytest.fixture(autouse=True)
def _require_ssl(wermit_ssl_available):
    """Skip each test when wermit has no SSL/TLS support."""
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")


def _make_intermediate(d, name, subj, ca_key, ca_crt):
    """Create an intermediate CA certificate signed by ca_crt.

    Return (key_path, crt_path).
    """
    key = d / f"{name}.key"
    csr = d / f"{name}.csr"
    crt = d / f"{name}.crt"
    ext = d / f"{name}_ext.cnf"
    ext.write_text("basicConstraints=critical,CA:TRUE\n"
                   "keyUsage=critical,keyCertSign,cRLSign\n")
    _openssl("req", "-newkey", "rsa:2048", "-nodes", "-keyout", str(key),
             "-out", str(csr), "-subj", subj)
    _openssl("x509", "-req", "-in", str(csr), "-CA", str(ca_crt),
             "-CAkey", str(ca_key), "-CAcreateserial",
             "-CAserial", str(d / f"{name}.srl"), "-out", str(crt),
             "-days", "2", "-extfile", str(ext))
    return key, crt


def _cat(path, *parts):
    """Concatenate the files in parts into path and return path."""
    path.write_bytes(b"".join(p.read_bytes() for p in parts))
    return path


@pytest.fixture(scope="module")
def chain_pki(tmp_path_factory, wermit_ssl_available):
    """Create a test PKI with a root CA, two intermediates, and two leaves.

    The RSA leaf chains to the root through intermediate A.  The EC
    (P-256) leaf chains to the root through intermediate B.  Each leaf
    has CN and SAN "localhost".  Return a dictionary mapping names to
    certificates, keys, valid chain files, and invalid chain files.
    """
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")
    d = tmp_path_factory.mktemp("chain_pki")
    root_key, root_crt = _make_ca(d, "root", "/CN=Chain Test Root")
    ia_key, ia_crt = _make_intermediate(d, "inter_a",
                                        "/CN=Chain Test Intermediate A",
                                        root_key, root_crt)
    ib_key, ib_crt = _make_intermediate(d, "inter_b",
                                        "/CN=Chain Test Intermediate B",
                                        root_key, root_crt)
    ec_key = d / "ec.key"
    _openssl("ecparam", "-name", "prime256v1", "-genkey", "-noout",
             "-out", str(ec_key))
    rsa_key, rsa_crt = _make_leaf(d, "rsa_leaf", "/CN=localhost",
                                  ia_key, ia_crt, san="DNS:localhost")
    _, ec_crt = _make_leaf(d, "ec_leaf", "/CN=localhost", ib_key, ib_crt,
                           san="DNS:localhost", key=ec_key)
    garbage = d / "garbage.pem"
    garbage.write_text("this is not a certificate\n")
    empty = d / "empty.pem"
    empty.write_text("")
    # Valid certificates followed by a block that does not decode to DER.
    corrupt = d / "corrupt.pem"
    corrupt.write_bytes(
        _cat(d / "corrupt_base.pem", rsa_crt, ia_crt).read_bytes()
        + b"-----BEGIN CERTIFICATE-----\nAAAA\n"
        b"-----END CERTIFICATE-----\n")
    return {
        "root": root_crt,
        "rsa_crt": rsa_crt, "rsa_key": rsa_key,
        "ec_crt": ec_crt, "ec_key": ec_key,
        "rsa_chain": ia_crt,
        "rsa_fullchain": _cat(d / "rsa_full.pem", rsa_crt, ia_crt),
        "ec_chain": ib_crt,
        "ec_fullchain": _cat(d / "ec_full.pem", ec_crt, ib_crt),
        "rsa_leafonly": _cat(d / "rsa_leafonly.pem", rsa_crt),
        "garbage": garbage,
        "empty": empty,
        "corrupt": corrupt,
        "keyfile": rsa_key,
    }


def _server_cmds(pki, rsa=None, ec=None, ecmd="dsa"):
    """Return SET AUTHENTICATION commands for a server.

    Set rsa or ec to a chain-file key in pki, "" to configure the
    certificate without a chain file, or None to omit the certificate.
    The value "same" uses the fullchain file as both the certificate
    file and the chain file.
    """
    cmds = []
    for kind, chain in (("rsa", rsa), ("ec", ec)):
        if chain is None:
            continue
        slot = "rsa" if kind == "rsa" else ecmd
        crt = pki[f"{kind}_crt"]
        if chain == "same":
            crt = pki[f"{kind}_fullchain"]
            chain = f"{kind}_fullchain"
        cmds.append(f"set authentication ssl {slot}-cert-file {crt}")
        cmds.append(f"set authentication ssl {slot}-key-file "
                    f"{pki[kind + '_key']}")
        if chain:
            cmds.append(f"set authentication ssl {slot}-cert-chain-file "
                        f"{pki[chain]}")
    return ", ".join(cmds)


def _probe_ctx(pki, kind=None):
    """Return a client SSLContext that trusts only the chain root.

    When kind is "rsa" or "ec", restrict the handshake to TLS 1.2 and a
    cipher suite for that key type.  The server must then present the
    matching certificate.
    """
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname = False
    ctx.load_verify_locations(pki["root"])
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    if kind:
        ctx.maximum_version = ssl.TLSVersion.TLSv1_2
        ctx.set_ciphers("ECDHE-RSA-AES128-GCM-SHA256" if kind == "rsa"
                        else "ECDHE-ECDSA-AES128-GCM-SHA256")
    return ctx


class _StartTlsProbe(TelnetTlsClient):
    """START_TLS client that verifies the server against ctx."""

    def __init__(self, port, ctx, users):
        self.sock = socket.create_connection(("127.0.0.1", port),
                                             timeout=scaled(15))
        self.ctx = ctx
        self.users = users
        self.data = b""
        self.buf = b""
        self.tls = False


def _starttls_verifies(port, ctx, users=()):
    """Run START_TLS against port and return the verification result.

    Return True when the handshake completes and the server chain
    verifies.  Return the error text when the handshake fails or the
    server closes the connection.  Return None when the server does not
    start TLS.
    """
    probe = _StartTlsProbe(port, ctx, list(users))
    try:
        return True if probe.wait_tls(timeout=15) else None
    except OSError as e:
        return str(e)
    finally:
        probe.sock.close()


def _raw_verifies(port, ctx):
    """Run a direct TLS handshake on port.

    Return True on success, or the SSL error text on failure.
    """
    with socket.create_connection(("127.0.0.1", port),
                                  timeout=scaled(15)) as sock:
        try:
            with ctx.wrap_socket(sock):
                return True
        except ssl.SSLError as e:
            return str(e)


def _telnet_server(server_dir, wermit_tcp_loopback, cmds, extra=""):
    """Start a Telnet server configured with cmds and optional extra."""
    setup = f"{cmds}, {TELNET_REFUSE_KERMIT_CLAUSE}"
    if extra:
        setup += f", {extra}"
    return wermit_tcp_loopback(server_dir, protocol="telnet",
                               setup_cmds=setup)


# START-TLS tests using a probe that trusts only the root CA.  Valid
# chain files must verify.  With no chain file or a leaf-only chain
# file, verification must fail.

@pytest.mark.parametrize("rsa,ok", [
    ("rsa_chain", True),
    ("rsa_fullchain", True),
    ("same", True),
    ("", False),
    ("rsa_leafonly", False),
], ids=["intermediates", "fullchain", "fullchain-as-cert", "no-chain",
        "leaf-only"])
def test_starttls_sends_rsa_chain(server_dir, wermit_tcp_loopback,
                                  chain_pki, rsa, ok):
    """Verify a START-TLS server sends its RSA-CERT-CHAIN-FILE."""
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             _server_cmds(chain_pki, rsa=rsa))
    got = _starttls_verifies(session.port, _probe_ctx(chain_pki))
    if ok:
        assert got is True, (got, session.server_output())
    else:
        assert isinstance(got, str) and "verify failed" in got, (
            got, session.server_output())


@pytest.mark.parametrize("ec", ["ec_chain", "ec_fullchain", "same"],
                         ids=["intermediates", "fullchain",
                              "fullchain-as-cert"])
def test_starttls_sends_ec_chain_in_dsa_slot(server_dir,
                                             wermit_tcp_loopback,
                                             chain_pki, ec):
    """Verify START-TLS sends DSA-CERT-CHAIN-FILE for an EC certificate.

    ECDSA certificates use the DSA-CERT-FILE and DSA-CERT-CHAIN-FILE
    settings.
    """
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             _server_cmds(chain_pki, ec=ec))
    got = _starttls_verifies(session.port, _probe_ctx(chain_pki))
    assert got is True, (got, session.server_output())


@pytest.mark.parametrize("kind", ["rsa", "ec"])
def test_starttls_sends_matching_chain_for_each_key(server_dir,
                                                    wermit_tcp_loopback,
                                                    chain_pki, kind):
    """Verify START-TLS sends the matching chain for each key type.

    The server loads an RSA certificate and an EC certificate signed by
    different intermediates.  The probe selects one key type and
    requires the matching intermediate certificate.
    """
    session = _telnet_server(
        server_dir, wermit_tcp_loopback,
        _server_cmds(chain_pki, rsa="rsa_chain", ec="ec_chain"))
    got = _starttls_verifies(session.port, _probe_ctx(chain_pki, kind))
    assert got is True, (got, session.server_output())


@pytest.mark.parametrize("chain", ["garbage", "empty", "corrupt",
                                   "keyfile"])
def test_starttls_bad_chain_file_refuses_tls(server_dir,
                                             wermit_tcp_loopback,
                                             chain_pki, chain):
    """Verify an invalid chain file prevents TLS from starting.

    Each test file contains no certificate or a certificate block that
    fails to parse.  The server refuses TLS instead of sending an
    incomplete chain.
    """
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             _server_cmds(chain_pki, rsa=chain))
    got = _starttls_verifies(session.port, _probe_ctx(chain_pki))
    assert got is not True, (got, session.server_output())


# A wermit client that trusts only the root CA must connect without a
# certificate warning over START-TLS and over Telnet AUTHENTICATION SSL.

@pytest.mark.parametrize("starttls", [True, False],
                         ids=["start-tls", "auth-ssl"])
@pytest.mark.parametrize("kind", ["rsa", "ec"])
def test_wermit_client_verifies_chain(server_dir, wermit_tcp_loopback,
                                      chain_pki, starttls, kind):
    """Verify a wermit client verifies the server chain without warnings."""
    server_extra = "" if starttls else "set telopt /server start-tls refused"
    cmds = _server_cmds(chain_pki,
                        **{kind: f"{kind}_fullchain"})
    session = _telnet_server(server_dir, wermit_tcp_loopback, cmds,
                             server_extra)
    client_setup = (
        "set authentication ssl verbose on, "
        f"set authentication ssl verify-file {chain_pki['root']}, "
        f"{TELNET_REFUSE_KERMIT_CLAUSE}")
    if not starttls:
        client_setup += ", set telopt start-tls refused"
    result = session.run_client("remote pwd", protocol="telnet",
                                setup_cmds=client_setup)
    assert "unable to get local issuer" not in result.stdout, result.stdout
    assert "unable to verify the first" not in result.stdout, result.stdout
    assert_ok(result)
    assert str(server_dir) in result.stdout, result.stdout


# /SSL and /TLS servers load certificates into the SSL_CTX in
# ssl_tn_init().  A chain file of intermediates alone must not replace
# the server certificate.

@pytest.mark.parametrize("form", ["chain", "fullchain"],
                         ids=["intermediates", "fullchain"])
@pytest.mark.parametrize("protocol", ["ssl", "tls"])
@pytest.mark.parametrize("kind", ["rsa", "ec"])
def test_raw_server_sends_chain(server_dir, wermit_tcp_loopback, chain_pki,
                                protocol, kind, form):
    """Verify an /SSL or /TLS server sends its chain file."""
    session = wermit_tcp_loopback(
        server_dir, protocol=protocol,
        setup_cmds=_server_cmds(chain_pki, **{kind: f"{kind}_{form}"}))
    got = _raw_verifies(session.port, _probe_ctx(chain_pki))
    assert got is True, (got, session.server_output())


def test_raw_server_sends_matching_chain_for_each_key(server_dir,
                                                      wermit_tcp_loopback,
                                                      chain_pki):
    """Verify a /TLS server pairs each certificate with its chain.

    The probe forces an RSA key.  The server loads the EC certificate
    and its chain after the RSA certificate and its chain.
    """
    session = wermit_tcp_loopback(
        server_dir, protocol="tls",
        setup_cmds=_server_cmds(chain_pki, rsa="rsa_chain",
                                ec="ec_chain"))
    got = _raw_verifies(session.port, _probe_ctx(chain_pki, "rsa"))
    assert got is True, (got, session.server_output())


def test_iksd_starttls_sends_ec_chain(wermit_path, fakeshadow, tmp_path,
                                      chain_pki):
    """Verify IKSD sends DSA-CERT-CHAIN-FILE over START-TLS.

    The configuration loads an ECDSA certificate and fullchain file in
    the DSA slot and refuses the Telnet AUTHENTICATION option.
    """
    init = tmp_path / "iksd.ini"
    init.write_text(
        _server_cmds(chain_pki, ec="ec_fullchain").replace(", ", "\n")
        + "\nset telopt authentication refused\n")
    user = getpass.getuser()

    def client(port):
        return _starttls_verifies(port, _probe_ctx(chain_pki), [user])

    got = _iksd_session(wermit_path, fakeshadow, tmp_path, "",
                        initfile=init, client=client)
    assert got is True, got
