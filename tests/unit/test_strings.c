#include <check.h>
#include <stdlib.h>
#include <string.h>
#define CK_ANSIC
#include "ckcsym.h"
#include "ckcdeb.h"
#include "ckclib.h"

int deblog = 0;
int fp_digits = 6;
int matchdot = 0;
int dodebug(int a, const char *b, const char *c, CK_OFF_T d) {
    return 0;
}

START_TEST(test_ckstrncpy)
{
    char dest[20];
    int r;

    // Normal copy
    r = ckstrncpy(dest, "hello", sizeof(dest));
    ck_assert_int_eq(r, 5);
    ck_assert_str_eq(dest, "hello");

    // Truncated copy
    r = ckstrncpy(dest, "hello world", 6);
    ck_assert_int_eq(r, 5);
    ck_assert_str_eq(dest, "hello");

    // Length <= 0
    dest[0] = 'X';
    r = ckstrncpy(dest, "hello", 0);
    ck_assert_int_eq(r, 0);
    ck_assert_str_eq(dest, "");

    // NULL inputs
    r = ckstrncpy(NULL, "hello", 5);
    ck_assert_int_eq(r, 0);

    r = ckstrncpy(dest, NULL, 5);
    ck_assert_int_eq(r, 0);
    ck_assert_str_eq(dest, "");
}
END_TEST

START_TEST(test_ckstrncat)
{
    char dest[20] = "hello";
    int r;

    // Normal concatenation
    r = ckstrncat(dest, " world", sizeof(dest));
    ck_assert_int_eq(r, 6);
    ck_assert_str_eq(dest, "hello world");

    // Truncated concatenation: dest is 5 chars, total size 8,
    // leaving space for 2 chars + NUL
    ckstrncpy(dest, "hello", sizeof(dest));
    r = ckstrncat(dest, " world", 8);
    ck_assert_int_eq(r, 2);
    ck_assert_str_eq(dest, "hello w");

    // NULL inputs
    r = ckstrncat(NULL, " world", sizeof(dest));
    ck_assert_int_eq(r, 0);

    r = ckstrncat(dest, NULL, sizeof(dest));
    ck_assert_int_eq(r, 0);
}
END_TEST

/*
  Buffer for the boundary tests.  The functions under test are told that
  the buffer holds BNDLEN bytes or fewer.  The remaining bytes hold
  BNDFILL and must not change.
*/
#define BNDLEN 8
#define BNDSIZE 32
#define BNDFILL 'X'

static char bndbuf[BNDSIZE];

/* Fill bndbuf with BNDFILL.  Store init at the start if not NULL. */
static void
bndinit(const char *init)
{
    memset(bndbuf, BNDFILL, sizeof(bndbuf));
    if (init)
      memcpy(bndbuf, init, strlen(init) + 1);
}

/* Fail if any byte of bndbuf at or after index start has changed. */
static void
bndcheck(int start)
{
    int i;

    for (i = start; i < BNDSIZE; i++)
      ck_assert_msg(bndbuf[i] == BNDFILL, "byte %d was overwritten", i);
}

START_TEST(test_ckstrncpy_bounds)
{
    static const char src[] = "abcdefghijkl";
    char s[sizeof(src)], expect[BNDSIZE];
    int len, slen, n, r;

    // Every source length from empty to longer than the buffer,
    // for every buffer length from 1 to BNDLEN.
    for (len = 1; len <= BNDLEN; len++) {
        for (slen = 0; slen < (int)sizeof(src); slen++) {
            memcpy(s, src, slen);
            s[slen] = '\0';
            n = slen < len ? slen : len - 1;
            memcpy(expect, src, n);
            expect[n] = '\0';

            bndinit(NULL);
            r = ckstrncpy(bndbuf, s, len);
            ck_assert_int_eq(r, n);
            ck_assert_mem_eq(bndbuf, expect, n + 1);
            bndcheck(n + 1);
        }
    }

    // A negative length stores only a NUL at the start.
    bndinit(NULL);
    ck_assert_int_eq(ckstrncpy(bndbuf, "abc", -1), 0);
    ck_assert_int_eq(bndbuf[0], '\0');
    bndcheck(1);
}
END_TEST

