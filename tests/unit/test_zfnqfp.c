/*
  Unit tests for zfnqfp() in ckufio.c, which resolves a filename to
  a fully qualified absolute pathname.  It has two internal paths:
  realpath(), used when the file exists, and a do-it-yourself "."/
  ".." collapser used as a fallback when realpath() fails (most
  commonly because the target does not exist yet).

  These tests also guard related fixes:

   - realpath() writes into a buffer that zfnqfp() supplies.  Linux
     libc5 and other pre-POSIX.1-2008 C libraries do not accept a
     NULL buffer.  The makefile compiles ckufio.c with
     CKREALPATHFN=test_realpath so the tests see each call.

   - The do-it-yourself fallback collapses "." and ".." in place
     into the caller's own buffer instead of a separate fixed-size
     scratch buffer.
*/
#include <check.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#define CK_ANSIC
#include "ckcsym.h"
#include "ckcdeb.h"
#include "ckcasc.h"
#include "ckcfnp.h"

/*
  zfnqfp() and the functions it calls (isdir(), zgtdir(),
  tilde_expand(), whoami()) don't themselves need these, but linking
  them pulls in enough of ckufio.o's other symbols (before
  --gc-sections prunes them) that the linker still wants these
  resolved.
*/
int deblog = 0;
int dodebug(int a, const char *b, const char *c, CK_OFF_T d) {
    return 0;
}
int inserver = 0;
char uidbuf[UIDBUFLEN] = { NUL, NUL };
UID_T
real_uid(void) {
    return getuid();
}

static char tdir[CKMAXPATH];

/*
  ckufio.c calls test_realpath() in place of realpath().  A NULL
  buffer fails with EINVAL, as on C libraries that predate
  POSIX.1-2008.  Some of those (Linux libc5) crash instead.  A nonzero
  realpath_fail makes every call fail with ENOENT so zfnqfp() uses the
  do-it-yourself fallback, as in a NOREALPATH build.
*/
static int realpath_calls = 0;
static int realpath_null_calls = 0;
static int realpath_fail = 0;

char *
test_realpath(const char *path, char *resolved)
{
    realpath_calls++;
    if (realpath_fail) {
        errno = ENOENT;
        return NULL;
    }
    if (!resolved) {
        realpath_null_calls++;
        errno = EINVAL;
        return NULL;
    }
    return realpath(path, resolved);
}

/*
  Append s to buf at offset *off and advance *off.  size is the size of
  buf.  The test fails if s does not fit.
*/
static void
append(char *buf, size_t size, size_t *off, const char *s)
{
    int n = snprintf(buf + *off, size - *off, "%s", s);
    ck_assert_int_ge(n, 0);
    ck_assert_uint_lt(*off + (size_t)n, size);
    *off += (size_t)n;
}

static void
setup(void)
{
    char cmd[CKMAXPATH + 32];
    char *rp;
    snprintf(tdir, sizeof(tdir), "%s", "/tmp/zfnqfpXXXXXX");
    ck_assert_ptr_nonnull(mkdtemp(tdir));
    /* Canonicalize tdir itself so that expect strings built from
       it match zfnqfp()'s realpath()-resolved output even when
       the platform's temp directory is a symlink (e.g. macOS
       /tmp -> /private/tmp). */
    rp = realpath(tdir, NULL);
    ck_assert_ptr_nonnull(rp);
    ck_assert_int_lt((int)strlen(rp), (int)sizeof(tdir));
    snprintf(tdir, sizeof(tdir), "%s", rp);
    free(rp);
    snprintf(cmd, sizeof(cmd), "mkdir -p '%s/a/b/c'", tdir);
    ck_assert_int_eq(system(cmd), 0);
}

