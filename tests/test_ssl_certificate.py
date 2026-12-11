"""Tests for SET AUTHENTICATION { SSL, TLS } CERTIFICATE.

CERTIFICATE adds a certificate and its private key to a list.  The
certificate file may contain the certificate chain after the leaf
certificate.  OpenSSL places each certificate in the slot for its key
type.  A server can offer RSA, ECDSA, and ML-DSA certificates together.
The client's signature algorithms select the certificate.
"""

import functools
import re
import shutil
import subprocess

import pytest

from conftest import (
    _make_leaf, _openssl, assert_ok, scaled, TELNET_REFUSE_KERMIT_CLAUSE,
)
from test_ssl_cert_chain import (
    _cat, _make_intermediate, _probe_ctx, _starttls_verifies,
    _telnet_server,
)
from test_iksd_login import _iksd_session, fakeshadow  # noqa: F401

pytestmark = pytest.mark.skipif(
    shutil.which("openssl") is None,
    reason="openssl CLI not found on PATH"
)

MAX_CERTS = 8


@pytest.fixture(autouse=True)
def _require_ssl(wermit_ssl_available):
    """Skip each test when wermit has no SSL/TLS support."""
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")


def _wermit_library(wermit_path):
    """Return (name, (major, minor)) for wermit's SSL library."""
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-C",
         "set command more-prompting off, show authentication, exit"],
        capture_output=True, text=True, timeout=scaled(10),
        stdin=subprocess.DEVNULL)
    m = re.search(r"SSL/TLS \((\S+) (\d+)\.(\d+)", result.stdout)
    if not m:
        return None, (0, 0)
    return m.group(1), (int(m.group(2)), int(m.group(3)))


def _cli_has_mldsa():
    """Return True when the openssl CLI lists ML-DSA-65."""
    result = subprocess.run(["openssl", "list", "-signature-algorithms"],
                            capture_output=True, text=True,
                            stdin=subprocess.DEVNULL, timeout=scaled(10))
    return "ML-DSA-65" in result.stdout


@pytest.fixture(scope="module")
def mldsa_ok(wermit_path, wermit_ssl_available):
    """Return True when wermit and the openssl CLI support ML-DSA.

    ML-DSA requires OpenSSL 3.5 or later.  LibreSSL lacks ML-DSA
    support.
    """
    if not wermit_ssl_available:
        return False
    name, version = _wermit_library(wermit_path)
    return name == "OpenSSL" and version >= (3, 5) and _cli_has_mldsa()


def _new_key(d, name, algorithm, *opts):
    """Generate a private key with openssl genpkey and return its path."""
    path = d / f"{name}.key"
    args = ["genpkey", "-algorithm", algorithm, "-out", str(path)]
    for opt in opts:
        args += ["-pkeyopt", opt]
    _openssl(*args)
    return path


