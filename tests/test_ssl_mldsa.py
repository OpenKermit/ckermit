"""Tests for ML-DSA certificates.

ML-DSA certificates need OpenSSL 3.5 or later and TLS 1.3.  The tests
skip when wermit or the openssl CLI lacks ML-DSA.  They cover each
ML-DSA parameter set over each server path, chains that mix ML-DSA and
RSA, client certificate login, and CRLs signed with ML-DSA.
"""

import shutil
import ssl
import subprocess

import pytest

from conftest import _openssl, assert_ok, scaled
from test_iksd_login import _iksd_session, fakeshadow  # noqa: F401
from test_iksd_login import _tls_login
from test_ssl_cert_chain import _StartTlsProbe, _telnet_server
from test_ssl_certificate import _wermit_library, _cli_has_mldsa
from test_ssl_certificate import _show, _cert_lines

pytestmark = pytest.mark.skipif(
    shutil.which("openssl") is None,
    reason="openssl CLI not found on PATH"
)

SIZES = ["ML-DSA-44", "ML-DSA-65", "ML-DSA-87"]


@pytest.fixture(scope="module")
def mldsa_pki(tmp_path_factory, wermit_path, wermit_ssl_available):
    """Create ML-DSA and RSA test PKIs.

    pq: ML-DSA-87 root, ML-DSA-65 intermediate.  Leaves of each ML-DSA
    size, an RSA leaf, and an ML-DSA-65 client certificate
    (CN=test-client) under the intermediate.
    rsa: RSA root, RSA intermediate, ML-DSA-65 leaf.
    Each server leaf has CN localhost.  "<name>_full" holds the leaf and
    its intermediate.
    """
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")
    name, version = _wermit_library(wermit_path)
    if not (name == "OpenSSL" and version >= (3, 5) and _cli_has_mldsa()):
        pytest.skip("wermit or the openssl CLI lacks ML-DSA")
    d = tmp_path_factory.mktemp("mldsa_pki")
    pki = {"dir": d}

    def key(n, alg):
        path = d / f"{n}.key"
        args = ["genpkey", "-algorithm", alg, "-out", str(path)]
        if alg == "RSA":
            args += ["-pkeyopt", "rsa_keygen_bits:2048"]
        _openssl(*args)
        return path

    def ca(n, alg, subj, signer=None):
        k = key(n, alg)
        crt = d / f"{n}.crt"
        ext = d / f"{n}_ext.cnf"
        ext.write_text("basicConstraints=critical,CA:TRUE\n"
                       "keyUsage=critical,keyCertSign,cRLSign\n"
                       "subjectKeyIdentifier=hash\n")
        if signer is None:
            _openssl("req", "-x509", "-new", "-key", str(k), "-out",
                     str(crt),
                     "-days", "2", "-subj", subj,
                     "-addext", "basicConstraints=critical,CA:TRUE",
                     "-addext", "keyUsage=critical,keyCertSign,cRLSign")
        else:
            csr = d / f"{n}.csr"
            _openssl("req", "-new", "-key", str(k), "-out", str(csr),
                     "-subj", subj)
            _openssl("x509", "-req", "-in", str(csr), "-CA",
                     str(signer[1]), "-CAkey", str(signer[0]),
                     "-CAcreateserial", "-CAserial", str(d / f"{n}.srl"),
                     "-out", str(crt), "-days", "2", "-extfile", str(ext))
        return k, crt

    def leaf(n, alg, subj, signer, san=True):
        k = key(n, alg)
        csr = d / f"{n}.csr"
        crt = d / f"{n}.crt"
        ext = d / f"{n}_ext.cnf"
        ext.write_text("basicConstraints=CA:FALSE\n"
                       + ("subjectAltName=DNS:localhost\n" if san else ""))
        _openssl("req", "-new", "-key", str(k), "-out", str(csr),
                 "-subj", subj)
        _openssl("x509", "-req", "-in", str(csr), "-CA", str(signer[1]),
                 "-CAkey", str(signer[0]), "-CAcreateserial",
                 "-CAserial", str(d / f"{n}.srl"), "-out", str(crt),
                 "-days", "2", "-extfile", str(ext))
        full = d / f"{n}_full.pem"
        full.write_bytes(crt.read_bytes() + signer[1].read_bytes())
        pki[f"{n}_key"], pki[f"{n}_crt"], pki[f"{n}_full"] = k, crt, full

    pq_root = ca("pq_root", "ML-DSA-87", "/CN=PQ Test Root")
    pq_inter = ca("pq_inter", "ML-DSA-65", "/CN=PQ Test Intermediate",
                  pq_root)
    pki["pq_root"], pki["pq_inter"] = pq_root[1], pq_inter
    for size in SIZES:
        leaf(size, size, f"/CN=localhost/O={size}", pq_inter)
    leaf("pq_rsa", "RSA", "/CN=localhost/O=pq_rsa", pq_inter)
    leaf("pq_client", "ML-DSA-65", "/CN=test-client", pq_inter, san=False)
    rsa_root = ca("rsa_root", "RSA", "/CN=RSA Test Root")
    rsa_inter = ca("rsa_inter", "RSA", "/CN=RSA Test Intermediate",
                   rsa_root)
    pki["rsa_root"] = rsa_root[1]
    leaf("rsa_mldsa", "ML-DSA-65", "/CN=localhost/O=rsa_mldsa", rsa_inter)
    return pki