START_TEST(test_ckstrncat_bounds)
{
    static const char dst[] = "ABCDEFG";
    static const char src[] = "abcdefghijkl";
    char d[sizeof(dst)], s[sizeof(src)], expect[BNDSIZE];
    int dlen, slen, n, r;

    // Every dest length from empty to full (BNDLEN - 1), with every
    // source length from empty to longer than the buffer.
    for (dlen = 0; dlen < BNDLEN; dlen++) {
        memcpy(d, dst, dlen);
        d[dlen] = '\0';
        for (slen = 0; slen < (int)sizeof(src); slen++) {
            memcpy(s, src, slen);
            s[slen] = '\0';
            n = BNDLEN - 1 - dlen;
            if (slen < n)
              n = slen;
            memcpy(expect, dst, dlen);
            memcpy(expect + dlen, src, n);
            expect[dlen + n] = '\0';

            bndinit(d);
            r = ckstrncat(bndbuf, s, BNDLEN);
            ck_assert_int_eq(r, n);
            ck_assert_mem_eq(bndbuf, expect, dlen + n + 1);
            bndcheck(dlen + n + 1);
        }
    }

    // A dest string that already exceeds len is unchanged.
    bndinit("ABCDEFG");
    ck_assert_int_eq(ckstrncat(bndbuf, "abc", 4), 0);
    ck_assert_str_eq(bndbuf, "ABCDEFG");
    bndcheck(8);

    // A length of 0 or less empties dest.
    bndinit("ABC");
    ck_assert_int_eq(ckstrncat(bndbuf, "abc", 0), 0);
    ck_assert_str_eq(bndbuf, "");
    bndcheck(4);
    bndinit("ABC");
    ck_assert_int_eq(ckstrncat(bndbuf, "abc", -1), 0);
    ck_assert_str_eq(bndbuf, "");
    bndcheck(4);
}
END_TEST

/*
  Cases for ckmakmsg() and ckmakxmsg() with a buffer of BNDLEN bytes.
  A NULL expect means that the buffer must not change.
*/
static const struct {
    const char *s[4];
    int r;
    const char *expect;
} msgcases[] = {
    { { "a", "b", "c", "d" }, 4, "abcd" },
    { { "ab", NULL, "", "cd" }, 4, "abcd" },
    { { NULL, NULL, NULL, "a" }, 1, "a" },
    { { "", "", "", "" }, 0, "" },
    { { NULL, NULL, NULL, NULL }, 0, NULL },
    // One piece of BNDLEN - 1, BNDLEN, and BNDLEN + 1 bytes
    { { "abcdefg", NULL, NULL, NULL }, 7, "abcdefg" },
    { { "abcdefgh", NULL, NULL, NULL }, -7, "abcdefg" },
    { { "abcdefghi", NULL, NULL, NULL }, -7, "abcdefg" },
    // The same totals split across pieces
    { { "abcd", "efg", NULL, NULL }, 7, "abcdefg" },
    { { "abcd", "efgh", NULL, NULL }, -7, "abcdefg" },
    { { "abcd", "efghi", NULL, NULL }, -7, "abcdefg" },
    { { "ab", "cd", "ef", "gh" }, -7, "abcdefg" },
    // Pieces after the buffer is full
    { { "abcdefg", "", NULL, "" }, 7, "abcdefg" },
    { { "abcdefg", NULL, "", "h" }, -7, "abcdefg" },
    // A truncated piece ends the message
    { { "abcdefgh", "i", "j", "k" }, -7, "abcdefg" },
};

/* Check bndbuf and the result r against msgcases[i]. */
static void
msgcheck(int i, int r)
{
    ck_assert_msg(r == msgcases[i].r, "case %d returned %d", i, r);
    if (!msgcases[i].expect) {
        bndcheck(0);
        return;
    }
    ck_assert_str_eq(bndbuf, msgcases[i].expect);
    bndcheck((int)strlen(msgcases[i].expect) + 1);
}