@pytest.fixture(scope="module")
def cert_pki(tmp_path_factory, wermit_ssl_available, mldsa_ok):
    """Create a root CA, three intermediates, and leaves of each type.

    Leaf  Key            Intermediate
    rsa   RSA 2048       A
    rsa2  RSA 2048       B
    ec    ECDSA P-384    B
    mldsa ML-DSA-65      C (only when mldsa_ok)
    cli   RSA 2048       A (client certificate, CN=cert-client)

    Each server leaf has CN localhost and O set to the leaf name.
    Return a dictionary of paths.  For each leaf, "<name>_full"
    contains the leaf and its intermediate.  "<name>_leaf" contains
    only the leaf.
    """
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")
    d = tmp_path_factory.mktemp("cert_pki")
    root_key = _new_key(d, "root", "RSA", "rsa_keygen_bits:2048")
    root_crt = d / "root.crt"
    _openssl("req", "-x509", "-new", "-key", str(root_key), "-out",
             str(root_crt),
             "-days", "2", "-subj", "/CN=Certificate Test Root",
             "-addext", "basicConstraints=critical,CA:TRUE",
             "-addext", "keyUsage=critical,keyCertSign,cRLSign")
    inter = {}
    for name in ("A", "B", "C"):
        inter[name] = _make_intermediate(
            d, f"inter_{name}", f"/CN=Certificate Test Intermediate {name}",
            root_key, root_crt)
    leaves = [("rsa", None, "A"), ("rsa2", None, "B"),
              ("ec", _new_key(d, "ec", "EC", "ec_paramgen_curve:P-384"),
               "B")]
    if mldsa_ok:
        leaves.append(("mldsa", _new_key(d, "mldsa", "ML-DSA-65"), "C"))
    pki = {"root": root_crt, "dir": d}
    for name, key, via in leaves:
        ikey, icrt = inter[via]
        key, crt = _make_leaf(d, f"{name}_leaf", f"/CN=localhost/O={name}",
                              ikey, icrt, san="DNS:localhost", key=key)
        pki[f"{name}_crt"] = crt
        pki[f"{name}_key"] = key
        pki[f"{name}_inter"] = icrt
        pki[f"{name}_full"] = _cat(d / f"{name}_full.pem", crt, icrt)
        pki[f"{name}_leaf"] = _cat(d / f"{name}_leafonly.pem", crt)
    ikey, icrt = inter["A"]
    cli_key, cli_crt = _make_leaf(d, "cli_leaf", "/CN=cert-client", ikey,
                                  icrt)
    pki["cli_key"] = cli_key
    pki["cli_full"] = _cat(d / "cli_full.pem", cli_crt, icrt)
    pki["cli_leaf"] = _cat(d / "cli_leafonly.pem", cli_crt)
    pki["rsa_fullroot"] = _cat(d / "rsa_fullroot.pem", pki["rsa_crt"],
                               pki["rsa_inter"], root_crt)
    # Leaf, private key, then intermediate in one file.
    pki["rsa_combined"] = _cat(d / "rsa_combined.pem", pki["rsa_crt"],
                               pki["rsa_key"], pki["rsa_inter"])
    damaged = d / "rsa_damaged.pem"
    damaged.write_bytes(
        pki["rsa_full"].read_bytes()
        + b"-----BEGIN CERTIFICATE-----\nAAAA\n"
        b"-----END CERTIFICATE-----\n")
    pki["rsa_damaged"] = damaged
    empty = d / "empty.pem"
    empty.write_text("")
    pki["empty"] = empty
    garbage = d / "garbage.pem"
    garbage.write_text("this is not a certificate\n")
    pki["garbage"] = garbage
    return pki


def _cert_cmd(crt, key=None, family="tls"):
    """Return a SET AUTHENTICATION CERTIFICATE command."""
    cmd = f"set authentication {family} certificate {crt}"
    if key:
        cmd += f" {key}"
    return cmd


def _entry_cmds(pki, *names, family="tls"):
    """Return CERTIFICATE commands with chains for the named leaves."""
    return ", ".join(_cert_cmd(pki[f"{n}_full"], pki[f"{n}_key"], family)
                     for n in names)


@functools.lru_cache(maxsize=None)
def _cli_has_sigalgs():
    """Return True when openssl s_client accepts -sigalgs."""
    result = subprocess.run(["openssl", "s_client", "-help"],
                            capture_output=True, text=True,
                            stdin=subprocess.DEVNULL, timeout=scaled(10))
    return "-sigalgs" in result.stdout + result.stderr


def _s_client(port, pki, sigalgs=None, tls12=False):
    """Run openssl s_client against port and parse the result.

    Return a dictionary with these keys: "verified" is True when the
    chain verifies against the root CA alone.  "handshake" is True when
    the TLS handshake completes.  "sent" lists the certificate subjects
    sent by the server in order.  "sig" is the peer signature type.
    "out" contains the combined stdout and stderr output.  Skip the
    test when sigalgs is given and the CLI lacks -sigalgs (LibreSSL).
    """
    if sigalgs and not _cli_has_sigalgs():
        pytest.skip("the openssl CLI lacks s_client -sigalgs")
    args = ["openssl", "s_client", "-connect", f"127.0.0.1:{port}",
            "-CAfile", str(pki["root"]), "-servername", "localhost",
            "-showcerts"]
    if sigalgs:
        args += ["-sigalgs", sigalgs]
    if tls12:
        args += ["-tls1_2"]
    result = subprocess.run(args, input=b"", capture_output=True,
                            timeout=scaled(20))
    out = (result.stdout + result.stderr).decode(errors="replace")
    code = re.search(r"Verify return code: (\d+)", out)
    sig = re.search(r"Peer signature type: (\S+)", out)
    return {
        "verified": bool(code) and code.group(1) == "0"
        and "Cipher is (NONE)" not in out,
        "handshake": "Cipher is (NONE)" not in out
        and re.search(r"Cipher is \S+", out) is not None,
        "sent": re.findall(r"^\s*\d+ s:(.*)$", out, re.M),
        "sig": sig.group(1) if sig else None,
        "out": out,
    }


