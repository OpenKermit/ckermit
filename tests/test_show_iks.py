"""Tests for SHOW IKS (sho_iks() in ckuus7.c, doshow() in ckuus5.c).

SHOW IKS lists the SET IKS settings.  The tests run wermit outside IKSD
mode, so SHOW IKS reports the settings from a command file.
"""
import subprocess

import pytest

from conftest import scaled


def _has_iks(wermit_path):
    """Return True if this build has SET IKS commands."""
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-C",
         "set command more-prompting off, set iks cdmessage off, "
         "echo HAVEIKS, exit"],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        timeout=scaled(10))
    return "HAVEIKS" in result.stdout


def _show_iks(wermit_path, tmp_path, cmds, show="show iks"):
    """Run cmds and then show in wermit and return stdout."""
    if not _has_iks(wermit_path):
        pytest.skip("build has no SET IKS commands")
    script = tmp_path / "cmds.ksc"
    script.write_text("set command more-prompting off\n" + cmds +
                      show + "\nexit\n")
    result = subprocess.run(
        [wermit_path, "-H", "-Y", "-C", "take " + str(script)],
        capture_output=True, text=True, stdin=subprocess.DEVNULL,
        cwd=tmp_path, timeout=scaled(10))
    assert result.returncode == 0, result
    return result.stdout


@pytest.mark.parametrize("show", ["show iks", "show iksd"])
def test_show_iks_lists_settings(wermit_path, tmp_path, show):
    """Verify SHOW IKS prints the IKS settings."""
    out = _show_iks(wermit_path, tmp_path, "", show)
    assert "IKS Settings\n" in out, out
    assert "  CDMessage:           " in out, out
    assert "Nothing to show" not in out, out


@pytest.mark.parametrize("name,label", [
    ("bannerfile", "Bannerfile"),
    ("helpfile", "Helpfile"),
])
def test_show_iks_file_settings(wermit_path, tmp_path, name, label):
    """Verify SHOW IKS reports each file named with SET IKS."""
    path = tmp_path / name
    path.write_text("text\n")
    out = _show_iks(wermit_path, tmp_path,
                    "set iks %s %s\n" % (name, path))
    assert "  %s:%s%s\n" % (label, " " * (20 - len(label)), path) in out, (
        out)


@pytest.mark.parametrize("label", ["Bannerfile", "Helpfile"])
def test_show_iks_file_settings_unset(wermit_path, tmp_path, label):
    """Verify SHOW IKS reports <none> for an unset file."""
    out = _show_iks(wermit_path, tmp_path, "")
    assert "  %s:%s<none>\n" % (label, " " * (20 - len(label))) in out, out


def test_help_set_iks_names_iks_commands(wermit_path, tmp_path):
    """Verify HELP SET IKS names only SET IKS commands.

    The command is SET IKS.  SET IKSD does not exist.
    """
    out = _show_iks(wermit_path, tmp_path, "", "help set iks")
    assert "SET IKS XFERLOG" in out, out
    assert "SET IKSD" not in out, out


def test_help_set_iks_xferfile_matches_show(wermit_path, tmp_path):
    """Verify HELP says SET IKS XFERFILE turns XFERLOG on, as SHOW does."""
    log = tmp_path / "xfer.log"
    log.write_text("")
    out = _show_iks(wermit_path, tmp_path,
                    "help set iks\nset iks xferfile %s\n" % log)
    assert "it implies SET IKS XFERLOG ON." in out, out
    assert "  Xferlog:             1\n" in out, out
