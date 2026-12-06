"""Tests for the CHANGE command (domydir(), ckuus6.c)."""
import os

from conftest import make_deep_dir


def test_change_long_directory_and_pattern(run_wermit, tmp_path):
    """Verify CHANGE with a long pattern in a long directory path.

    CHANGE takes the full path of its file pattern to find the source
    directory.  realpath() fails for a pattern, so zfnqfp() joins the
    current directory and the pattern.  Here that is more than PATH_MAX
    bytes, and chgsourcedir[] holds CKMAXPATH+1.  Writes past it show
    under AddressSanitizer.
    """
    deep = make_deep_dir(tmp_path)
    (deep / "x.txt").write_text("aaa\n")
    pattern = "*" * os.pathconf(str(tmp_path), "PC_PATH_MAX") + ".txt"
    result = run_wermit(
        f"cd {deep}, change {pattern} aaa bbb, echo STATUS=\\v(status)")
    assert result.returncode >= 0, (
        f"wermit died with signal {-result.returncode}")
    assert "AddressSanitizer" not in result.stderr, result.stderr[-3000:]
    assert "STATUS=0" in result.stdout, result.stdout
    assert (deep / "x.txt").read_text() == "bbb\n"


def test_change_pattern_names_directory(run_wermit, tmp_path):
    """Verify CHANGE when its argument names an existing directory.

    zfnqfp() returns fname NULL when the filespec names an existing
    directory.  CHANGE uses the full path as the source directory.
    Both "sub" and "{sub}" exist as directories in tmp_path.  The test
    checks only that CHANGE completes.
    """
    (tmp_path / "sub").mkdir()
    (tmp_path / "{sub}").mkdir()
    (tmp_path / "sub" / "x.txt").write_text("aaa\n")
    result = run_wermit(
        f"cd {tmp_path}, change sub aaa bbb, echo STATUS=\\v(status)")
    assert result.returncode >= 0, (
        f"wermit died with signal {-result.returncode}")
    assert "STATUS=0" in result.stdout, result.stdout


def _change_tree(tmp_path):
    """Create sub/x.txt, sub/inner/y.txt, and an empty other/."""
    (tmp_path / "sub" / "inner").mkdir(parents=True)
    (tmp_path / "other").mkdir()
    (tmp_path / "sub" / "x.txt").write_text("aaa\n")
    (tmp_path / "sub" / "inner" / "y.txt").write_text("aaa\n")


def _change(run_wermit, tmp_path, args):
    result = run_wermit(
        f"cd {tmp_path}, change {args}, echo STATUS=\\v(status)")
    assert result.returncode >= 0, (
        f"wermit died with signal {-result.returncode}")
    return result


def test_change_destination_is_source(run_wermit, tmp_path):
    """CHANGE /DESTINATION into the source directory fails.

    The output file would be the input file.  CHANGE leaves the input
    intact instead of truncating it.
    """
    _change_tree(tmp_path)
    result = _change(run_wermit, tmp_path,
                     "/destination:sub sub/*.txt aaa bbb")
    assert "STATUS=1" in result.stdout, result.stdout
    assert "same" in result.stdout, result.stdout
    assert (tmp_path / "sub" / "x.txt").read_text() == "aaa\n"


def test_change_backup_is_source(run_wermit, tmp_path):
    """CHANGE /BACKUP into the source directory fails."""
    _change_tree(tmp_path)
    result = _change(run_wermit, tmp_path,
                     "/backup:sub sub/*.txt aaa bbb")
    assert "STATUS=1" in result.stdout, result.stdout
    assert "same" in result.stdout, result.stdout
    assert (tmp_path / "sub" / "x.txt").read_text() == "aaa\n"


def test_change_recursive_destination_is_source(run_wermit, tmp_path):
    """CHANGE /RECURSIVE fails at a file whose output is itself.

    The destination sub/inner differs from the top source directory
    sub, so only the check of each file finds the conflict.
    """
    _change_tree(tmp_path)
    result = _change(run_wermit, tmp_path,
                     "/recursive /destination:sub/inner sub aaa bbb")
    assert "STATUS=1" in result.stdout, result.stdout
    assert (tmp_path / "sub" / "inner" / "y.txt").read_text() == "aaa\n"
    assert (tmp_path / "sub" / "x.txt").read_text() == "aaa\n"


def test_change_recursive_destination_parent(run_wermit, tmp_path):
    """CHANGE /RECURSIVE of sub with /DESTINATION:. succeeds.

    The source directory is sub, not the current directory.
    """
    _change_tree(tmp_path)
    result = _change(run_wermit, tmp_path,
                     "/recursive /destination:. sub aaa bbb")
    assert "STATUS=0" in result.stdout, result.stdout
    assert (tmp_path / "x.txt").read_text() == "bbb\n"
    assert (tmp_path / "sub" / "x.txt").read_text() == "aaa\n"


def test_change_destination_other(run_wermit, tmp_path):
    """CHANGE /DESTINATION to another directory writes the copy there."""
    _change_tree(tmp_path)
    result = _change(run_wermit, tmp_path,
                     "/destination:other sub/*.txt aaa bbb")
    assert "STATUS=0" in result.stdout, result.stdout
    assert (tmp_path / "other" / "x.txt").read_text() == "bbb\n"
    assert (tmp_path / "sub" / "x.txt").read_text() == "aaa\n"