def _serve(wermit_tcp_loopback, server_dir, cmds, protocol="tls"):
    """Start a raw /SSL or /TLS server with cmds."""
    return wermit_tcp_loopback(server_dir, protocol=protocol,
                               setup_cmds=cmds)


def _show(run_wermit, cmds):
    """Run cmds, then SHOW AUTHENTICATION.  Return the result."""
    return run_wermit(f"set command more-prompting off, {cmds}, "
                      "show authentication, exit")


def _cert_lines(stdout):
    """Return the CERTIFICATE lines of SHOW AUTHENTICATION output."""
    return [line for line in stdout.splitlines()
            if line.startswith((" Certificate", "   Key file:"))]


# Command parsing and SHOW AUTHENTICATION tests.  These open no
# network connection.

def test_show_no_certificates(run_wermit):
    """SHOW AUTHENTICATION reports no CERTIFICATE entries by default."""
    result = run_wermit("set command more-prompting off, "
                        "show authentication, exit")
    assert_ok(result)
    assert _cert_lines(result.stdout) == [" Certificates: (none)"]


@pytest.mark.parametrize("family", ["ssl", "tls"])
def test_show_lists_entries_in_order(run_wermit, cert_pki, family):
    """Entries appear in order with key type and key file.

    SSL and TLS share one list.  An entry with no key file shows that
    the key comes from the certificate file.
    """
    result = _show(run_wermit, ", ".join([
        _cert_cmd(cert_pki["rsa_full"], cert_pki["rsa_key"], family),
        _cert_cmd(cert_pki["rsa_combined"], family="tls"),
        _cert_cmd(cert_pki["ec_full"], cert_pki["ec_key"], "ssl"),
    ]))
    assert_ok(result)
    assert _cert_lines(result.stdout) == [
        f" Certificate 1: {cert_pki['rsa_full']} (RSA)",
        f"   Key file: {cert_pki['rsa_key']}",
        f" Certificate 2: {cert_pki['rsa_combined']} (RSA)",
        "   Key file: (certificate file)",
        f" Certificate 3: {cert_pki['ec_full']} (EC)",
        f"   Key file: {cert_pki['ec_key']}",
    ]


def test_show_mldsa_key_type(run_wermit, cert_pki, mldsa_ok):
    """SHOW AUTHENTICATION reports the ML-DSA key type."""
    if not mldsa_ok:
        pytest.skip("wermit or the openssl CLI lacks ML-DSA")
    result = _show(run_wermit, _entry_cmds(cert_pki, "mldsa"))
    assert_ok(result)
    assert (f" Certificate 1: {cert_pki['mldsa_full']} (ML-DSA-65)"
            in result.stdout)


@pytest.mark.parametrize("name", ["empty", "garbage", "rsa_key"])
def test_show_file_without_certificate(run_wermit, cert_pki, name):
    """SET accepts a file that contains no certificate.

    SHOW AUTHENTICATION marks the entry as having no certificate.
    Loading the file fails at connection time.
    """
    result = _show(run_wermit, _cert_cmd(cert_pki[name]))
    assert_ok(result)
    assert (f" Certificate 1: {cert_pki[name]} (no certificate)"
            in result.stdout)