/*
  Create a regular file under tdir whose absolute path is total bytes
  long.  Store the path in out[outsize].  Create each directory
  relative to its parent so the path may exceed PATH_MAX.  Each
  directory name is 200 bytes.  The file name holds the rest.
*/
static void
make_deep_file(size_t total, char *out, size_t outsize)
{
    char seg[201], leaf[256];
    size_t remain, off = 0;
    int cwd;
    FILE *f;

    ck_assert_uint_gt(total, strlen(tdir) + 2);
    ck_assert_uint_lt(total, outsize);
    memset(seg, 'd', 200);
    seg[200] = NUL;
    cwd = open(".", O_RDONLY);
    ck_assert_int_ge(cwd, 0);
    ck_assert_int_eq(chdir(tdir), 0);
    append(out, outsize, &off, tdir);
    remain = total - strlen(tdir);
    while (remain - 1 > 255) {
        ck_assert_int_eq(mkdir(seg, 0700), 0);
        ck_assert_int_eq(chdir(seg), 0);
        append(out, outsize, &off, "/");
        append(out, outsize, &off, seg);
        remain -= 201;
    }
    memset(leaf, 'f', remain - 1);
    leaf[remain - 1] = NUL;
    f = fopen(leaf, "w");
    ck_assert_ptr_nonnull(f);
    fclose(f);
    append(out, outsize, &off, "/");
    append(out, outsize, &off, leaf);
    ck_assert_int_eq(fchdir(cwd), 0);
    close(cwd);
    ck_assert_uint_eq(strlen(out), total);
}

static void
teardown(void)
{
    char cmd[CKMAXPATH + 16];
    int rc;
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", tdir);
    rc = system(cmd);
    (void)rc;
}

/* realpath()-success path: existing directory, "." and ".."
   components, redundant slashes, all collapsed by the OS. */
START_TEST(test_existing_path_dot_dotdot)
{
    char in[CKMAXPATH + 40], buf[CKMAXPATH], expect[CKMAXPATH + 40];
    snprintf(in, sizeof(in), "%s/a/./b/../b//c", tdir);
    snprintf(expect, sizeof(expect), "%s/a/b/c/", tdir);

    struct zfnfp *r = zfnqfp(in, sizeof(buf), buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, expect);
    ck_assert_ptr_eq(r->fpath, buf);
}
END_TEST

/* Existing plain file: fname should point at the basename within
   the returned buffer, not just anywhere containing that text. */
