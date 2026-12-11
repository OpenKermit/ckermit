/*
  fakeshadow.c: LD_PRELOAD library that lets an IKSD log in one user
  without root access.

  FAKESHADOW_USER names the user.  FAKESHADOW_PASS is the password.
  FAKESHADOW_HOME, when set, is the user's home directory.

  getpwnam() returns the user's entry with pw_dir set to
  FAKESHADOW_HOME.  FAKESHADOW_ALIAS, when set, is a second name for
  the same entry.  getpwnam() returns other entries unchanged.

  FAKESHADOW_FTP_HOME, when set, provides an "ftp" account for anonymous
  logins.  getpwnam("ftp") returns the user's entry with pw_name set to
  "ftp" and pw_dir set to FAKESHADOW_FTP_HOME.  getspnam("ftp") returns
  a locked entry.  chroot() changes to the named directory instead of
  changing the root.  IKSD can then run an anonymous login without root
  access.

  FAKESHADOW_SYSLOG, when set, names a log file.  syslog(),
  __syslog_chk(), __syslogieee128() and __syslog_chkieee128() append
  each message to that file as one line instead of sending the message
  to the system log.

  fopen() and fopen64() open FAKESHADOW_IKSDCONF, when set, in place of
  FAKESHADOW_IKSDPATH.  FAKESHADOW_IKSDPATH is the IKSD configuration
  file path built into wermit.  So a test can give an IKSD a
  configuration file.

  getspnam() returns an entry for that user, or for FAKESHADOW_ALIAS,
  that holds crypt(FAKESHADOW_PASS) with a fixed SHA-512 salt.  It
  returns NULL for any other name.

  pam_authenticate() asks for the password through the application's
  conversation function and accepts the user when the answer matches.
  pam_acct_mgmt() accepts that user.  Both refuse any other user.

  Build: cc -shared -fPIC -o fakeshadow.so fakeshadow.c -lcrypt -lpam -ldl
*/
#define _GNU_SOURCE
#include <dlfcn.h>
#include <unistd.h>
#include <pwd.h>
#include <stdarg.h>
#include <shadow.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <crypt.h>
#include <security/pam_appl.h>

/* Return the path to open in place of path. */
static const char *
conf_path(const char *path)
{
    const char *conf = getenv("FAKESHADOW_IKSDCONF");
    const char *real = getenv("FAKESHADOW_IKSDPATH");

    if (conf && real && path && strcmp(path, real) == 0)
        return conf;
    return path;
}

FILE *
fopen(const char *path, const char *mode)
{
    static FILE *(*real)(const char *, const char *);

    if (!real)
        real = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT,
                                                            "fopen");
    return real ? real(conf_path(path), mode) : NULL;
}

FILE *
fopen64(const char *path, const char *mode)
{
    static FILE *(*real)(const char *, const char *);

    if (!real)
        real = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT,
                                                            "fopen64");
    return real ? real(conf_path(path), mode) : NULL;
}

struct passwd *
getpwnam(const char *name)
{
    static struct passwd pw;
    static struct passwd *(*real)(const char *);
    const char *user = getenv("FAKESHADOW_USER");
    const char *home = getenv("FAKESHADOW_HOME");
    const char *alias = getenv("FAKESHADOW_ALIAS");
    const char *ftp_home = getenv("FAKESHADOW_FTP_HOME");
    struct passwd *p;

    if (!real)
        real = (struct passwd *(*)(const char *))dlsym(RTLD_NEXT,
                                                      "getpwnam");
    if (!real)
        return NULL;
    if (name && user && ftp_home && strcmp(name, "ftp") == 0) {
        if (!(p = real(user)))
            return NULL;
        pw = *p;
        pw.pw_name = (char *)"ftp";
        pw.pw_dir = (char *)ftp_home;
        return &pw;
    }
    if (name && user && home && alias && strcmp(name, alias) == 0) {
        if (!(p = real(user)))
            return NULL;
        pw = *p;
        pw.pw_name = (char *)alias;
        pw.pw_dir = (char *)home;
        return &pw;
    }
    p = real(name);
    if (!p || !user || !home || strcmp(name, user) != 0)
        return p;
    pw = *p;
    pw.pw_dir = (char *)home;
    return &pw;
}

struct spwd *
getspnam(const char *name)
{
    static struct spwd sp;
    const char *user = getenv("FAKESHADOW_USER");
    const char *pass = getenv("FAKESHADOW_PASS");
    const char *alias = getenv("FAKESHADOW_ALIAS");
    char *hash;

    if (name && getenv("FAKESHADOW_FTP_HOME") && strcmp(name, "ftp") == 0) {
        memset(&sp, 0, sizeof(sp));
        sp.sp_namp = (char *)name;
        sp.sp_pwdp = (char *)"*";
        sp.sp_lstchg = -1;
        sp.sp_min = -1;
        sp.sp_max = -1;
        sp.sp_warn = -1;
        sp.sp_inact = -1;
        sp.sp_expire = -1;
        return &sp;
    }
    if (!name || !user || !pass)
        return NULL;
    if (strcmp(name, user) != 0 && (!alias || strcmp(name, alias) != 0))
        return NULL;
    hash = crypt(pass, "$6$ckermittest$");
    if (!hash)
        return NULL;
    memset(&sp, 0, sizeof(sp));
    sp.sp_namp = (char *)name;
    sp.sp_pwdp = hash;
    sp.sp_lstchg = -1;
    sp.sp_min = -1;
    sp.sp_max = -1;
    sp.sp_warn = -1;
    sp.sp_inact = -1;
    sp.sp_expire = -1;
    return &sp;
}