def test_limit_and_clear(run_wermit, cert_pki, tmp_path):
    """The list holds MAX_CERTS entries.  Adding another entry fails.

    An empty CERTIFICATE command clears the list.  Clearing an empty
    list succeeds.
    """
    add = _cert_cmd(cert_pki["rsa_full"], cert_pki["rsa_key"])
    lines = [add] * MAX_CERTS + [
        add, "if fail echo REFUSED",
        "show authentication",
        "echo CLEARING",
        "set authentication tls certificate", "if fail echo CLEAR-FAILED",
        "show authentication",
        "echo RE-ADDING",
        "set authentication tls certificate", "if fail echo CLEAR2-FAILED",
        add, "show authentication",
    ]
    result = run_wermit("set command more-prompting off, take "
                        f"{_take_file(tmp_path, lines)}, exit")
    out = result.stdout
    assert "REFUSED" in out, out
    assert f"?At most {MAX_CERTS} certificates" in out, out
    assert "CLEAR-FAILED" not in out and "CLEAR2-FAILED" not in out, out
    full, rest = out.split("CLEARING", 1)
    cleared, readded = rest.split("RE-ADDING", 1)
    assert len([x for x in _cert_lines(full)
                if x.startswith(" Certificate ")]) == MAX_CERTS, full
    assert _cert_lines(cleared) == [" Certificates: (none)"], cleared
    assert _cert_lines(readded) == [
        f" Certificate 1: {cert_pki['rsa_full']} (RSA)",
        f"   Key file: {cert_pki['rsa_key']}",
    ], readded


@pytest.mark.parametrize("abbrev,status", [("c", "AMBIGUOUS"),
                                           ("ce", "FILE"),
                                           ("cer", "FILE"),
                                           ("cert", "FILE"),
                                           ("certi", "FILE"),
                                           ("certificate", "FILE"),
                                           ("certs", "OK"),
                                           ("certs-ok", "OK")])
def test_keyword_abbreviations(run_wermit, abbrev, status):
    """CE through CERTI select CERTIFICATE.  CERTS selects CERTS-OK.

    C also matches CIPHER-LIST and the CRL keywords.  CERTS-OK is hidden,
    so CE, CER, and CERT select CERTIFICATE.  Each command gets the
    argument ON.
    CERTIFICATE reads ON as a file name.  CERTS-OK reads ON as a value.
    """
    result = run_wermit("set command more-prompting off, "
                        f"set authentication ssl {abbrev} on, "
                        "echo STATUS=\\v(status), exit")
    if status == "OK":
        assert "STATUS=0" in result.stdout, result.stdout
    elif status == "FILE":
        assert "?No files match" in result.stdout, result.stdout
    else:
        assert "?Ambiguous" in result.stdout, result.stdout


@pytest.mark.parametrize("which", ["cert", "key"])
def test_missing_files_rejected(run_wermit, cert_pki, tmp_path, which):
    """A missing certificate or key file fails and adds no entry.

    A parse error ends a -C command string.  SHOW AUTHENTICATION runs
    in a TAKE file to verify no entry was added.
    """
    missing = tmp_path / "missing.pem"
    cmd = (_cert_cmd(missing) if which == "cert"
           else _cert_cmd(cert_pki["rsa_full"], missing))
    result = run_wermit(f"set command more-prompting off, {cmd}, "
                        "echo NOT-REACHED, exit")
    assert "?No files match" in result.stdout, result.stdout
    assert "NOT-REACHED" not in result.stdout, result.stdout
    result = run_wermit(
        "set command more-prompting off, take "
        f"{_take_file(tmp_path, [cmd, 'show authentication'])}, exit")
    assert " Certificates: (none)" in result.stdout, result.stdout


def _take_file(d, lines):
    """Write lines to a TAKE file in d and return its path."""
    path = d / "cmds.ksc"
    path.write_text("\n".join(lines) + "\n")
    return path


@pytest.mark.parametrize("which", ["cert", "key"])
def test_wildcard_rejected(run_wermit, cert_pki, tmp_path, which):
    """A wildcard certificate or key file name fails and adds no entry."""
    pattern = str(cert_pki["dir"] / "*_full.pem")
    cmd = (_cert_cmd(pattern) if which == "cert"
           else _cert_cmd(cert_pki["rsa_full"], pattern))
    lines = [cmd, "if fail echo REFUSED", "show authentication"]
    result = run_wermit("set command more-prompting off, take "
                        f"{_take_file(tmp_path, lines)}, exit")
    assert "?Wildcards not allowed" in result.stdout, result.stdout
    assert " Certificates: (none)" in result.stdout, result.stdout


# Raw /SSL and /TLS servers.  These load certificates into the SSL_CTX.

# RSA signature algorithms for TLS 1.3 and for OpenSSL 1.0.2 servers.
RSA_SIGALGS = "rsa_pss_rsae_sha256:rsa_pkcs1_sha256"