START_TEST(test_existing_file_fname_pointer)
{
    static const char base[] = "leaf.txt";
    char path[CKMAXPATH + 40], buf[CKMAXPATH];
    snprintf(path, sizeof(path), "%s/a/b/c/%s", tdir, base);
    FILE *f = fopen(path, "w");
    ck_assert_ptr_nonnull(f);
    fclose(f);

    struct zfnfp *r = zfnqfp(path, sizeof(buf), buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(r->fname, base);
    ck_assert_int_eq(r->fname - r->fpath,
                     (int)strlen(buf) - (int)strlen(base));
}
END_TEST

/* Fallback path: nonexistent leaf forces realpath() to fail, so
   zfnqfp() must fall back to the do-it-yourself "."/".." collapse.
   Checks the collapse is still correct there too. */
START_TEST(test_nonexistent_path_dot_dotdot)
{
    char in[CKMAXPATH + 40], buf[CKMAXPATH], expect[CKMAXPATH + 40];
    snprintf(in, sizeof(in), "%s/a/b/c/../../nonexistent_zz/../x", tdir);
    snprintf(expect, sizeof(expect), "%s/a/x", tdir);

    struct zfnfp *r = zfnqfp(in, sizeof(buf), buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, expect);
}
END_TEST

/* A buffer too small for the resolved (existing) path must yield
   NULL, not a truncated result. Also exercises the free(rp) cleanup
   on the "too long" branch after realpath(s, NULL). */
START_TEST(test_buffer_too_small_existing)
{
    char in[CKMAXPATH + 40], buf[4];
    snprintf(in, sizeof(in), "%s/a/b/c", tdir);
    struct zfnfp *r = zfnqfp(in, sizeof(buf), buf);
    ck_assert_ptr_null(r);
}
END_TEST

/*
  Regression test for the removal of the fixed-size "zfntmp" scratch
  buffer from the do-it-yourself fallback.

  Build a nonexistent path (so realpath() fails and the fallback
  runs) long enough to need a large buflen, and pass a buflen far
  bigger than the old scratch buffer (about MAXPATHLEN+4, ~4100
  bytes on Linux).
 
  That's comparable to what TMPBUFSIZ/LINBUFSIZ/FNVALL
  callers elsewhere in the codebase actually pass.  Before that
  commit, this overflows the old fixed buffer and segfaults;
  libcheck runs each test in a forked child by default, so the
  crash is reported as a test failure rather than taking down the
  whole suite.
*/
START_TEST(test_fallback_large_buflen_no_overflow)
{
    int buflen = 20000;
    int nseg = 1800;
    char *in = malloc(buflen);
    char *buf = malloc(buflen);
    char *expect = malloc(buflen);
    size_t off;
    int i;

    ck_assert_ptr_nonnull(in);
    ck_assert_ptr_nonnull(buf);
    ck_assert_ptr_nonnull(expect);

    off = 0;
    append(in, (size_t)buflen, &off, tdir);
    for (i = 0; i < nseg; i++)
      append(in, (size_t)buflen, &off, "/./seg");
    append(in, (size_t)buflen, &off, "/does_not_exist_zz");

    off = 0;
    append(expect, (size_t)buflen, &off, tdir);
    for (i = 0; i < nseg; i++)
      append(expect, (size_t)buflen, &off, "/seg");
    append(expect, (size_t)buflen, &off, "/does_not_exist_zz");

    struct zfnfp *r = zfnqfp(in, buflen, buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, expect);

    free(in);
    free(buf);
    free(expect);
}
END_TEST

/*
  CKMAXPATH must resolve to a real, positive size and, on this
  platform.
*/
START_TEST(test_ckmaxpath_tracks_path_max)
{
#ifdef PATH_MAX
    ck_assert_int_eq(CKMAXPATH, PATH_MAX);
#endif
    ck_assert_int_gt(CKMAXPATH, 0);
}
END_TEST

/* zfnqfp() passes realpath() a buffer instead of NULL. */
START_TEST(test_realpath_gets_buffer)
{
    char in[CKMAXPATH + 40], buf[CKMAXPATH], expect[CKMAXPATH + 40];
    snprintf(in, sizeof(in), "%s/a/./b", tdir);
    snprintf(expect, sizeof(expect), "%s/a/b/", tdir);

    realpath_calls = realpath_null_calls = 0;
    struct zfnfp *r = zfnqfp(in, sizeof(buf), buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, expect);
    ck_assert_int_eq(realpath_calls, 1);
    ck_assert_int_eq(realpath_null_calls, 0);
}
END_TEST

/*
  A resolved file path of n bytes needs buflen n+1.  buflen n must
  yield NULL instead of a truncated path.
*/
START_TEST(test_realpath_result_buflen_limit)
{
    char in[CKMAXPATH + 40], buf[CKMAXPATH];
    struct zfnfp *r;
    FILE *f;
    int n;

    snprintf(in, sizeof(in), "%s/a/b/c/leaf", tdir);
    f = fopen(in, "w");
    ck_assert_ptr_nonnull(f);
    fclose(f);
    n = (int)strlen(in);

    memset(buf, 'X', sizeof(buf));
    r = zfnqfp(in, n + 1, buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, in);
    ck_assert_int_eq(r->len, n);
    ck_assert_str_eq(r->fname, "leaf");

    memset(buf, 'X', sizeof(buf));
    r = zfnqfp(in, n, buf);
    ck_assert_ptr_null(r);

    r = zfnqfp(in, n - 1, buf);
    ck_assert_ptr_null(r);
}
END_TEST

/*
  A directory gets a trailing slash only when buflen has room for it.
  buflen n+1 holds the n-byte path without the slash.
*/
START_TEST(test_realpath_dir_slash_buflen_limit)
{
    char in[CKMAXPATH + 40], expect[CKMAXPATH + 40], buf[CKMAXPATH];
    struct zfnfp *r;
    int n;

    snprintf(in, sizeof(in), "%s/a/b/c", tdir);
    n = (int)strlen(in);

    r = zfnqfp(in, n + 2, buf);
    ck_assert_ptr_nonnull(r);
    snprintf(expect, sizeof(expect), "%s/", in);
    ck_assert_str_eq(buf, expect);
    ck_assert_int_eq(r->len, n + 1);

    r = zfnqfp(in, n + 1, buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, in);
    ck_assert_int_eq(r->len, n);

    r = zfnqfp(in, n, buf);
    ck_assert_ptr_null(r);
}
END_TEST

#ifdef PATH_MAX
/*
  A resolved path of PATH_MAX-1 bytes is the longest that fits the
  realpath() buffer.  zfnqfp() returns it unchanged.
*/
START_TEST(test_realpath_path_max_minus_one)
{
    size_t size = PATH_MAX + 64;
    char *path = malloc(size), *buf = malloc(size);
    struct zfnfp *r;

    ck_assert_ptr_nonnull(path);
    ck_assert_ptr_nonnull(buf);
    make_deep_file(PATH_MAX - 1, path, size);
    realpath_calls = realpath_null_calls = 0;
    r = zfnqfp(path, (int)size, buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, path);
    ck_assert_int_eq(realpath_null_calls, 0);
    free(path);
    free(buf);
}
END_TEST

/*
  A path longer than PATH_MAX does not fit the realpath() buffer.
  zfnqfp() falls back to the do-it-yourself collapse.
*/
START_TEST(test_realpath_beyond_path_max)
{
    size_t size = 2 * PATH_MAX + 64;
    char *path = malloc(size), *in = malloc(size), *buf = malloc(size);
    struct zfnfp *r;

    ck_assert_ptr_nonnull(path);
    ck_assert_ptr_nonnull(in);
    ck_assert_ptr_nonnull(buf);
    make_deep_file(PATH_MAX + 100, path, size);
    snprintf(in, size, "%s/.%s", tdir, path + strlen(tdir));
    realpath_calls = realpath_null_calls = 0;
    r = zfnqfp(in, (int)size, buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, path);
    ck_assert_int_eq(realpath_null_calls, 0);
    free(path);
    free(in);
    free(buf);
}
END_TEST
#endif /* PATH_MAX */

/*
  Fallback limit tests.  Each path names a file that does not exist,
  so realpath() fails and the do-it-yourself collapse runs.  A result
  of n bytes needs buflen n+1.  A smaller buflen yields NULL instead
  of a truncated path.
*/

/* Absolute path: buflen n+1 fits, n and n-1 do not. */
START_TEST(test_fallback_absolute_buflen_limit)
{
    char in[CKMAXPATH + 40], buf[CKMAXPATH];
    struct zfnfp *r;
    int n;

    snprintf(in, sizeof(in), "%s/a/no_such_file", tdir);
    n = (int)strlen(in);

    r = zfnqfp(in, n + 1, buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, in);
    ck_assert_str_eq(r->fname, "no_such_file");

    ck_assert_ptr_null(zfnqfp(in, n, buf));
    ck_assert_ptr_null(zfnqfp(in, n - 1, buf));
    ck_assert_ptr_null(zfnqfp(in, 2, buf));
    ck_assert_ptr_null(zfnqfp(in, 1, buf));
}
END_TEST

/*
  Relative path: zfnqfp() prepends the current directory.  buflen n+1
  fits, n does not.  A buflen too small for the directory alone also
  yields NULL.
*/
START_TEST(test_fallback_relative_buflen_limit)
{
    char dir[CKMAXPATH + 40], expect[CKMAXPATH + 40], buf[CKMAXPATH];
    struct zfnfp *r;
    int cwd, n;

    snprintf(dir, sizeof(dir), "%s/a", tdir);
    snprintf(expect, sizeof(expect), "%s/no_such_file", dir);
    n = (int)strlen(expect);
    cwd = open(".", O_RDONLY);
    ck_assert_int_ge(cwd, 0);
    ck_assert_int_eq(chdir(dir), 0);

    r = zfnqfp("no_such_file", n + 1, buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, expect);
    ck_assert_str_eq(r->fname, "no_such_file");

    r = zfnqfp("./no_such_file", n + 1, buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, expect);

    ck_assert_ptr_null(zfnqfp("no_such_file", n, buf));
    ck_assert_ptr_null(zfnqfp("no_such_file", (int)strlen(dir) + 2,
                              buf));
    ck_assert_ptr_null(zfnqfp("no_such_file", (int)strlen(dir) + 1,
                              buf));
    ck_assert_ptr_null(zfnqfp("no_such_file", (int)strlen(dir), buf));

    ck_assert_int_eq(fchdir(cwd), 0);
    close(cwd);
}
END_TEST

/*
  A trailing "/." or "/.." needs one byte beyond the input for the
  "/" that zfnqfp() appends before it collapses the path.  An input of
  n bytes needs buflen n+2.  buflen n+1 yields NULL.  The result
  matches the result with a large buffer.
*/
START_TEST(test_fallback_dangling_dot_buflen_limit)
{
    /* Both collapse to tdir/a/no_such_dir.  That path does not exist. */
    static const char *tails[] = { "/.", "/x/.." };
    char in[CKMAXPATH + 40], big[CKMAXPATH], buf[CKMAXPATH];
    struct zfnfp *r;
    int t, n;

    for (t = 0; t < 2; t++) {
        snprintf(in, sizeof(in), "%s/a/no_such_dir%s", tdir, tails[t]);
        n = (int)strlen(in);

        r = zfnqfp(in, (int)sizeof(big), big);
        ck_assert_ptr_nonnull(r);

        r = zfnqfp(in, n + 2, buf);
        ck_assert_ptr_nonnull(r);
        ck_assert_str_eq(buf, big);

        ck_assert_ptr_null(zfnqfp(in, n + 1, buf));
        ck_assert_ptr_null(zfnqfp(in, n, buf));
    }
}
END_TEST

/* buflen 0 or less yields NULL and leaves buf untouched. */
START_TEST(test_nonpositive_buflen)
{
    char in[CKMAXPATH + 40], buf[4];
    int lens[] = { 0, -1 };
    int i;

    for (i = 0; i < 2; i++) {
        snprintf(in, sizeof(in), "%s/a", tdir);
        memset(buf, 'X', sizeof(buf));
        ck_assert_ptr_null(zfnqfp(in, lens[i], buf));
        ck_assert_int_eq(buf[0], 'X');

        snprintf(in, sizeof(in), "%s/a/no_such_file", tdir);
        ck_assert_ptr_null(zfnqfp(in, lens[i], buf));
        ck_assert_int_eq(buf[0], 'X');
    }
}
END_TEST

/*
  The fallback returns an existing directory with a trailing "/" and
  fname NULL, as the realpath() path does.  realpath() fails on these
  inputs because a component does not exist.
*/
START_TEST(test_fallback_existing_dir)
{
    char in[CKMAXPATH + 40], expect[CKMAXPATH + 40], buf[CKMAXPATH];
    struct zfnfp *r;

    snprintf(in, sizeof(in), "%s/a/no_such_dir/../b", tdir);
    snprintf(expect, sizeof(expect), "%s/a/b/", tdir);
    r = zfnqfp(in, sizeof(buf), buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, expect);
    ck_assert_ptr_eq(r->fpath, buf);
    ck_assert_ptr_null(r->fname);
    ck_assert_int_eq(r->len, (int)strlen(expect));

    r = zfnqfp("/no_such_dir_zz/..", sizeof(buf), buf);
    ck_assert_ptr_nonnull(r);
    ck_assert_str_eq(buf, "/");
    ck_assert_ptr_null(r->fname);
    ck_assert_int_eq(r->len, 1);
}
END_TEST

/*
  Run zfnqfp() with realpath() and again with the fallback only, and
  compare the results.
*/
static void
compare_fallback(const char *in, int buflen)
{
    char a[CKMAXPATH], b[CKMAXPATH];
    struct zfnfp *r;
    int alen, aoff, blen, boff;

    ck_assert_int_le(buflen, (int)sizeof(a));
    realpath_fail = 0;
    r = zfnqfp((char *)in, buflen, a);
    ck_assert_ptr_nonnull(r);
    alen = r->len;
    aoff = r->fname ? (int)(r->fname - r->fpath) : -1;

    realpath_fail = 1;
    r = zfnqfp((char *)in, buflen, b);
    realpath_fail = 0;
    ck_assert_ptr_nonnull(r);
    blen = r->len;
    boff = r->fname ? (int)(r->fname - r->fpath) : -1;

    ck_assert_str_eq(a, b);
    ck_assert_int_eq(alen, blen);
    ck_assert_int_eq(aoff, boff);
}

START_TEST(test_fallback_matches_realpath)
{
    static const char *rel[] = {
        "a", "a/", "a/b/c", "a/./b/../b", "a/b/c/leaf", "./a/b/c/leaf",
        "a/b/c/../../b/c/leaf", ".", "./", "././", ".//"
    };
    char in[CKMAXPATH + 40];
    FILE *f;
    int cwd, i, n;

    snprintf(in, sizeof(in), "%s/a/b/c/leaf", tdir);
    f = fopen(in, "w");
    ck_assert_ptr_nonnull(f);
    fclose(f);

    for (i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); i++) {
        snprintf(in, sizeof(in), "%s/%s", tdir, rel[i]);
        compare_fallback(in, CKMAXPATH);
    }
    compare_fallback("/", CKMAXPATH);

    cwd = open(".", O_RDONLY);
    ck_assert_int_ge(cwd, 0);
    ck_assert_int_eq(chdir(tdir), 0);
    for (i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); i++)
      compare_fallback(rel[i], CKMAXPATH);
    ck_assert_int_eq(fchdir(cwd), 0);
    close(cwd);

    /* A directory of n bytes at buflen n+2 (slash fits) and n+1. */
    snprintf(in, sizeof(in), "%s/a/b/c", tdir);
    n = (int)strlen(in);
    compare_fallback(in, n + 2);
    compare_fallback(in, n + 1);
}
END_TEST