def _cert_cmds(crt, key, family="tls"):
    """Return a CERTIFICATE command for one certificate file and key."""
    return f"set authentication {family} certificate {crt} {key}"


def _s_client(port, root, extra=()):
    """Run openssl s_client against port and return its output."""
    args = ["openssl", "s_client", "-connect", f"127.0.0.1:{port}",
            "-CAfile", str(root), "-servername", "localhost",
            *extra]
    result = subprocess.run(args, input=b"", capture_output=True,
                            timeout=scaled(20))
    return (result.stdout + result.stderr).decode(errors="replace")


def _verified(out):
    """Return True when s_client completed and verified the chain."""
    return ("Verify return code: 0 (ok)" in out
            and "Cipher is (NONE)" not in out)


def _probe_ctx(root):
    """Return a client SSLContext that trusts only root."""
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname = False
    ctx.load_verify_locations(root)
    return ctx


def _starttls(port, ctx, users=()):
    """Run START_TLS against port and return True or an error string."""
    probe = _StartTlsProbe(port, ctx, list(users))
    try:
        return True if probe.wait_tls(timeout=15) else None
    except OSError as e:
        return str(e)
    finally:
        probe.sock.close()


# Each ML-DSA size over each server path.

@pytest.mark.parametrize("size", SIZES)
@pytest.mark.parametrize("protocol", ["ssl", "tls"])
def test_raw_server(server_dir, wermit_tcp_loopback, mldsa_pki, size,
                    protocol):
    """A raw server sends an ML-DSA certificate and chain that verify."""
    session = wermit_tcp_loopback(
        server_dir, protocol=protocol,
        setup_cmds=_cert_cmds(mldsa_pki[f"{size}_full"],
                              mldsa_pki[f"{size}_key"]))
    out = _s_client(session.port, mldsa_pki["pq_root"])
    assert _verified(out), (out, session.server_output())
    assert f"Peer signature type: {size.replace('-', '').lower()}" in out


@pytest.mark.parametrize("size", SIZES)
def test_starttls_server(server_dir, wermit_tcp_loopback, mldsa_pki, size):
    """A START-TLS server sends an ML-DSA certificate that verifies."""
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             _cert_cmds(mldsa_pki[f"{size}_full"],
                                        mldsa_pki[f"{size}_key"]))
    got = _starttls(session.port, _probe_ctx(mldsa_pki["pq_root"]))
    assert got is True, (got, session.server_output())


@pytest.mark.parametrize("size", SIZES)
def test_iksd_server(wermit_path, fakeshadow, tmp_path,  # noqa: F811
                     mldsa_pki, size):
    """IKSD sends an ML-DSA certificate over START-TLS."""
    import getpass
    init = tmp_path / "iksd.ini"
    init.write_text(_cert_cmds(mldsa_pki[f"{size}_full"],
                               mldsa_pki[f"{size}_key"]) + "\n"
                    "set telopt authentication refused\n")
    ctx = _probe_ctx(mldsa_pki["pq_root"])
    user = getpass.getuser()
    got = _iksd_session(wermit_path, fakeshadow, tmp_path, "",
                        initfile=init,
                        client=lambda port: _starttls(port, ctx, [user]))
    assert got is True, got