# Peer signature types that s_client prints for each key type.  Older
# OpenSSL CLIs, such as 3.0, print a key type instead of the signature
# algorithm.
SIG_TYPES = {
    "rsa": {"rsa_pss_rsae_sha256", "rsa_pkcs1_sha256", "RSA-PSS", "RSA"},
    "ec": {"ecdsa_secp384r1_sha384", "ECDSA"},
    "mldsa": {"mldsa65"},
}


@pytest.mark.parametrize("protocol", ["ssl", "tls"])
def test_entries_select_by_sigalg(server_dir, wermit_tcp_loopback, cert_pki,
                                  mldsa_ok, protocol):
    """RSA, ECDSA, and ML-DSA entries load together.

    A client limited to the signature algorithms of one key type
    receives the matching certificate and its chain.  OpenSSL 1.0.2
    lacks RSA-PSS.  The RSA client offers PKCS#1 as well.
    """
    names = ["rsa", "ec"] + (["mldsa"] if mldsa_ok else [])
    want = {"rsa": RSA_SIGALGS,
            "ec": "ecdsa_secp384r1_sha384",
            "mldsa": "mldsa65"}
    for name in names:
        session = _serve(wermit_tcp_loopback, server_dir,
                         _entry_cmds(cert_pki, *names), protocol)
        got = _s_client(session.port, cert_pki, sigalgs=want[name])
        assert got["verified"], (name, got["out"], session.server_output())
        assert got["sig"] in SIG_TYPES[name], (name, got["out"])
        assert len(got["sent"]) == 2, (name, got["sent"])
        assert f"O = {name}" in got["sent"][0] or \
            f"O={name}" in got["sent"][0], (name, got["sent"])
        inter = {"rsa": "A", "ec": "B", "mldsa": "C"}[name]
        assert f"Intermediate {inter}" in got["sent"][1], got["sent"]


@pytest.mark.parametrize("form,count,verified", [
    ("rsa_leaf", 1, False),
    ("rsa_full", 2, True),
    ("rsa_fullroot", 3, True),
], ids=["leaf-only", "leaf-and-intermediate", "leaf-intermediate-root"])
def test_certificate_file_chain(server_dir, wermit_tcp_loopback, cert_pki,
                                form, count, verified):
    """The server sends each certificate in the certificate file."""
    session = _serve(wermit_tcp_loopback, server_dir,
                     _cert_cmd(cert_pki[form], cert_pki["rsa_key"]))
    got = _s_client(session.port, cert_pki)
    assert got["handshake"], (got["out"], session.server_output())
    assert got["verified"] is verified, got["out"]
    assert len(got["sent"]) == count, got["sent"]


def test_combined_file_without_key_file(server_dir, wermit_tcp_loopback,
                                        cert_pki):
    """A file containing the leaf, key, and chain needs no key file.

    The server does not send the private key block as a chain
    certificate.
    """
    session = _serve(wermit_tcp_loopback, server_dir,
                     _cert_cmd(cert_pki["rsa_combined"]))
    got = _s_client(session.port, cert_pki)
    assert got["verified"], (got["out"], session.server_output())
    assert len(got["sent"]) == 2, got["sent"]


@pytest.mark.parametrize("cert,key", [
    ("rsa_damaged", "rsa_key"),
    ("empty", "rsa_key"),
    ("garbage", "rsa_key"),
    ("rsa_key", "rsa_key"),
    ("rsa_full", "ec_key"),
    ("rsa_full", "rsa_full"),
], ids=["damaged-chain", "empty", "garbage", "key-as-cert", "wrong-key",
        "no-key"])
@pytest.mark.parametrize("protocol", ["ssl", "tls"])
def test_bad_entry_refuses_tls(server_dir, wermit_tcp_loopback, cert_pki,
                               cert, key, protocol):
    """A server with an entry that fails to load refuses TLS."""
    msg = {"rsa_damaged": "Error loading certificate chain",
           "empty": "Error loading certificate from",
           "garbage": "Error loading certificate from",
           "rsa_key": "Error loading certificate from",
           "ec_key": "does not match certificate",
           "rsa_full": "Error loading key from"}[
               key if key != "rsa_key" else cert]
    try:
        session = _serve(wermit_tcp_loopback, server_dir,
                         _cert_cmd(cert_pki[cert], cert_pki[key]),
                         protocol)
    except RuntimeError as e:
        # The server loads certificates before it listens.
        assert msg in str(e), str(e)
        assert "SSL/TLS initialization failed" in str(e), str(e)
        return
    got = _s_client(session.port, cert_pki)
    assert not got["handshake"], (got["out"], session.server_output())


