"""Tests for the RSA-KEY-FILE and DSA-KEY-FILE defaults.

RSA-CERT-FILE and DSA-CERT-FILE set the matching key file to the
certificate file when no key file is set.  A later certificate file
leaves the key file unchanged.  When the key file fails to load,
tls_load_certs() retries with the certificate file.  DH-KEY-FILE is a
hidden alias for DSA-KEY-FILE.
"""

import os
import re
import shutil
import socket
import ssl

import pytest

from conftest import _openssl, assert_ok, scaled, start_tcp_listener

pytestmark = pytest.mark.skipif(
    shutil.which("openssl") is None,
    reason="openssl CLI not found on PATH"
)

KEY_LABEL = {"rsa": "RSA Key file", "dsa": "DSA Key file"}


@pytest.fixture(autouse=True)
def _require_ssl(wermit_ssl_available):
    """Skip each test when wermit has no SSL/TLS support."""
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")


def _self_signed(d, name, key=None, keyalg="rsa:2048"):
    """Create a self-signed localhost certificate.

    Use the existing key when key is given.  Return (crt, key, combined)
    paths.  combined contains the certificate followed by the key.
    """
    crt = d / f"{name}.crt"
    if key is None:
        key = d / f"{name}.key"
        keyargs = ["-newkey", keyalg, "-nodes", "-keyout", str(key)]
        if keyalg.startswith("ec"):
            keyargs = ["-newkey", "ec", "-pkeyopt",
                       "ec_paramgen_curve:P-256", "-nodes", "-keyout",
                       str(key)]
    else:
        keyargs = ["-new", "-key", str(key)]
    _openssl("req", "-x509", *keyargs, "-out", str(crt), "-days", "2",
             "-subj", f"/CN=localhost/O={name}")
    combined = d / f"{name}.pem"
    combined.write_bytes(crt.read_bytes() + key.read_bytes())
    return crt, key, combined


@pytest.fixture(scope="module")
def key_pki(tmp_path_factory, wermit_ssl_available):
    """Create self-signed RSA and EC certificates.

    For each slot ("rsa" and "dsa"), "a" and "b" have separate keys.
    "a2" renews "a" with the same key.  The "dsa" slot uses EC keys.
    """
    if not wermit_ssl_available:
        pytest.skip("wermit was not built with SSL/TLS support")
    d = tmp_path_factory.mktemp("key_pki")
    pki = {}
    for slot, alg in (("rsa", "rsa:2048"), ("dsa", "ec")):
        for name in ("a", "b"):
            pki[slot, name] = _self_signed(d, f"{slot}_{name}", keyalg=alg)
        pki[slot, "a2"] = _self_signed(d, f"{slot}_a2",
                                       key=pki[slot, "a"][1])
    return pki


def _der(path):
    """Return the DER bytes of the PEM certificate at path."""
    return ssl.PEM_cert_to_DER_cert(path.read_text())


def _served_cert(port):
    """Return the DER certificate that the TLS server on port sends."""
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE
    with socket.create_connection(("127.0.0.1", port),
                                  timeout=scaled(15)) as sock:
        with ctx.wrap_socket(sock) as tls:
            return tls.getpeercert(binary_form=True)


def _key_file(stdout, slot):
    """Return the key file that SHOW AUTHENTICATION reports for slot.

    Accept the DH Key file label for the DSA slot.
    """
    label = "RSA" if slot == "rsa" else "(?:DSA|DH)"
    m = re.search(rf"^ {label} Key file: (.*)$", stdout, re.M)
    assert m, stdout
    return m.group(1)


def _show(run_wermit, cmds):
    """Run cmds and SHOW AUTHENTICATION.  Return stdout."""
    result = run_wermit("set command more-prompting off, "
                        f"{', '.join(cmds)}, show authentication, exit")
    assert_ok(result)
    return result.stdout


def _tls_server(spawn_wermit, tmp_path, cmds, env=None):
    """Start a raw /TLS server with cmds.  Return its port."""
    setup = "".join(f"{c}, " for c in cmds)
    args = ["--unbuffered", "-H", "-Y", "-C",
            "set command more-prompting off, "
            "set tcp reverse-dns-lookup off, "
            f"{setup}set host /server * 0 /tls"]
    port, _proc, log_fh = start_tcp_listener(
        spawn_wermit, args, tmp_path / "server.log", "tls_server",
        env=env)
    log_fh.close()
    return port