@pytest.mark.parametrize("size", SIZES)
def test_wermit_client(server_dir, wermit_tcp_loopback, mldsa_pki, size):
    """A wermit client verifies an ML-DSA chain and reports its names.

    \\v(x509_subject) and \\v(x509_issuer) give the server certificate
    names.
    """
    session = wermit_tcp_loopback(
        server_dir, protocol="tls",
        setup_cmds=_cert_cmds(mldsa_pki[f"{size}_full"],
                              mldsa_pki[f"{size}_key"]))
    result = session.run_client(
        "echo SUBJ=\\v(x509_subject), echo ISS=\\v(x509_issuer), "
        "remote pwd", protocol="tls",
        setup_cmds=(
            "set authentication tls verbose on, "
            f"set authentication tls verify-file {mldsa_pki['pq_root']}"))
    session.wait_for_server_exit()
    assert_ok(result)
    assert "[TLS - OK]" in result.stdout, result.stdout
    assert "Warning" not in result.stdout, result.stdout
    assert f"O={size}" in result.stdout.split("SUBJ=")[1].splitlines()[0]
    assert "PQ Test Intermediate" in \
        result.stdout.split("ISS=")[1].splitlines()[0]
    assert str(server_dir) in result.stdout, result.stdout


def test_show_key_types(run_wermit, mldsa_pki):
    """SHOW AUTHENTICATION names the key type of each ML-DSA size."""
    cmds = ", ".join(_cert_cmds(mldsa_pki[f"{size}_crt"],
                                mldsa_pki[f"{size}_key"])
                     for size in SIZES)
    result = _show(run_wermit, cmds)
    want = [f" Certificate {i + 1}: {mldsa_pki[f'{size}_crt']} ({size})"
            for i, size in enumerate(SIZES)]
    got = [line for line in _cert_lines(result.stdout)
           if line.startswith(" Certificate ")]
    assert got == want, result.stdout


def test_wermit_client_debug(server_dir, wermit_tcp_loopback, mldsa_pki):
    """An ML-DSA connection with TLS DEBUG enabled completes the transfer."""
    size = "ML-DSA-87"
    session = wermit_tcp_loopback(
        server_dir, protocol="tls",
        setup_cmds=_cert_cmds(mldsa_pki[f"{size}_full"],
                              mldsa_pki[f"{size}_key"]))
    result = session.run_client(
        "remote pwd", protocol="tls",
        setup_cmds=(
            "set authentication tls verbose on, "
            "set authentication tls debug on, "
            f"set authentication tls verify-file {mldsa_pki['pq_root']}"))
    session.wait_for_server_exit()
    assert_ok(result)
    assert "client_verify_callback:depth=0 ok=1" in result.stdout, \
        result.stdout
    assert str(server_dir) in result.stdout, result.stdout


# Chains that mix ML-DSA and RSA.

@pytest.mark.parametrize("name,root", [
    ("pq_rsa", "pq_root"), ("rsa_mldsa", "rsa_root"),
], ids=["mldsa-ca-rsa-leaf", "rsa-ca-mldsa-leaf"])
def test_mixed_chain(server_dir, wermit_tcp_loopback, mldsa_pki, name,
                     root):
    """A chain with ML-DSA and RSA certificates verifies."""
    session = wermit_tcp_loopback(
        server_dir, protocol="tls",
        setup_cmds=_cert_cmds(mldsa_pki[f"{name}_full"],
                              mldsa_pki[f"{name}_key"]))
    result = session.run_client(
        "remote pwd", protocol="tls",
        setup_cmds=(
            "set authentication tls verbose on, "
            f"set authentication tls verify-file {mldsa_pki[root]}"))
    session.wait_for_server_exit()
    assert_ok(result)
    assert "[TLS - OK]" in result.stdout, result.stdout
    assert "Warning" not in result.stdout, result.stdout


# Client certificate login.

