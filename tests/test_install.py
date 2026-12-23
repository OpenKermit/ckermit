"""
Tests of the makefile's default, install, and uninstall targets.

Install writes an UNINSTALL script to the current directory, so each
test runs make in a scratch directory that has a copy of the makefile
and stand-ins for the files it installs.
"""

import os
import shutil
import stat
import subprocess
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parent.parent

pytestmark = pytest.mark.skipif(
    shutil.which("make") is None, reason="make is not installed")


@pytest.fixture
def build(tmp_path):
    """Return a scratch build directory with something to install."""
    path = tmp_path / "build"
    path.mkdir()
    shutil.copy(REPO_ROOT / "makefile", path)
    for name in ("wermit", "ckuker.nr", "ckermit.ini", "COPYING.TXT",
                 "ckcmai.c", "ca_certs.pem"):
        (path / name).write_text(f"stand-in for {name}\n")
    return path


def make(build, target, *args, umask=0o022):
    """Run a make target in the scratch directory."""
    # "make test" passes the user's overrides down in MAKEFLAGS, and
    # the makefile takes its default prefix from PREFIX.
    env = {k: v for k, v in os.environ.items()
           if k not in ("MAKEFLAGS", "MFLAGS", "MAKEOVERRIDES", "MAKELEVEL",
                        "DESTDIR", "PREFIX")}
    # Set the umask in a shell, because subprocess's umask argument
    # needs Python 3.9.
    return subprocess.run(
        ["/bin/sh", "-c", f'umask {umask:03o}; exec make "$@"', "sh",
         *args, target],
        cwd=build, env=env, stdin=subprocess.DEVNULL, capture_output=True,
        text=True, timeout=60)


def install(build, *args, **kwargs):
    """Run "make install" and check that it succeeds."""
    result = make(build, "install", *args, **kwargs)
    assert result.returncode == 0, result.stdout + result.stderr
    return result


def mode(path):
    """Return a file's permission bits."""
    return stat.S_IMODE(path.stat().st_mode)


@pytest.mark.parametrize("existing", ["", "prefix", "prefix/bin",
                                      "prefix/man", "prefix/man/man1"])
def test_install_creates_missing_parents(tmp_path, build, existing):
    """Verify install works however much of the prefix exists."""
    (tmp_path / existing).mkdir(parents=True, exist_ok=True)
    prefix = tmp_path / "prefix"
    install(build, f"prefix={prefix}")
    assert os.access(prefix / "bin" / "kermit", os.X_OK)
    assert (prefix / "bin" / "ckermit.ini").exists()
    assert (prefix / "man" / "man1" / "kermit.1").exists()


@pytest.mark.parametrize("variable,name", [
    ("BINDIR", "kermit"),
    ("MANDIR", "kermit.1"),
    ("CERTDIR", "ca_certs.pem"),
    ("SRCDIR", "ckcmai.c"),
    ("INFODIR", "COPYING.TXT"),
])
def test_install_creates_each_directory(tmp_path, build, variable, name):
    """Verify each directory variable can name a path with no parent."""
    target = tmp_path / "a" / "b" / "c"
    install(build, f"prefix={tmp_path / 'prefix'}", f"{variable}={target}")
    assert (target / name).exists()


@pytest.mark.parametrize("slash", ["", "/", "//"])
def test_install_destdir(tmp_path, build, slash):
    """Verify DESTDIR is created, and nothing goes outside of it."""
    stage = tmp_path / "x" / "stage"
    prefix = tmp_path / "prefix"
    install(build, f"DESTDIR={stage}{slash}", f"prefix={prefix}",
            f"SRCDIR={prefix}/src/kermit", f"INFODIR={prefix}/share/kermit")
    staged = Path(f"{stage}{prefix}")
    assert (staged / "bin" / "kermit").exists()
    assert (staged / "man" / "man1" / "kermit.1").exists()
    assert (staged / "src" / "kermit" / "ckcmai.c").exists()
    assert (staged / "share" / "kermit" / "COPYING.TXT").exists()
    assert not prefix.exists()


def test_install_ignores_restrictive_umask(tmp_path, build):
    """Verify other users can reach what root installs with umask 077."""
    top = tmp_path / "top"
    install(build, f"DESTDIR={top}/stage", "prefix=/opt/kermit",
            f"CERTDIR={top}/certs/ssl", "SRCDIR=/usr/src/kermit",
            "INFODIR=/usr/share/kermit", umask=0o077)
    dirs = [top] + [p for p in top.rglob("*") if p.is_dir()]
    assert (top / "stage/opt/kermit/man/man1") in dirs
    assert {str(p): oct(mode(p)) for p in dirs if mode(p) != 0o755} == {}