def test_show_dsa_key_label(run_wermit, key_pki):
    """SHOW AUTHENTICATION labels DSA-KEY-FILE as "DSA Key file"."""
    _, key, _ = key_pki["dsa", "a"]
    out = _show(run_wermit, [f"set authentication ssl dsa-key-file {key}"])
    assert f" DSA Key file: {key}" in out, out
    assert "DH Key file" not in out, out


@pytest.mark.parametrize("keyword", ["dsa-key-file", "dh-key-file"])
def test_dsa_key_file_keywords(run_wermit, key_pki, keyword):
    """DSA-KEY-FILE and DH-KEY-FILE set the same key file.

    An empty argument clears the setting.
    """
    _, key, _ = key_pki["dsa", "a"]
    out = _show(run_wermit, [f"set authentication ssl {keyword} {key}"])
    assert _key_file(out, "dsa") == str(key)
    out = _show(run_wermit, [f"set authentication ssl {keyword} {key}",
                             f"set authentication ssl {keyword}"])
    assert _key_file(out, "dsa") == "(none)"


@pytest.mark.parametrize("slot", ["rsa", "dsa"])
def test_cert_file_sets_default_key_once(run_wermit, key_pki, slot):
    """The first certificate file becomes the key file.

    A second certificate file leaves the key file unchanged.
    """
    _, _, a = key_pki[slot, "a"]
    _, _, b = key_pki[slot, "b"]
    out = _show(run_wermit, [f"set authentication tls {slot}-cert-file {a}"])
    assert _key_file(out, slot) == str(a)
    out = _show(run_wermit, [f"set authentication tls {slot}-cert-file {a}",
                             f"set authentication tls {slot}-cert-file {b}"])
    assert _key_file(out, slot) == str(a)


@pytest.mark.parametrize("slot", ["rsa", "dsa"])
def test_explicit_key_file_kept(run_wermit, key_pki, slot):
    """A certificate file does not replace a key file already set."""
    _, key, _ = key_pki[slot, "b"]
    _, _, a = key_pki[slot, "a"]
    out = _show(run_wermit, [f"set authentication tls {slot}-key-file {key}",
                             f"set authentication tls {slot}-cert-file {a}"])
    assert _key_file(out, slot) == str(key)


@pytest.mark.parametrize("slot", ["rsa", "dsa"])
def test_second_combined_cert_file_served(spawn_wermit, tmp_path, key_pki,
                                          slot):
    """The server serves a second combined certificate file.

    The key file still names the first certificate file.  Loading the
    key from the first file fails.  Retrying with the second certificate
    file succeeds.
    """
    _, _, a = key_pki[slot, "a"]
    _, _, b = key_pki[slot, "b"]
    port = _tls_server(spawn_wermit, tmp_path,
                       [f"set authentication tls {slot}-cert-file {a}",
                        f"set authentication tls {slot}-cert-file {b}"])
    assert _served_cert(port) == _der(key_pki[slot, "b"][0])


@pytest.mark.parametrize("slot", ["rsa", "dsa"])
def test_renewed_cert_uses_earlier_key(spawn_wermit, tmp_path, key_pki,
                                       slot):
    """A renewed certificate file without a key uses the earlier key.

    The first certificate file contains the certificate and its key.
    The second file contains only a renewed certificate for the same
    key.  The key file still names the first file.  The renewed
    certificate loads with that key.
    """
    _, _, a = key_pki[slot, "a"]
    a2_crt, _, _ = key_pki[slot, "a2"]
    port = _tls_server(spawn_wermit, tmp_path,
                       [f"set authentication tls {slot}-cert-file {a}",
                        f"set authentication tls {slot}-cert-file {a2_crt}"])
    assert _served_cert(port) == _der(a2_crt)


@pytest.mark.parametrize("slot", ["rsa", "dsa"])
def test_default_files_in_cert_dir(spawn_wermit, tmp_path, key_pki, slot):
    """The server loads default files from SSL_CERT_DIR.

    With no certificate or key settings, the server loads
    telnetd-<slot>.pem and telnetd-<slot>-key.pem from SSL_CERT_DIR.
    """
    crt, key, _ = key_pki[slot, "a"]
    certdir = tmp_path / "certs"
    certdir.mkdir()
    shutil.copy(crt, certdir / f"telnetd-{slot}.pem")
    shutil.copy(key, certdir / f"telnetd-{slot}-key.pem")
    env = dict(os.environ, SSL_CERT_DIR=str(certdir))
    port = _tls_server(spawn_wermit, tmp_path, [], env=env)
    assert _served_cert(port) == _der(crt)