START_TEST(test_ckmakmsg)
{
    const char *const *s;
    int i;

    for (i = 0; i < (int)(sizeof(msgcases) / sizeof(msgcases[0])); i++) {
        s = msgcases[i].s;
        bndinit(NULL);
        msgcheck(i, ckmakmsg(bndbuf, BNDLEN, s[0], s[1], s[2], s[3]));
    }

    // A one-byte buffer holds only the NUL.
    bndinit(NULL);
    ck_assert_int_eq(ckmakmsg(bndbuf, 1, "a", "b", NULL, NULL), 0);
    ck_assert_str_eq(bndbuf, "");
    bndcheck(1);

    // No destination, or a length of 0 or less
    ck_assert_int_eq(ckmakmsg(NULL, BNDLEN, "a", "b", "c", "d"), 0);
    bndinit(NULL);
    ck_assert_int_eq(ckmakmsg(bndbuf, 0, "a", "b", "c", "d"), 0);
    ck_assert_int_eq(ckmakmsg(bndbuf, -1, "a", "b", "c", "d"), 0);
    bndcheck(0);
}
END_TEST

START_TEST(test_ckmakxmsg)
{
    const char *const *s;
    int i;

    // The four pieces occupy the first, middle, and last arguments.
    for (i = 0; i < (int)(sizeof(msgcases) / sizeof(msgcases[0])); i++) {
        s = msgcases[i].s;
        bndinit(NULL);
        msgcheck(i, ckmakxmsg(bndbuf, BNDLEN,
                              s[0], NULL, NULL, NULL, s[1], NULL,
                              NULL, s[2], NULL, NULL, NULL, s[3]));
    }

    // All twelve arguments, in order
    bndinit(NULL);
    ck_assert_int_eq(ckmakxmsg(bndbuf, 13, "a", "b", "c", "d", "e", "f",
                               "g", "h", "i", "j", "k", "l"), 12);
    ck_assert_str_eq(bndbuf, "abcdefghijkl");
    bndcheck(13);

    // The last argument does not fit.
    bndinit(NULL);
    ck_assert_int_eq(ckmakxmsg(bndbuf, 12, "a", "b", "c", "d", "e", "f",
                               "g", "h", "i", "j", "k", "l"), -11);
    ck_assert_str_eq(bndbuf, "abcdefghijk");
    bndcheck(12);

    // No destination, or a length of 0 or less
    ck_assert_int_eq(ckmakxmsg(NULL, BNDLEN, "a", "b", "c", "d", "e", "f",
                               "g", "h", "i", "j", "k", "l"), 0);
    bndinit(NULL);
    ck_assert_int_eq(ckmakxmsg(bndbuf, 0, "a", "b", "c", "d", "e", "f",
                               "g", "h", "i", "j", "k", "l"), 0);
    ck_assert_int_eq(ckmakxmsg(bndbuf, -1, "a", "b", "c", "d", "e", "f",
                               "g", "h", "i", "j", "k", "l"), 0);
    bndcheck(0);
}
END_TEST

START_TEST(test_cklower_ckupper)
{
    char str1[] = "Hello World 123!";
    char str2[] = "Hello World 123!";

    cklower(str1);
    ck_assert_str_eq(str1, "hello world 123!");

    ckupper(str2);
    ck_assert_str_eq(str2, "HELLO WORLD 123!");
}
END_TEST

START_TEST(test_chartostr)
{
    ck_assert_str_eq(chartostr(0), "NUL");
    ck_assert_str_eq(chartostr(127), "DEL");
    ck_assert_str_eq(chartostr('A'), "A");
}
END_TEST

