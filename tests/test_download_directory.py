"""
SET FILE DOWNLOAD-DIRECTORY tests.

SET FILE DOWNLOAD-DIRECTORY converts its argument to a full path with
zfnqfp().  When zfnqfp() fails, the command keeps the name as typed.
"""
import os
import subprocess

COMPONENT = "d" * 100


def _deep_cwd(base):
    """Create a directory under base whose path exceeds PATH_MAX.

    Each component is 100 bytes.  Build the tree with dir_fd so no path
    argument exceeds PATH_MAX.  Return an open file descriptor for the
    deepest directory.  The caller closes the descriptor.
    """
    path_max = os.pathconf(str(base), "PC_PATH_MAX")
    count = (path_max + 512 - len(str(base))) // (len(COMPONENT) + 1) + 1
    fd = os.open(str(base), os.O_RDONLY)
    for _ in range(count):
        os.mkdir(COMPONENT, dir_fd=fd)
        nfd = os.open(COMPONENT, os.O_RDONLY, dir_fd=fd)
        os.close(fd)
        fd = nfd
    return fd


def _run_in_dir_fd(wermit_path, fd, commands):
    """Run wermit with commands in the directory open on fd.

    The child process changes directory with fchdir().  chdir() fails
    on a path that exceeds PATH_MAX.
    """
    cmd = "set command more-prompting off, " + commands + ", exit"
    return subprocess.run(
        [wermit_path, "-H", "-Y", "-Q", "-C", cmd],
        preexec_fn=lambda: os.fchdir(fd), stdin=subprocess.DEVNULL,
        capture_output=True, text=True, timeout=30, check=False)


def test_download_directory_dot_in_deep_cwd(wermit_path, tmp_path):
    """SET FILE DOWNLOAD-DIRECTORY ./ beyond PATH_MAX keeps "./".

    realpath() fails with ENAMETOOLONG and getcwd() fails, so the full
    path is unavailable.  The download directory names the current
    directory instead of becoming empty.
    """
    fd = _deep_cwd(tmp_path)
    try:
        result = _run_in_dir_fd(
            wermit_path, fd,
            "set file download-directory ./, echo DL=[\\v(download)]")
        assert result.returncode == 0, result.stderr
        lines = [s for s in result.stdout.splitlines()
                 if s.startswith("DL=")]
        assert len(lines) == 1, result.stdout
        dl = lines[0][len("DL=["):-1]
        assert dl.endswith("/"), dl
        a = os.stat(".", dir_fd=fd)
        b = os.stat(dl, dir_fd=fd)
        assert (a.st_dev, a.st_ino) == (b.st_dev, b.st_ino), dl
    finally:
        os.close(fd)


def test_download_directory_relative(run_wermit, tmp_path):
    """A relative download directory becomes a full path."""
    sub = tmp_path / "sub"
    sub.mkdir()
    result = run_wermit(
        f"cd {tmp_path}, set file download-directory sub,"
        " echo DL=[\\v(download)]")
    assert f"DL=[{os.path.realpath(sub)}/]" in result.stdout, result.stdout