int
main(int argc, char ** argv)
{
    int failed;
    Suite *s = suite_create("Kermit zfnqfp() Unit Tests");
    TCase *tc = tcase_create("core");

    tcase_add_checked_fixture(tc, setup, teardown);
    tcase_add_test(tc, test_existing_path_dot_dotdot);
    tcase_add_test(tc, test_existing_file_fname_pointer);
    tcase_add_test(tc, test_nonexistent_path_dot_dotdot);
    tcase_add_test(tc, test_buffer_too_small_existing);
    tcase_add_test(tc, test_fallback_large_buflen_no_overflow);
    tcase_add_test(tc, test_ckmaxpath_tracks_path_max);
    tcase_add_test(tc, test_realpath_gets_buffer);
    tcase_add_test(tc, test_realpath_result_buflen_limit);
    tcase_add_test(tc, test_realpath_dir_slash_buflen_limit);
    tcase_add_test(tc, test_fallback_absolute_buflen_limit);
    tcase_add_test(tc, test_fallback_relative_buflen_limit);
    tcase_add_test(tc, test_fallback_dangling_dot_buflen_limit);
    tcase_add_test(tc, test_nonpositive_buflen);
    tcase_add_test(tc, test_fallback_existing_dir);
    tcase_add_test(tc, test_fallback_matches_realpath);
#ifdef PATH_MAX
    tcase_add_test(tc, test_realpath_path_max_minus_one);
    tcase_add_test(tc, test_realpath_beyond_path_max);
#endif /* PATH_MAX */
    suite_add_tcase(s, tc);

    SRunner *sr = srunner_create(s);
    srunner_run_all(sr, CK_NORMAL);
    failed = srunner_ntests_failed(sr);
    srunner_free(sr);

    return failed ? 1 : 0;
}