@pytest.mark.parametrize("variable", ["DESTDIR", "BINDIR", "MANDIR",
                                      "CERTDIR", "SRCDIR", "INFODIR"])
def test_install_fails_if_directory_cannot_be_made(tmp_path, build, variable):
    """Verify install stops when a file is where a parent should be."""
    blocker = tmp_path / "blocker"
    blocker.write_text("")
    result = make(build, "install", f"prefix={tmp_path / 'prefix'}",
                  f"{variable}={blocker}/a/b")
    assert result.returncode != 0
    assert "installed!" not in result.stdout


@pytest.fixture(params=["default", "bash -e"])
def shell_args(request, tmp_path):
    """Return make arguments that pick the shell for the recipes.

    sh on FreeBSD and NetBSD doesn't expand \\n in echo, and some BSD
    makes run recipes with -e.  "bash -e" does both, so we can check
    that on Linux too.  BSD make might ignore SHELL, but then the test
    just runs with the default shell again.
    """
    if request.param == "default":
        return []
    bash = shutil.which("bash")
    if bash is None:
        pytest.skip("bash is not installed")
    wrapper = tmp_path / "bash-e"
    wrapper.write_text(f'#!/bin/sh\nexec {bash} -e "$@"\n')
    wrapper.chmod(0o755)
    return [f"SHELL={wrapper}"]


def uninstall(build, *args):
    """Run "make uninstall" and check that it runs cleanly."""
    result = make(build, "uninstall", *args)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    assert "is uninstalled!" in result.stdout
    assert "not found" not in output
    assert "\\" not in output
    return result


@pytest.mark.parametrize("staged", [False, True])
def test_uninstall_removes_created_directories(tmp_path, build, shell_args,
                                               staged):
    """Verify uninstall removes the files and the empty directories."""
    top = tmp_path / "top"
    if staged:
        args = [f"DESTDIR={top}", "prefix=/opt/kermit"]
        root = ""
    else:
        args = [f"prefix={top}/opt/kermit"]
        root = top
    args += [f"SRCDIR={root}/usr/src/kermit", f"INFODIR={root}/usr/info",
             f"CERTDIR={top}/certs/ssl", *shell_args]
    result = install(build, *args)
    assert "\\" not in result.stdout
    assert (top / "opt/kermit/man/man1/kermit.1").exists()
    assert (top / "usr/src/kermit/ckcmai.c").exists()
    assert (top / "usr/info/COPYING.TXT").exists()
    result = uninstall(build, *args)
    assert "Removing man pages . done" in result.stdout
    assert not top.exists()


def test_uninstall_keeps_other_files(tmp_path, build, shell_args):
    """Verify uninstall goes on past missing files and full directories."""
    prefix = tmp_path / "prefix"
    install(build, f"prefix={prefix}", *shell_args)
    other = prefix / "bin" / "other"
    other.write_text("")
    (prefix / "man" / "man1" / "kermit.1").unlink()
    result = uninstall(build, f"prefix={prefix}", *shell_args)
    assert "Removing man pages - Nothing to remove!" in result.stdout
    assert os.listdir(prefix) == ["bin"]
    assert os.listdir(prefix / "bin") == ["other"]


def test_uninstall_runs_despite_file_of_same_name(tmp_path, build):
    """Verify make doesn't take the UNINSTALL script for the target.

    They are the same name on a case-insensitive filesystem, as on macOS.
    Elsewhere, a second file called uninstall has the same effect.
    """
    prefix = tmp_path / "prefix"
    install(build, f"prefix={prefix}")
    (build / "uninstall").touch()
    uninstall(build, f"prefix={prefix}")
    assert not prefix.exists()


def test_default_target_prints_help(build):
    """Verify make with no target says that it needs a platform."""
    result = make(build, "-s")  # An option, so there's no target
    assert result.returncode == 0, result.stdout + result.stderr
    assert "You must tell which platform" in result.stdout


def test_count_target(build):
    """Verify make count still prints a number."""
    result = make(build, "count")
    assert result.returncode == 0, result.stdout + result.stderr
    assert int(result.stdout) > 0


def test_list_target(build):
    """Verify make list prints the names of the lines count counts."""
    result = make(build, "list")
    assert result.returncode == 0, result.stdout + result.stderr
    lines = result.stdout.splitlines()
    assert "all:" in lines
    # Variables aren't targets, even if there's a colon in the value.
    assert not [line for line in lines
                if line.startswith("#") or "=" in line
                or not line.endswith(":")]
    assert len(lines) == int(make(build, "count").stdout)