def test_rsa_key_error_reported_with_entry(run_wermit, cert_pki):
    """An RSA-CERT-FILE key error reaches the OpenSSL error output.

    tls_load_certs() skips the CERTIFICATE entries after the error.
    OpenSSL 1.1.1 clears the error queue when loading an entry key.
    """
    result = run_wermit(
        "set command more-prompting off, "
        f"set authentication ssl rsa-cert-file {cert_pki['rsa_crt']}, "
        f"set authentication ssl rsa-key-file {cert_pki['rsa_crt']}, "
        f"{_entry_cmds(cert_pki, 'ec', family='ssl')}, "
        "set host * 0 /ssl, echo H=\\v(status), exit", timeout=30)
    assert "H=1" in result.stdout, result.stdout
    assert "?SSL/TLS initialization failed" in result.stdout, result.stdout
    assert "PEM lib" in result.stdout, result.stdout


def test_entry_with_rsa_cert_file(server_dir, wermit_tcp_loopback, cert_pki):
    """An EC entry and RSA-CERT-FILE with its chain file work together."""
    cmds = ", ".join([
        f"set authentication tls rsa-cert-file {cert_pki['rsa_crt']}",
        f"set authentication tls rsa-key-file {cert_pki['rsa_key']}",
        "set authentication tls rsa-cert-chain-file "
        f"{cert_pki['rsa_inter']}",
        _entry_cmds(cert_pki, "ec"),
    ])
    for sigalg, inter in ((RSA_SIGALGS, "A"),
                          ("ecdsa_secp384r1_sha384", "B")):
        session = _serve(wermit_tcp_loopback, server_dir, cmds)
        got = _s_client(session.port, cert_pki, sigalgs=sigalg)
        assert got["verified"], (sigalg, got["out"],
                                 session.server_output())
        assert len(got["sent"]) == 2, got["sent"]
        assert f"Intermediate {inter}" in got["sent"][1], got["sent"]


@pytest.mark.parametrize("first", ["rsa-cert-file", "certificate"])
def test_same_key_type_replaces(server_dir, wermit_tcp_loopback, cert_pki,
                                first):
    """A later certificate of the same key type replaces the earlier one.

    The server sends only the later certificate and its chain.  The
    server prints a warning.
    """
    if first == "rsa-cert-file":
        cmds = [
            f"set authentication tls rsa-cert-file {cert_pki['rsa_crt']}",
            f"set authentication tls rsa-key-file {cert_pki['rsa_key']}",
            "set authentication tls rsa-cert-chain-file "
            f"{cert_pki['rsa_inter']}",
        ]
    else:
        cmds = [_entry_cmds(cert_pki, "rsa")]
    cmds.append(_entry_cmds(cert_pki, "rsa2"))
    session = _serve(wermit_tcp_loopback, server_dir, ", ".join(cmds))
    got = _s_client(session.port, cert_pki)
    assert got["verified"], (got["out"], session.server_output())
    assert len(got["sent"]) == 2, got["sent"]
    assert "rsa2" in got["sent"][0], got["sent"]
    assert "Intermediate B" in got["sent"][1], got["sent"]
    assert "replaces an earlier RSA certificate" in \
        session.server_output()


def test_different_key_types_no_warning(server_dir, wermit_tcp_loopback,
                                        cert_pki):
    """The server prints no replacement warning for distinct key types."""
    session = _serve(wermit_tcp_loopback, server_dir,
                     _entry_cmds(cert_pki, "rsa", "ec"))
    got = _s_client(session.port, cert_pki)
    assert got["verified"], (got["out"], session.server_output())
    assert "replaces an earlier" not in session.server_output()


# START-TLS and IKSD load certificates into the SSL object.

@pytest.mark.parametrize("kind", ["rsa", "ec"])
def test_starttls_entries(server_dir, wermit_tcp_loopback, cert_pki, kind):
    """A START-TLS server sends the entry and chain for the key type."""
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             _entry_cmds(cert_pki, "rsa", "ec"))
    got = _starttls_verifies(session.port, _probe_ctx(cert_pki, kind))
    assert got is True, (got, session.server_output())