START_TEST(test_ckstrcmp)
{
    // Case-sensitive (c != 0)
    ck_assert(ckstrcmp("abc", "abc", -1, 1) == 0);
    ck_assert(ckstrcmp("abc", "abd", -1, 1) < 0);
    ck_assert(ckstrcmp("abd", "abc", -1, 1) > 0);
    ck_assert(ckstrcmp("abc", "ABC", -1, 1) != 0);

    // Case-insensitive (c == 0)
    ck_assert(ckstrcmp("abc", "ABC", -1, 0) == 0);
    ck_assert(ckstrcmp("abc", "AbC", -1, 0) == 0);

    // Length limit (n)
    ck_assert(ckstrcmp("abc", "abd", 2, 1) == 0);
    ck_assert(ckstrcmp("abc", "abd", 3, 1) < 0);

    // NULL pointers are treated as ""
    ck_assert(ckstrcmp(NULL, NULL, -1, 1) == 0);
    ck_assert(ckstrcmp(NULL, "abc", -1, 1) < 0);
    ck_assert(ckstrcmp("abc", NULL, -1, 1) > 0);
}
END_TEST

START_TEST(test_cksplit)
{
    struct stringarray *q;

    // Split basic string with space separator
    q = cksplit(1, 0, "hello world", " ", "ALL", 0, 0, 0, 0);
    ck_assert_int_eq(q->a_size, 2);
    ck_assert_str_eq(q->a_head[1], "hello");
    ck_assert_str_eq(q->a_head[2], "world");

    // Test collapse vs no collapse adjacent separators (n4)
    // Collapse: "hello  world" -> 2 elements
    q = cksplit(1, 0, "hello  world", " ", "ALL", 0, 0, 0, 0);
    ck_assert_int_eq(q->a_size, 2);

    // No collapse (n4 = 1): 3 elements returned, middle is empty
    q = cksplit(1, 0, "hello  world", " ", "ALL", 0, 0, 1, 0);
    ck_assert_int_eq(q->a_size, 3);
    ck_assert_str_eq(q->a_head[1], "hello");
    ck_assert_str_eq(q->a_head[2], "");
    ck_assert_str_eq(q->a_head[3], "world");

    // Test get single word (fc = 0)
    // Get 1st word
    q = cksplit(0, 1, "hello world", " ", "ALL", 0, 0, 0, 0);
    ck_assert_int_eq(q->a_size, 1);
    ck_assert_str_eq(q->a_head[1], "hello");

    // Get 2nd word
    q = cksplit(0, 2, "hello world", " ", "ALL", 0, 0, 0, 0);
    ck_assert_int_eq(q->a_size, 1);
    ck_assert_str_eq(q->a_head[1], "world");

    // Grouping mask (n2): a quoted field containing the separator
    // character is kept as one word, with the delimiters stripped.

    // n2 = 1: quote grouping
    q = cksplit(1, 0, "\"hello world\" foo", " ", "ALL", 1, 0, 0, 0);
    ck_assert_int_eq(q->a_size, 2);
    ck_assert_str_eq(q->a_head[1], "hello world");
    ck_assert_str_eq(q->a_head[2], "foo");

    // n2 = 2: brace grouping
    q = cksplit(1, 0, "{hello world} foo", " ", "ALL", 2, 0, 0, 0);
    ck_assert_int_eq(q->a_size, 2);
    ck_assert_str_eq(q->a_head[1], "hello world");
    ck_assert_str_eq(q->a_head[2], "foo");

    // n2 = 1+2: both delimiters recognized in the same string, the
    // combination xwords() (ckuus5.c) uses for macro arguments.
    q = cksplit(1, 0, "\"a b\" {c d} e", " ", "ALL", 1+2, 0, 0, 0);
    ck_assert_int_eq(q->a_size, 3);
    ck_assert_str_eq(q->a_head[1], "a b");
    ck_assert_str_eq(q->a_head[2], "c d");
    ck_assert_str_eq(q->a_head[3], "e");
}
END_TEST