def test_iksd_mldsa_client_certificate_login(wermit_path, fakeshadow,
                                             tmp_path, ssl_pki, mldsa_pki):
    """An ML-DSA client certificate in ~/.tlslogin logs the user in.

    The IKSD trusts the ML-DSA root for client certificates and the RSA
    test CA for its server certificate.
    """
    both = tmp_path / "cas.pem"
    both.write_bytes(open(ssl_pki["ca_crt"], "rb").read()
                     + mldsa_pki["pq_root"].read_bytes())
    pki = dict(ssl_pki, ca_crt=str(both),
               client_crt=str(mldsa_pki["pq_client_full"]),
               client_key=str(mldsa_pki["pq_client_key"]))
    result = _tls_login(wermit_path, fakeshadow, tmp_path, pki,
                        mldsa_pki["pq_client_crt"])
    assert "LOGGEDIN" in result.stdout, result.stdout
    assert "Password" not in result.stdout, result.stdout


# CRLs signed with ML-DSA.

def _crl(mldsa_pki, tmp_path, revoke=None):
    """Return a CRL from the ML-DSA intermediate.

    revoke names a certificate to revoke.  Without revoke, the CRL is
    empty.
    """
    d = tmp_path / "ca"
    d.mkdir(exist_ok=True)
    (d / "index.txt").write_text("")
    (d / "crlnumber").write_text("01\n")
    key, crt = mldsa_pki["pq_inter"]
    cnf = d / "ca.cnf"
    cnf.write_text(
        "[ca]\ndefault_ca = c\n[c]\n"
        f"database = {d}/index.txt\ncrlnumber = {d}/crlnumber\n"
        f"certificate = {crt}\nprivate_key = {key}\n"
        "default_crl_days = 30\ndefault_md = default\n")
    if revoke:
        _openssl("ca", "-config", str(cnf), "-revoke", str(revoke))
    out = tmp_path / "pq.crl"
    _openssl("ca", "-config", str(cnf), "-gencrl", "-out", str(out))
    return out


def _crl_hash(path):
    """Return the CRL issuer hash for a CRL directory entry."""
    return subprocess.run(["openssl", "crl", "-hash", "-noout", "-in",
                           str(path)], capture_output=True, text=True,
                          check=True).stdout.strip()


@pytest.mark.parametrize("where", ["file", "dir"])
@pytest.mark.parametrize("revoked", [False, True])
def test_mldsa_crl(server_dir, wermit_tcp_loopback, mldsa_pki, tmp_path,
                   where, revoked):
    """A CRL signed with ML-DSA verifies and revokes.

    The client checks the server certificate against a CRL from the
    ML-DSA-65 intermediate in CRL-FILE or CRL-DIR.  With VERIFY
    FAIL-IF-NO-PEER-CERT, a revoked certificate ends the connection.
    """
    size = "ML-DSA-65"
    crl = _crl(mldsa_pki, tmp_path,
               mldsa_pki[f"{size}_crt"] if revoked else None)
    if where == "file":
        crl_cmd = f"set authentication tls crl-file {crl}"
    else:
        crldir = tmp_path / "crls"
        crldir.mkdir()
        shutil.copy(crl, crldir / f"{_crl_hash(crl)}.r0")
        crl_cmd = f"set authentication tls crl-dir {crldir}"
    session = wermit_tcp_loopback(
        server_dir, protocol="tls",
        setup_cmds=_cert_cmds(mldsa_pki[f"{size}_full"],
                              mldsa_pki[f"{size}_key"]))
    result = session.run_client(
        "remote pwd", protocol="tls",
        setup_cmds=(
            "set authentication tls verbose on, "
            f"set authentication tls verify-file {mldsa_pki['pq_root']}, "
            "set authentication tls verify fail-if-no-peer-cert, "
            f"{crl_cmd}"))
    session.wait_for_server_exit()
    assert "Invalid signature on CRL" not in result.stdout + result.stderr
    if revoked:
        assert str(server_dir) not in result.stdout, result.stdout
        assert "Error: certificate revoked" in result.stdout, result.stdout
    else:
        assert_ok(result)
        assert str(server_dir) in result.stdout, result.stdout