def test_starttls_bad_entry_refuses_tls(server_dir, wermit_tcp_loopback,
                                        cert_pki):
    """A START-TLS server with an entry that fails to load refuses TLS."""
    session = _telnet_server(
        server_dir, wermit_tcp_loopback,
        _cert_cmd(cert_pki["rsa_damaged"], cert_pki["rsa_key"]))
    got = _starttls_verifies(session.port, _probe_ctx(cert_pki))
    assert got is not True, session.server_output()


def test_starttls_mldsa_entry(server_dir, wermit_tcp_loopback, cert_pki,
                              mldsa_ok):
    """A START-TLS server with only an ML-DSA entry verifies."""
    if not mldsa_ok:
        pytest.skip("wermit or the openssl CLI lacks ML-DSA")
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             _entry_cmds(cert_pki, "mldsa"))
    got = _starttls_verifies(session.port, _probe_ctx(cert_pki))
    assert got is True, (got, session.server_output())


def test_iksd_entry(wermit_path, fakeshadow, tmp_path,  # noqa: F811
                    cert_pki):
    """IKSD sends a CERTIFICATE entry and its chain over START-TLS."""
    import getpass
    init = tmp_path / "iksd.ini"
    init.write_text(_entry_cmds(cert_pki, "ec") + "\n"
                    "set telopt authentication refused\n")
    user = getpass.getuser()

    def client(port):
        return _starttls_verifies(port, _probe_ctx(cert_pki), [user])

    got = _iksd_session(wermit_path, fakeshadow, tmp_path, "",
                        initfile=init, client=client)
    assert got is True, got


@pytest.mark.parametrize("starttls", [True, False],
                         ids=["start-tls", "auth-ssl"])
def test_telnet_server_offers_tls_with_entry_only(
        server_dir, wermit_tcp_loopback, cert_pki, starttls):
    """A Telnet server with only CERTIFICATE entries offers TLS.

    A wermit client that trusts only the root CA connects over
    START-TLS or Telnet AUTHENTICATION SSL with no certificate warning.
    """
    server_extra = "" if starttls else "set telopt /server start-tls refused"
    session = _telnet_server(server_dir, wermit_tcp_loopback,
                             _entry_cmds(cert_pki, "rsa"), server_extra)
    client_setup = (
        "set authentication ssl verbose on, "
        f"set authentication ssl verify-file {cert_pki['root']}, "
        f"{TELNET_REFUSE_KERMIT_CLAUSE}")
    if not starttls:
        client_setup += ", set telopt start-tls refused"
    result = session.run_client("remote pwd", protocol="telnet",
                                setup_cmds=client_setup)
    assert_ok(result)
    assert ("[TLS - OK]" if starttls else "[SSL - OK]") in result.stdout, \
        result.stdout
    assert "unable to" not in result.stdout, result.stdout
    assert str(server_dir) in result.stdout, result.stdout


# Client certificates.

@pytest.mark.parametrize("form,ok", [("cli_full", True),
                                     ("cli_leaf", False)],
                         ids=["with-chain", "leaf-only"])
def test_client_entry_sends_chain(server_dir, wermit_tcp_loopback, cert_pki,
                                  form, ok):
    """A client sends the chain from its CERTIFICATE entry.

    The server trusts only the root CA and requires a client
    certificate.
    """
    session = wermit_tcp_loopback(
        server_dir, protocol="tls",
        setup_cmds=", ".join([
            _entry_cmds(cert_pki, "rsa"),
            f"set authentication tls verify-file {cert_pki['root']}",
            "set authentication tls verify fail-if-no-peer-cert",
            "set authentication tls verbose on",
        ]))
    result = session.run_client(
        "remote pwd", protocol="tls",
        setup_cmds=", ".join([
            f"set authentication tls verify-file {cert_pki['root']}",
            _cert_cmd(cert_pki[form], cert_pki["cli_key"]),
        ]))
    session.wait_for_server_exit()
    if ok:
        assert_ok(result)
        assert str(server_dir) in result.stdout
        assert "commonName=cert-client" in session.server_output()
    else:
        assert str(server_dir) not in result.stdout