START_TEST(test_dquote)
{
    char buf[30];
    int r;

    // Spaces present, enough buffer: should quote with double quotes
    ckstrncpy(buf, "hello world", sizeof(buf));
    r = dquote(buf, sizeof(buf), 0);
    ck_assert_int_eq(r, 13);
    ck_assert_str_eq(buf, "\"hello world\"");

    // Spaces present, enough buffer, flag=1: should quote with braces
    ckstrncpy(buf, "hello world", sizeof(buf));
    r = dquote(buf, sizeof(buf), 1);
    ck_assert_int_eq(r, 13);
    ck_assert_str_eq(buf, "{hello world}");

    // Spaces present, NOT enough buffer (len <= k + 2)
    // "hello world" has length 11, k+2 = 13.
    // If len = 12: should not quote and return k = 11.
    ckstrncpy(buf, "hello world", sizeof(buf));
    r = dquote(buf, 12, 0);
    ck_assert_int_eq(r, 11);
    ck_assert_str_eq(buf, "hello world");

    // No spaces: should not quote, but returns k+2 = 7
    ckstrncpy(buf, "hello", sizeof(buf));
    r = dquote(buf, sizeof(buf), 0);
    ck_assert_int_eq(r, 7);
    ck_assert_str_eq(buf, "hello");

    // NULL input
    r = dquote(NULL, 10, 0);
    ck_assert_int_eq(r, 0);
}
END_TEST

START_TEST(test_brstrip)
{
    char buf[64];
    extern int dblquo;

    /* Plain brace stripping */
    ckstrncpy(buf, "{hello}", sizeof(buf));
    ck_assert_str_eq(brstrip(buf), "hello");

    /* A balanced, unescaped brace pair inside the field survives:
       brstrip() only strips the outermost pair, whatever is inside
       it is left alone. */
    ckstrncpy(buf, "{foo {bar} baz}", sizeof(buf));
    ck_assert_str_eq(brstrip(buf), "foo {bar} baz");

    /* Doublequote stripping, with dblquo on (the default) */
    dblquo = 1;
    ckstrncpy(buf, "\"hello\"", sizeof(buf));
    ck_assert_str_eq(brstrip(buf), "hello");

    /* Doublequote stripping disabled: left unstripped */
    dblquo = 0;
    ckstrncpy(buf, "\"hello\"", sizeof(buf));
    ck_assert_str_eq(brstrip(buf), "\"hello\"");
    dblquo = 1;

    /* Escaped closing delimiter: brstrip() only ever looks at the
       very last character to decide whether to strip, so a '}'
       preceded by a backslash there is read as escaped rather than
       a real closer, and the whole string is returned unstripped. */
    ckstrncpy(buf, "{foo\\}", sizeof(buf));
    ck_assert_str_eq(brstrip(buf), "{foo\\}");

    /* Unbalanced opening delimiter: no matching closer at the end,
       so the original string comes back untouched. */
    ckstrncpy(buf, "{foo", sizeof(buf));
    ck_assert_str_eq(brstrip(buf), "{foo");

    /* NULL input */
    ck_assert_str_eq(brstrip(NULL), "");
}
END_TEST

START_TEST(test_untabify)
{
    char dest[100];
    int r;

    // Basic string without tabs
    r = untabify("hello", dest, sizeof(dest));
    ck_assert_int_eq(r, 0);
    ck_assert_str_eq(dest, "hello");

    // Tab at start
    r = untabify("\tworld", dest, sizeof(dest));
    ck_assert_int_eq(r, 0);
    ck_assert_str_eq(dest, "        world"); // 8 spaces + "world"

    // Tab in middle
    r = untabify("a\tb", dest, sizeof(dest));
    ck_assert_int_eq(r, 0);
    ck_assert_str_eq(dest, "a       b"); // "a" + 7 spaces + "b"

    // String exceeding max limit (causes truncation)
    r = untabify("hello", dest, 5);
    ck_assert_int_eq(r, -1);
    ck_assert_str_eq(dest, "hell");
}
END_TEST