int
chroot(const char *path)
{
    static int (*real)(const char *);

    if (getenv("FAKESHADOW_FTP_HOME"))
        return chdir(path);
    if (!real)
        real = (int (*)(const char *))dlsym(RTLD_NEXT, "chroot");
    return real ? real(path) : -1;
}

/* Write a formatted message to FAKESHADOW_SYSLOG or vsyslog(). */
static void
log_message(int pri, const char *fmt, va_list ap)
{
    static void (*real)(int, const char *, va_list);
    const char *path = getenv("FAKESHADOW_SYSLOG");
    FILE *f;

    if (path) {
        if ((f = fopen(path, "a")) != NULL) {
            vfprintf(f, fmt, ap);
            fputc('\n', f);
            fclose(f);
        }
        return;
    }
    if (!real)
        real = (void (*)(int, const char *, va_list))dlsym(RTLD_NEXT,
                                                         "vsyslog");
    if (real)
        real(pri, fmt, ap);
}

/*
 * Each syslog entry point takes its symbol name from an asm label.
 * glibc headers rename syslog() and __syslog_chk() under
 * _FORTIFY_SOURCE and under the IEEE-128 long double ABI.  The asm
 * labels give fakeshadow.so the same four symbols under every compiler
 * setting.
 *
 * A fortified binary imports __syslog_chk instead of syslog.  On
 * ppc64le, a binary built for the IEEE-128 long double ABI imports
 * __syslogieee128 or __syslog_chkieee128.  Binaries on other platforms
 * do not import the ieee128 symbols.
 */
void fs_syslog(int pri, const char *fmt, ...) __asm__("syslog");
void fs_syslog_chk(int pri, int flag, const char *fmt, ...)
    __asm__("__syslog_chk");
void fs_syslog_ieee128(int pri, const char *fmt, ...)
    __asm__("__syslogieee128");
void fs_syslog_chk_ieee128(int pri, int flag, const char *fmt, ...)
    __asm__("__syslog_chkieee128");

void
fs_syslog(int pri, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    log_message(pri, fmt, ap);
    va_end(ap);
}

void
fs_syslog_chk(int pri, int flag, const char *fmt, ...)
{
    va_list ap;

    (void)flag;
    va_start(ap, fmt);
    log_message(pri, fmt, ap);
    va_end(ap);
}

void
fs_syslog_ieee128(int pri, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    log_message(pri, fmt, ap);
    va_end(ap);
}

void
fs_syslog_chk_ieee128(int pri, int flag, const char *fmt, ...)
{
    va_list ap;

    (void)flag;
    va_start(ap, fmt);
    log_message(pri, fmt, ap);
    va_end(ap);
}

/* Return 1 if the PAM user is FAKESHADOW_USER. */
static int
pam_user_ok(pam_handle_t *pamh)
{
    const void *item = NULL;
    const char *user = getenv("FAKESHADOW_USER");

    if (!user || pam_get_item(pamh, PAM_USER, &item) != PAM_SUCCESS ||
        !item)
        return 0;
    return strcmp((const char *)item, user) == 0;
}

int
pam_authenticate(pam_handle_t *pamh, int flags)
{
    const void *item = NULL;
    const struct pam_conv *conv;
    struct pam_message msg;
    const struct pam_message *msgp = &msg;
    struct pam_response *resp = NULL;
    const char *pass = getenv("FAKESHADOW_PASS");
    int ok;

    (void)flags;
    if (!pass || !pam_user_ok(pamh))
        return PAM_AUTH_ERR;
    if (pam_get_item(pamh, PAM_CONV, &item) != PAM_SUCCESS || !item)
        return PAM_AUTH_ERR;
    conv = (const struct pam_conv *)item;
    msg.msg_style = PAM_PROMPT_ECHO_OFF;
    msg.msg = "Password: ";
    if (conv->conv(1, &msgp, &resp, conv->appdata_ptr) != PAM_SUCCESS ||
        !resp)
        return PAM_AUTH_ERR;
    ok = resp[0].resp && strcmp(resp[0].resp, pass) == 0;
    free(resp[0].resp);
    free(resp);
    return ok ? PAM_SUCCESS : PAM_AUTH_ERR;
}

int
pam_acct_mgmt(pam_handle_t *pamh, int flags)
{
    (void)flags;
    return pam_user_ok(pamh) ? PAM_SUCCESS : PAM_PERM_DENIED;
}