START_TEST(test_ckoptsubst)
{
    char buf[20];
    char opts[40];
    int r;

    // %s placeholder: value substituted in place
    ckstrncpy(opts, "-e %s", sizeof(opts));
    r = ckoptsubst(opts, "file.txt", buf, sizeof(buf));
    ck_assert_int_eq(r, 1);
    ck_assert_str_eq(buf, "-e file.txt");

    // %s in the middle, with a trailing suffix preserved
    ckstrncpy(opts, "-e %s --readonly", sizeof(opts));
    r = ckoptsubst(opts, "f", buf, sizeof(buf));
    ck_assert_int_eq(r, 1);
    ck_assert_str_eq(buf, "-e f --readonly");

    // No %s placeholder: value appended after a space
    ckstrncpy(opts, "-e", sizeof(opts));
    r = ckoptsubst(opts, "file.txt", buf, sizeof(buf));
    ck_assert_int_eq(r, 1);
    ck_assert_str_eq(buf, "-e file.txt");

    // Empty opts: value appended after a leading space
    ckstrncpy(opts, "", sizeof(opts));
    r = ckoptsubst(opts, "file.txt", buf, sizeof(buf));
    ck_assert_int_eq(r, 1);
    ck_assert_str_eq(buf, " file.txt");

    // Value itself contains %n / %s: must NOT be interpreted as a
    // format string -- this is the vulnerability being regression
    // tested.  It should be copied verbatim.
    ckstrncpy(opts, "-e %s", sizeof(opts));
    r = ckoptsubst(opts, "%n%s%x", buf, sizeof(buf));
    ck_assert_int_eq(r, 1);
    ck_assert_str_eq(buf, "-e %n%s%x");

    // opts containing stray %n must not be interpreted either --
    // it should pass through literally in the non-%s portions.
    ckstrncpy(opts, "%n-%s", sizeof(opts));
    r = ckoptsubst(opts, "f", buf, sizeof(buf));
    ck_assert_int_eq(r, 1);
    ck_assert_str_eq(buf, "%n-f");

    // Combined length too long for buf: buf must be left untouched,
    // and opts must not be corrupted by the failed attempt.
    ckstrncpy(buf, "UNTOUCHED", sizeof(buf));
    ckstrncpy(opts, "this-is-a-long-option %s", sizeof(opts));
    r = ckoptsubst(opts, "also-a-fairly-long-value", buf, sizeof(buf));
    ck_assert_int_eq(r, 0);
    ck_assert_str_eq(buf, "UNTOUCHED");
    ck_assert_str_eq(opts, "this-is-a-long-option %s");
}
END_TEST

Suite *strings_suite(void)
{
    Suite *s;
    TCase *tc_core;

    s = suite_create("Kermit Strings Unit Tests");
    tc_core = tcase_create("Core");

    tcase_add_test(tc_core, test_ckstrncpy);
    tcase_add_test(tc_core, test_ckstrncat);
    tcase_add_test(tc_core, test_ckstrncpy_bounds);
    tcase_add_test(tc_core, test_ckstrncat_bounds);
    tcase_add_test(tc_core, test_ckmakmsg);
    tcase_add_test(tc_core, test_ckmakxmsg);
    tcase_add_test(tc_core, test_cklower_ckupper);
    tcase_add_test(tc_core, test_chartostr);
    tcase_add_test(tc_core, test_ckstrcmp);
    tcase_add_test(tc_core, test_cksplit);
    tcase_add_test(tc_core, test_dquote);
    tcase_add_test(tc_core, test_brstrip);
    tcase_add_test(tc_core, test_untabify);
    tcase_add_test(tc_core, test_ckoptsubst);

    suite_add_tcase(s, tc_core);
    return s;
}

int main(void)
{
    int number_failed;
    Suite *s;
    SRunner *sr;

    s = strings_suite();
    sr = srunner_create(s);

    srunner_run_all(sr, CK_NORMAL);
    number_failed = srunner_ntests_failed(sr);
    srunner_free(sr);
    return (number_failed == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
