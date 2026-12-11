char *cksslv = "SSL/TLS support, 11.1.515 30 Oct 2026";
/*
  C K _ S S L . C --  OpenSSL Interface for C-Kermit

  Copyright (C) 1985, 2023,
    Trustees of Columbia University in the City of New York.
  Copyright (C) 2026, John Goerzen.
    All rights reserved.  See the C-Kermit COPYING.TXT file or the
    copyright text in the ckcmai.c module for disclaimer and permissions.

    Authors:  Jeffrey E Altman (jaltman@secure-endpoints.com)
               Secure Endpoints Inc., New York City
              David Goodwin, New Zealand
              John Goerzen (jgoerzen@complete.org)
                Open Kermit Project, Kansas.

  Provides:

  . Telnet Auth SSL option compatible with Tim Hudson's hack.
  . Telnet START_TLS option
  . Configuration of certificate and key files
  . Certificate verification and revocation list checks
  . Client certificate to user id routine

  Note: This code is written to be compatible with OpenSSL 0.9.6[abcdefgh]
  and 0.9.7 beta 5 and later, and (since July 2012) 1.0.x.
  It will also compile with version 0.9.5 although that is discouraged
  due to security weaknesses in that release.

$NetBSD: patch-ab,v 1.8 2020/04/08 15:22:07 rhialto Exp $

- Update for openssl 1.1.1e.
- Kermit tries to keep SSL and TLS contexts (since in old openssl, the
  *v23* methods were not version-flexible enough). Now after simplification
  there is lots of duplicate code left over that could be simplified more.

  Adapted for LibreSSL by Bernard Spil, December 2015 (search "Spil")

July 2026 notes: This code was previously updated for OpenSSL 3.x.  Ancient
OpenSSL code paths, to the extent they remain, are untested by the new CI.
The comments above may be dated. I also added IPv6 support and made security
hardening changes. - jgoerzen

October 2026 notes: Removed support for OpenSSL older than 1.0.2.  Added
TLS 1.2 default minimum version, X509_check_host() certificate verification,
SNI, and cipher and certificate checks.  - jgoerzen
*/

#ifndef NOSSL
#include "ckcsym.h"
#include "ckcdeb.h"

#ifdef CK_SSL
#include "ckcnet.h"
#include "ckuath.h"

#include <stdlib.h>
#include <string.h>
#ifdef UNIX
#include <netinet/in.h>
#ifndef FREEBSD4
#include <arpa/inet.h>
#endif /* FREEBSD4 */
#endif /* UNIX */

#ifdef DEC_TCPIP
#include <time.h>
#include <inet.h>
#endif /* DEC_TCPIP */

#ifdef OS2
extern char exedir[];
#ifdef NT
char * GetAppData(int);
#endif
#endif /* OS2 */

extern int quiet;                       /* fdc - Mon Nov 28 11:44:15 2005 */

static int ssl_installed = 1;
#endif /* CK_SSL */

#ifdef SSHBUILTIN
#include "ckossh.h"
#endif /* SSHBUILTIN */

int
ck_ssh_is_installed()
{
#ifdef SSHBUILTIN
#ifdef SSH_DLL
    return ssh_avail();
#else /* SSH_DLL */
    return(1);
#endif /* SSH_DLL */
#else  /* SSHBUILTIN */
    return(0);
#endif /* SSHBUILTIN */
}

int
#ifdef CK_ANSIC
ck_ssleay_is_installed(void)
#else
ck_ssleay_is_installed()
#endif
{
#ifdef CK_SSL
#ifdef SSLDLL
#ifdef NT
    extern HINSTANCE hSSL, hCRYPTO;
#else /* NT */
    extern HMODULE hSSL, hCRYPTO;
#endif /* NT */
    debug(F111,"ck_ssleay_is_installed","hSSL",hSSL);
    debug(F111,"ck_ssleay_is_installed","hCRYPTO",hCRYPTO);
    return(ssl_installed && (hSSL != NULL) && (hCRYPTO != NULL));
#else /* SSLDLL */
    return(ssl_installed);
#endif /* SSLDLL */
#else /* CK_SSL */
    return(0);
#endif /* CK_SSL */
}

#ifdef CK_SSL
#include "ckcker.h"
#include "ckucmd.h"                             /* For struct keytab */
#include "ckctel.h"
#include "ck_ssl.h"
#ifdef UNIX
#include <pwd.h>                    /* Password file for home directory */
#endif /* UNIX */
#ifdef OS2
#include <process.h>
#endif /* OS2 */
#ifdef OS2ONLY
#include "ckotcp.h"
#endif /* OS2ONLY */

#include "ckuusr.h"                     /* struct mtab */
#include "ckcfnp.h"                     /* Prototypes */

#ifdef SSLDLL
int ssl_finished_messages = 0;
#else /* SSLDLL */
int ssl_finished_messages = 1;
#endif /* SSLDLL */

/* Compatibility helpers follow. Avoid using deprecated accessors when
 * possible; adapters below return owned references using non-deprecated
 * APIs where available.
 */

static int auth_ssl_valid = 0;
static char *auth_ssl_name = 0;    /* this holds the oneline name */
char ssl_err[SSL_ERR_BFSZ]="";

BIO *bio_err=NULL;

/*
  Read the text queued in b into buf, a buffer of size bytes, and
  terminate it.  Text that does not fit is discarded, so it cannot
  appear in a later read.  Returns the number of bytes stored.
*/
int
ck_bio_gets(BIO * b, char * buf, int size)
{
    int len;

    len = BIO_read(b, buf, size - 1);
    if (len < 0)
      len = 0;
    buf[len] = '\0';
    (VOID) BIO_reset(b);
    return(len);
}
X509_STORE *crl_store = NULL;

/* Replacement helpers for deprecated OpenSSL APIs (OpenSSL 3.0+)
 * - X509_NAME_oneline is deprecated; provide helpers that use
 *   X509_NAME_print_ex and a memory BIO to produce equivalent strings.
 * - Use these helpers throughout the file instead of the deprecated call.
 */
#ifndef XN_FLAG_RFC2253
#define XN_FLAG_RFC2253 0
#endif

static char *
x509_name_oneline_alloc(X509_NAME *name)
{
    BIO *bio = BIO_new(BIO_s_mem());
    char *ret = NULL;
    BUF_MEM *bptr = NULL;

    if (!bio)
        return NULL;

    /* Use RFC2253 style by default when available */
    if (X509_NAME_print_ex(bio, name, 0, XN_FLAG_RFC2253) < 0) {
        BIO_free(bio);
        return NULL;
    }

    BIO_get_mem_ptr(bio, &bptr);
    if (bptr && bptr->length > 0) {
        ret = (char *)malloc((size_t)bptr->length + 1);
        if (ret) {
            memcpy(ret, bptr->data, (size_t)bptr->length);
            ret[bptr->length] = '\0';
        }
    }
    BIO_free(bio);
    return ret;
}

static int
x509_name_oneline_buf(X509_NAME *name, char *buf, int sz)
{
    char *s = x509_name_oneline_alloc(name);
    int len = 0;

    if (!buf || sz <= 0) {
        free(s);
        return 0;
    }
    if (!s) {
        buf[0] = '\0';
        return 0;
    }
    strncpy(buf, s, (size_t) (sz > 0 ? sz - 1 : 0));
    buf[sz - 1] = '\0';
    len = (int)strlen(buf);
    free(s);
    return len;
}

#ifndef NOFTP
#ifndef SYSFTP
SSL *ssl_ftp_con             = NULL;
SSL_CTX *ssl_ftp_ctx         = NULL;
SSL *ssl_ftp_data_con        = NULL;
int ssl_ftp_active_flag      = 0;
int ssl_ftp_data_active_flag = 0;
#endif /* SYSFTP */
#endif /* NOFTP */

#ifndef NOHTTP
SSL *tls_http_con            = NULL;
SSL_CTX *tls_http_ctx        = NULL;
int tls_http_active_flag     = 0;
int ssl_http_initialized = 0;
#endif /* NOHTTP */

SSL_CTX *ssl_ctx = NULL;
SSL *ssl_con = NULL;
int ssl_debug_flag = 0;
int ssl_verbose_flag = 0;
int ssl_only_flag = 0;
int ssl_raw_flag = 0;
int ssl_active_flag = 0;
int ssl_verify_flag = SSL_VERIFY_PEER;
int ssl_certsok_flag = 0;
char *ssl_rsa_cert_file = NULL;
char *ssl_rsa_cert_chain_file = NULL;
char *ssl_rsa_key_file = NULL;
char *ssl_dsa_cert_file = NULL;
char *ssl_dsa_cert_chain_file = NULL;
char *ssl_dsa_key_file = NULL;
char *ssl_crl_file = NULL;
char *ssl_crl_dir = NULL;
char *ssl_verify_file = NULL;
char *ssl_verify_dir = NULL;
char *ssl_dh_param_file = NULL;
char *ssl_cipher_list = NULL;
char *ssl_groups_list = NULL;           /* NULL: library default */
int ssl_min_version = DEFAULT_MIN_VERSION;
char *ssl_rnd_file = NULL;

/*
  SET AUTHENTICATION { SSL, TLS } CERTIFICATE entries.  Entries 0
  through ssl_cert_count - 1 are in use.  A NULL entry in
  ssl_cert_key_files means the private key is in the certificate file.
*/
char *ssl_cert_files[SSL_MAX_CERTS];
char *ssl_cert_key_files[SSL_MAX_CERTS];
int ssl_cert_count = 0;

SSL_CTX *tls_ctx = NULL;
SSL *tls_con = NULL;
int tls_only_flag = 0;
int tls_raw_flag = 0;
int tls_active_flag = 0;

int ssl_initialized = 0;
int ssl_verify_depth = -1; /* used to track depth in verify routines */

/* Set when a raw SSL handshake begun inside the AUTHENTICATION option's SSL
   type fails and the connection has already been closed because of it.  There
   is no fallback within the connection.  Once set, we won't offer or accept the
   SSL authentication type again for the rest of this connection attempt.
   cx_net() clears it at the start of each new SET HOST, so a later connection
   attempt, even to the same server, gets to try the SSL authentication type
   again. */
int ssl_auth_failed_flag = 0;

/* compile this set to 1 to negotiate SSL/TLS but not actually start it */
int ssl_dummy_flag=0;

extern int inserver;
extern int debses;
extern int accept_complete;
extern char szHostName[], szUserNameRequested[], szUserNameAuthenticated[];
extern char szTlsHostName[];

_PROTOTYP(int X509_to_user,(X509 *, char *, int));

static int verbosity = 0;               /* Message control */
/*
  Ask whether to continue after a problem with the server certificate.
  Pass preface and prompt to uq_ok().  Return 1 when the user answers
  Yes.  Return 0 for No, end of input, or an error.
*/
static int
ssl_confirm(char * preface, char * prompt)
{
    return(uq_ok(preface, prompt, 3, NULL, 0) == 1);
}

static VOID
setverbosity() {
    verbosity = ssl_verbose_flag;
    if (quiet) verbosity = 0;
}

int
#ifdef CK_ANSIC
ssl_server_verify_callback(int ok, X509_STORE_CTX * ctx)
#else /* CK_ANSIC */
ssl_server_verify_callback(ok, ctx)
int ok;
X509_STORE_CTX *ctx;
#endif /* CK_ANSIC */
{
    static char *saved_subject=NULL;
    char *subject=NULL, *issuer=NULL;
    int depth,error;
    X509 *xs = NULL;

    if ( ssl_certsok_flag )
        return(1);

    setverbosity();

    error=X509_STORE_CTX_get_error(ctx);
    depth=X509_STORE_CTX_get_error_depth(ctx);
    xs=X509_STORE_CTX_get_current_cert(ctx);

    if (depth==0) {
        /* clear things */
        if (saved_subject!=NULL) {
            free(saved_subject);
            saved_subject=NULL;
        }
        if (auth_ssl_name!=NULL) {
            free(auth_ssl_name);
            auth_ssl_name=NULL;
        }
    }


    if (ssl_debug_flag && !inserver) {
        printf("ssl:server_verify_callback:depth=%d ok=%d err=%d-%s\r\n",
            depth,ok,error,X509_verify_cert_error_string(error));
    }

    /* first thing is to have a meaningful name for the current
     * certificate that is being verified ... and if we cannot
     * determine that then something is seriously wrong!
     */
    {
        char *tmp = x509_name_oneline_alloc(X509_get_subject_name(xs));
        makestr(&subject, tmp);
        if (tmp) free(tmp);
    }
    {
        char *tmp = x509_name_oneline_alloc(X509_get_issuer_name(xs));
        makestr(&issuer, tmp);
        if (tmp) free(tmp);
    }
    if (!subject || !subject[0] || !issuer || !issuer[0]) {
        ok = 0;
        goto return_time;
    }

    if (verbosity && !inserver && depth != ssl_verify_depth) {
        printf("[%d] Certificate Subject:\r\n%s\r\n",depth,subject);
        printf("[%d] Certificate Issuer:\r\n%s\r\n",depth,issuer);
        ssl_verify_depth = depth;
    }

    /* make sure that the certificate that has been presented */
    /* has not been revoked (if we have been given a CRL.     */
    ok =  ssl_verify_crl(ok, ctx);

    /* if we have any form of error in secure mode we reject the connection */
    if (error!=X509_V_OK) {
        if (inserver) {
#ifdef CKSYSLOG
            if (ckxsyslog >= SYSLG_LI && ckxlogging) {
                cksyslog(SYSLG_LI, 0,
                          "X.509 Certificate verify failure",
                          subject,
                          X509_verify_cert_error_string(error)
                          );
            }
#endif /* CKSYSLOG */

        } else {
            if ( ssl_verify_flag &
                 (SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT))
                printf("Error: ");
            else
                printf("Warning: ");
            switch (error) {
            case X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT:
                printf("Certificate is self signed.\r\n");
                break;
            case X509_V_ERR_CERT_HAS_EXPIRED:
                printf("Certificate has expired.\r\n");
                break;
            case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY:
                printf(
  "Certificate issuer's certificate isn't available locally.\r\n");
                break;
            case X509_V_ERR_UNABLE_TO_VERIFY_LEAF_SIGNATURE:
                printf("Unable to verify leaf signature.\r\n");
                break;
            case X509_V_ERR_CERT_REVOKED:
                printf("Certificate revoked.\r\n");
                break;
            default:
                printf("Error %d while verifying certificate.\r\n",
                       error);
                break;
            }
        }
        ok = !(ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT);
    } else {
        /* if we got all the way to the top of the tree then
         * we *can* use this certificate for a username to
         * match ... in all other cases we must not!
         */
        auth_ssl_name = saved_subject;
        saved_subject = NULL;
    }

  return_time:

    /* save the name if at least the first level is okay */
    if (depth == 0 && ok)
        makestr(&saved_subject,subject);

    /* clean up things */
    if (subject!=NULL)
        free(subject);
    if (issuer!=NULL)
        free(issuer);

    return ok;
}

int
#ifdef CK_ANSIC
ssl_client_verify_callback(int ok, X509_STORE_CTX * ctx)
#else
ssl_client_verify_callback(ok, ctx)
int ok;
X509_STORE_CTX *ctx;
#endif
{
    char subject[256]="", issuer[256]="";
    int depth, error, len;
    X509 *xs;

    setverbosity();

    xs=X509_STORE_CTX_get_current_cert(ctx);
    error=X509_STORE_CTX_get_error(ctx);
    depth=X509_STORE_CTX_get_error_depth(ctx);

    if ( ssl_debug_flag )
        printf("ssl:client_verify_callback:depth=%d ok=%d err=%d-%s\r\n",
                depth,ok,error,X509_verify_cert_error_string(error));

    if ( ssl_certsok_flag ) {
        ok = 1;
    }

    /* first thing is to have a meaningful name for the current
     * certificate that is being verified ... and if we cannot
     * determine that then something is seriously wrong!
     */
#ifdef XN_FLAG_SEP_MULTILINE
    X509_NAME_print_ex(bio_err,X509_get_subject_name(xs),4,
                        XN_FLAG_SEP_MULTILINE);
    len = ck_bio_gets(bio_err,subject,256);
    if (!subject[0]) {
        ERR_print_errors(bio_err);
        len = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
        uq_ok("X.509 Subject Name unavailable", ssl_err, 1, NULL, 0);
        ok=0;
        goto return_time;
    }

    X509_NAME_print_ex(bio_err,X509_get_issuer_name(xs),4,
                        XN_FLAG_SEP_MULTILINE);
    len = ck_bio_gets(bio_err,issuer,256);
    if (!issuer[0]) {
        ERR_print_errors(bio_err);
        len = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
        uq_ok("X.509 Issuer Name unavailable", ssl_err, 1, NULL, 0);
        ok=0;
        goto return_time;
    }
#else /* XN_FLAG_SEP_MULTILINE */
    x509_name_oneline_buf(X509_get_subject_name(xs), subject, 256);
    if (!subject[0]) {
        int len;
        ERR_print_errors(bio_err);
        len = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
        uq_ok("X.509 Subject Name unavailable", ssl_err, 1, NULL, 0);
        ok=0;
        goto return_time;
    }

    x509_name_oneline_buf(X509_get_issuer_name(xs), issuer, 256);
    if (!issuer[0]) {
        int len;
        ERR_print_errors(bio_err);
        len = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
        uq_ok("X.509 Issuer Name unavailable", ssl_err, 1, NULL, 0);
        ok=0;
        goto return_time;
    }
#endif /* XN_FLAG_SEP_MULTILINE */

    if (verbosity && depth != ssl_verify_depth) {
        printf("[%d] Certificate Subject:\r\n%s\r\n",depth,subject);
        printf("[%d] Certificate Issuer:\r\n%s\r\n",depth,issuer);
        ssl_verify_depth = depth;
    }

    ok = ssl_verify_crl(ok, ctx);
    /* Refresh error in case ssl_verify_crl() set a CRL error on ctx. */
    error = X509_STORE_CTX_get_error(ctx);

    if ( !ok ) {
        char prefix[1024];
        /* if the server is using a self signed certificate then
         * we need to decide if that is good enough for us to
         * accept ...
         */

        switch ( error ) {
        case X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT: {
            if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                /* make 100% sure that in secure more we drop the
                 * connection if the server does not have a
                 * real certificate!
                 */
                ckmakxmsg(prefix,1024,
                           "Error: Server has a self-signed certificate\n",
                           "[",ckitoa(depth),"] Certificate Subject=\n",subject,
                           "\n[",ckitoa(depth),"] Certificate Issuer=\n",issuer,
                           NULL,NULL,NULL);

                uq_ok(prefix, "Rejecting Connection", 1, NULL, 0);

                /* sometimes it is really handy to be able to debug things
                * and still get a connection!
                */
                if (ssl_debug_flag) {
                    printf("SSL: debug -> ignoring cert required!\r\n");
                    ok=1;
                } else {
                    ok=0;
                }
                goto return_time;
            } else if (ssl_verify_flag != SSL_VERIFY_NONE) {
                ckmakxmsg(prefix,1024,
                           "Warning: Server has a self-signed certificate\n",
                           "[",ckitoa(depth),"] Certificate Subject=\n",subject,
                           "\n[",ckitoa(depth),"] Certificate Issuer=\n",issuer,
                           NULL,NULL,NULL);

                ok = ssl_confirm(prefix, "Continue? (Y/N) ");
                goto return_time;
            }
            break;
        }
        case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT:
            if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                /* make 100% sure that in secure more we drop the
                 * connection if the server does not have a
                 * real certificate!
                 */
                ckmakxmsg(prefix,1024,
                           "Error: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Issuer=\n",issuer,
                           NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL);
                uq_ok(prefix, "Rejecting Connection", 1, NULL, 0);

                /* sometimes it is really handy to be able to debug things
                * and still get a connection!
                */
                if (ssl_debug_flag) {
                    printf("SSL: debug -> ignoring cert required!\r\n");
                    ok=1;
                } else {
                    ok=0;
                }
                goto return_time;
            } else if (ssl_verify_flag != SSL_VERIFY_NONE) {
                ckmakxmsg(prefix,1024,
                           "Warning: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Issuer=\n",issuer,
                           NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL);
                ok = ssl_confirm(prefix, "Continue (Y/N)");
                goto return_time;
            }
            break;
        case X509_V_ERR_CERT_NOT_YET_VALID:
        case X509_V_ERR_ERROR_IN_CERT_NOT_BEFORE_FIELD:
            if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                int len1;
                /* make 100% sure that in secure more we drop the
                 * connection if the server does not have a
                 * real certificate!
                 */
                ASN1_TIME_print(bio_err,X509_get_notBefore(xs));
                len1 = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
                ckmakxmsg(prefix,1024,
                           "Error: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Subject=\n",subject,
                           "\nnotBefore=",ssl_err,
                           NULL,NULL,NULL,NULL,NULL,NULL);
                uq_ok(prefix, "Rejecting Connection", 1, NULL, 0);
                /* sometimes it is really handy to be able to debug things
                * and still get a connection!
                */
                if (ssl_debug_flag) {
                    printf("SSL: debug -> ignoring cert required!\r\n");
                    ok=1;
                } else {
                    ok=0;
                }
                goto return_time;
            } else if (ssl_verify_flag != SSL_VERIFY_NONE) {
                int len2;
                ASN1_TIME_print(bio_err,X509_get_notBefore(xs));
                len2 = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
                ckmakxmsg(prefix,1024,
                           "Warning: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Subject=\n",subject,
                           "\n    notBefore=",ssl_err,
                           NULL,NULL,NULL,NULL,NULL,NULL);
                ok = ssl_confirm(prefix, "Continue (Y/N)");
            }
            break;
        case X509_V_ERR_CERT_HAS_EXPIRED:
        case X509_V_ERR_ERROR_IN_CERT_NOT_AFTER_FIELD:
            if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                int len3;
                /* make 100% sure that in secure more we drop the
                 * connection if the server does not have a
                 * real certificate!
                 */
                ASN1_TIME_print(bio_err,X509_get_notAfter(xs));
                len3 = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);

                ckmakxmsg(prefix,1024,
                           "Error: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Subject=\n",subject,
                           "\n    notAfter=",ssl_err,
                           NULL,NULL,NULL,NULL,NULL,NULL);
                uq_ok(prefix, "Rejecting Connection", 1, NULL, 0);

                /* sometimes it is really handy to be able to debug things
                * and still get a connection!
                */
                if (ssl_debug_flag) {
                    printf("SSL: debug -> ignoring cert required!\r\n");
                    ok=1;
                } else {
                    ok=0;
                }
                goto return_time;
            } else if (ssl_verify_flag != SSL_VERIFY_NONE) {
                int len4;
                ASN1_TIME_print(bio_err,X509_get_notAfter(xs));
                len4 = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
                ckmakxmsg(prefix,1024,
                           "Warning: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Subject=\n",subject,
                           "\n    notAfter=",ssl_err,
                           NULL,NULL,NULL,NULL,NULL,NULL);
                ok = ssl_confirm(prefix, "Continue (Y/N)");
            }
            break;
        case X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN:
        case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY:
            /*
             * When an SSL server sends its certificates to the client there
             * are two" conventions": one is to send the complete certificate
             * chain and the other is to send the whole chain apart from the
             * root.
             *
             * You don't usually need the root because the root is normally
             * stored and trusted locally.
             *
             * So if you get the whole chain it will complain about the self
             * signed certificate whereas if the root is missing it says it
             * can't find the issuer certificate.
             */
            if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                /* make 100% sure that in secure more we drop the
                 * connection if the server does not have a
                 * real certificate!
                 */
                ckmakxmsg(prefix,1024,
                           "Error: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Issuer=\n",issuer,
                           NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL);
                uq_ok(prefix, "Rejecting Connection", 1, NULL, 0);
                /* sometimes it is really handy to be able to debug things
                * and still get a connection!
                */
                if (ssl_debug_flag) {
                    printf("SSL: debug -> ignoring cert required!\r\n");
                    ok=1;
                } else {
                    ok=0;
                }
                goto return_time;
            } else if (ssl_verify_flag != SSL_VERIFY_NONE) {
                ckmakxmsg(prefix,1024,
                           "Warning: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Issuer=\n",issuer,
                           NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL);
                ok = ssl_confirm(prefix, "Continue (Y/N)");
#ifdef NT
                if (ok) {
                    /* if the user decides to accept the certificate
                     * offer to store it for future connections in
                     * the user's private store
                     */
                    ok = ssl_confirm(
  "Do you wish to store the certificate to verify future connections?",
                                     "Continue (Y/N)");
                    if (ok)
                        ck_X509_save_cert_to_user_store(xs);
                }
#endif /* NT */
            }
            break;
        case X509_V_ERR_UNABLE_TO_VERIFY_LEAF_SIGNATURE:
        case X509_V_ERR_UNABLE_TO_GET_CRL:
        case X509_V_ERR_UNABLE_TO_DECRYPT_CERT_SIGNATURE:
        case X509_V_ERR_UNABLE_TO_DECRYPT_CRL_SIGNATURE:
        case X509_V_ERR_UNABLE_TO_DECODE_ISSUER_PUBLIC_KEY:
        case X509_V_ERR_CERT_SIGNATURE_FAILURE:
        case X509_V_ERR_CRL_SIGNATURE_FAILURE:
        case X509_V_ERR_CRL_NOT_YET_VALID:
        case X509_V_ERR_CRL_HAS_EXPIRED:
        case X509_V_ERR_ERROR_IN_CRL_LAST_UPDATE_FIELD:
        case X509_V_ERR_ERROR_IN_CRL_NEXT_UPDATE_FIELD:
        case X509_V_ERR_OUT_OF_MEM:
        case X509_V_ERR_CERT_CHAIN_TOO_LONG:
        case X509_V_ERR_CERT_REVOKED:
        case X509_V_ERR_APPLICATION_VERIFICATION:
        default:
            if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                /* make 100% sure that in secure mode we drop the
                 * connection if the server does not have a
                 * real certificate!
                 */
                ckmakxmsg(prefix,1024,
                           "Error: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Subject=\n",subject,
                           NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL);
                uq_ok(prefix, "Rejecting Connection", 1, NULL, 0);

                /* sometimes it is really handy to be able to debug things
                * and still get a connection!
                */
                if (ssl_debug_flag) {
                    printf("SSL: debug -> ignoring cert required!\r\n");
                    ok=1;
                } else {
                    ok=0;
                }
                goto return_time;
            } else if (ssl_verify_flag != SSL_VERIFY_NONE) {
                ckmakxmsg(prefix,1024,
                           "Warning: ",
                           X509_verify_cert_error_string(error),
                           "\nCertificate Subject=\n",subject,
                           NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL);
                ok = ssl_confirm(prefix, "Continue (Y/N)");
            }
            break;
        }
    }

  return_time:
    if ( ssl_debug_flag )
        printf("ssl:client_verify_callback => ok: %d\r\n",ok);
    return ok;
}

VOID
#ifdef CK_ANSIC
ssl_client_info_callback(const SSL *s, int where, int ret)
#else
ssl_client_info_callback(s,where,ret)
const SSL *s;
int where;
int ret;
#endif /* CK_ANSIC */
{
    if (inserver || !ssl_debug_flag)
        return;

    setverbosity();

    switch ( where ) {
    case SSL_CB_CONNECT_LOOP:
        printf("SSL_connect:%s %s\r\n",
                SSL_state_string(s),SSL_state_string_long(s));
        break;
    case SSL_CB_CONNECT_EXIT:
        if (ret == 0) {
            printf("SSL_connect:failed in %s %s\r\n",
                    SSL_state_string(s),SSL_state_string_long(s));
        } else if (ret < 0) {
            printf("SSL_connect:error in %s %s\r\n",
                    SSL_state_string(s),SSL_state_string_long(s));
        }
        break;
    case SSL_CB_ACCEPT_LOOP:
        printf("SSL_accept:%s %s\r\n",
                SSL_state_string(s),SSL_state_string_long(s));
        break;
    case SSL_CB_ACCEPT_EXIT:
        if (ret == 0) {
            printf("SSL_accept:failed in %s %s\r\n",
                    SSL_state_string(s),SSL_state_string_long(s));
        } else if (ret < 0) {
            printf("SSL_accept:error in %s %s\r\n",
                    SSL_state_string(s),SSL_state_string_long(s));
        }
        break;
    case SSL_CB_READ_ALERT:
        printf("SSL_read_alert\r\n");
        break;
    case SSL_CB_WRITE_ALERT:
        printf("SSL_write_alert\r\n");
        break;
    case SSL_CB_HANDSHAKE_START:
        printf("SSL_handshake:%s %s\r\n",
                SSL_state_string(s),SSL_state_string_long(s));
        break;
    case SSL_CB_HANDSHAKE_DONE:
        printf("SSL_handshake:%s %s\r\n",
                SSL_state_string(s),SSL_state_string_long(s));
        break;
    }
}

#ifdef USE_CERT_CB
/* Return 1, client cert is available */
/* Return 0, no client cert is available */
/* Return -1, callback must be called again. SSL_want_x509_lookup() == 1 */
int
#ifdef CK_ANSIC
ssl_client_cert_callback(SSL * s, X509 ** x509, EVP_PKEY ** pkey)
#else /* CK_ANSIC */
ssl_client_cert_callback(s, x509, pkey)
    SSL * s;
    X509 ** x509;
    EVP_PKEY ** pkey;
#endif /* CK_ANSIC */
{
    setverbosity();

    if ( ssl_debug_flag ) {
        const char * cipher_list=SSL_get_cipher(s);
        printf("ssl_client_cert_callback called (%s)\r\n",
                cipher_list?cipher_list:"UNKNOWN");
    }
    return(0);
}
#endif /* USE_CERT_CB */

#ifndef MS_CALLBACK
#define MS_CALLBACK
#endif /* MS_CALLBACK */

static BIGNUM *get_RSA_F4()
{
    static BIGNUM *bn;

    if (!bn) {
        bn = BN_new();
        BN_add_word(bn, RSA_F4);
    }
    return bn;
}

/* EVP-based helper: generate an RSA EVP_PKEY (returns new EVP_PKEY or NULL). */
static EVP_PKEY *
evp_generate_rsa_key(int bits)
{
    EVP_PKEY_CTX *pctx = NULL;
    EVP_PKEY *pkey = NULL;

    pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
    if (!pctx)
        return NULL;
    if (EVP_PKEY_keygen_init(pctx) <= 0) {
        EVP_PKEY_CTX_free(pctx);
        return NULL;
    }
    if (EVP_PKEY_CTX_set_rsa_keygen_bits(pctx, bits) <= 0) {
        EVP_PKEY_CTX_free(pctx);
        return NULL;
    }
    /* try to set public exponent, ignore errors */
                        /* default public exponent (RSA_F4) is used by providers; no explicit set */
    if (EVP_PKEY_keygen(pctx, &pkey) <= 0) {
        EVP_PKEY_CTX_free(pctx);
        return NULL;
    }
    EVP_PKEY_CTX_free(pctx);
    return pkey;
}

/* EVP-based helper: construct an EVP_PKEY DH from p/g bytes. Works for OpenSSL 3 via
 * EVP_PKEY_fromdata and for older OpenSSL by creating a DH and wrapping it in EVP_PKEY.
 */
static EVP_PKEY *
evp_pkey_from_dh_bytes(unsigned char *pbytes, int plen,
                       unsigned char *gbytes, int glen)
{
    EVP_PKEY *pkey = NULL;
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
    EVP_PKEY_CTX *pctx = NULL;
    OSSL_PARAM params[3];

    if (!pbytes || plen <= 0 || !gbytes || glen <= 0)
        return NULL;

    pctx = EVP_PKEY_CTX_new_from_name(NULL, "DH", NULL);
    if (!pctx)
        return NULL;
    if (EVP_PKEY_fromdata_init(pctx) <= 0) {
        EVP_PKEY_CTX_free(pctx);
        return NULL;
    }
    params[0] = OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_FFC_P,
                                                  pbytes, (size_t)plen);
    params[1] = OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_FFC_G,
                                                  gbytes, (size_t)glen);
    params[2] = OSSL_PARAM_construct_end();
    if (EVP_PKEY_fromdata(pctx, &pkey, 0, params) <= 0 || pkey == NULL) {
        EVP_PKEY_CTX_free(pctx);
        return NULL;
    }
    EVP_PKEY_CTX_free(pctx);
    return pkey;
#else /* OpenSSL < 3.0.0 */
    /* legacy OpenSSL: build DH and wrap in EVP_PKEY */
    DH *dh = NULL;
    BIGNUM *p = NULL, *g = NULL;

    if (!pbytes || plen <= 0 || !gbytes || glen <= 0)
        return NULL;

    dh = DH_new();
    if (!dh)
        return NULL;
    p = BN_bin2bn(pbytes, plen, NULL);
    g = BN_bin2bn(gbytes, glen, NULL);
    if (!p || !g) {
        DH_free(dh);
        BN_free(p);
        BN_free(g);
        return NULL;
    }
#if OPENSSL_VERSION_NUMBER >= 0x10100000L
    if (DH_set0_pqg(dh, p, NULL, g) == 0) {
        DH_free(dh);
        BN_free(p);
        BN_free(g);
        return NULL;
    }
#else /* OpenSSL < 1.1.0 */
    dh->p = p;
    dh->g = g;
#endif /* OpenSSL < 1.1.0 */
    pkey = EVP_PKEY_new();
    if (!pkey) {
        DH_free(dh);
        return NULL;
    }
    /* EVP_PKEY takes ownership of dh */
    if (!EVP_PKEY_assign(pkey, EVP_PKEY_DH, dh)) {
        EVP_PKEY_free(pkey);
        DH_free(dh);
        return NULL;
    }
    return pkey;
#endif /* OpenSSL < 3.0.0 */
}

/* Compatibility: extract and return a new RSA * from an EVP_PKEY (upref). Returns
 * NULL if not possible. Caller frees returned RSA*.
 */
static RSA *
evp_pkey_get1_rsa(EVP_PKEY *pkey)
{
#if OPENSSL_VERSION_NUMBER < 0x30000000L
    return EVP_PKEY_get1_RSA(pkey);
#else
    /* On OpenSSL 3+ direct extraction of raw RSA* is deprecated; callers
       should use EVP_PKEY-based APIs instead. Return NULL so guarded
       legacy paths can detect absence. */
    (void)pkey;
    return NULL;
#endif
}

/* Compatibility: extract and return a new DH * from an EVP_PKEY (upref). Returns
 * NULL if not possible. Caller frees returned DH*.
 */
static DH *
evp_pkey_get1_dh(EVP_PKEY *pkey)
{
#if OPENSSL_VERSION_NUMBER < 0x30000000L
    return EVP_PKEY_get1_DH(pkey);
#else
    /* On OpenSSL 3+ direct extraction of raw DH* is deprecated; callers
       should use EVP_PKEY-based APIs instead. Return NULL so guarded
       legacy paths can detect absence. */
    (void)pkey;
    return NULL;
#endif
}

static RSA MS_CALLBACK *
#ifdef CK_ANSIC
tmp_rsa_cb(SSL * s, int export, int keylength)
#else /* CK_ANSIC */
tmp_rsa_cb(s,export,keylength)
SSL *s;
int export;
int keylength;
#endif /* CK_ANSIC */
{
    static RSA *rsa_tmp = NULL;

#ifndef NO_RSA
#if OPENSSL_VERSION_NUMBER < 0x30000000L
    /* Legacy path: keep existing behavior for older OpenSSL versions. */
    if (rsa_tmp == NULL) {
        if (ssl_debug_flag)
            printf("Generating temporary (%d bit) RSA key...\r\n", keylength);

        /* Prefer EVP_PKEY keygen */
        {
            EVP_PKEY *pkey = evp_generate_rsa_key(keylength);
            if (pkey) {
                rsa_tmp = evp_pkey_get1_rsa(pkey);
                EVP_PKEY_free(pkey);
            }
        }

#if OPENSSL_VERSION_NUMBER < 0x30000000L
        /* Fallback to legacy API if EVP keygen didn't produce a key */
        if (rsa_tmp == NULL) {
            rsa_tmp = RSA_new();
            if (rsa_tmp) {
                int error = RSA_generate_key_ex(rsa_tmp, keylength, get_RSA_F4(), NULL);
                if (error == 0) {
                    if (ssl_debug_flag)
                        printf(" error %d", error);
                    RSA_free(rsa_tmp);
                    rsa_tmp = NULL;
                }
            }
        }
#endif

        if (ssl_debug_flag)
            printf("\r\n");
    }
#else
    /* On OpenSSL 3.x, the tmp RSA callback and raw RSA APIs are deprecated.
     * Return NULL to let OpenSSL select appropriate ephemeral keys via providers.
     */
    (void)s; (void)export; (void)keylength;
    return NULL;
#endif /* OPENSSL_VERSION_NUMBER */
#else /* NO_RSA */
    if (ssl_debug_flag)
        printf("Unable to generate temporary RSA key...\r\n");
#endif
    return(rsa_tmp);
}


#ifndef NO_DH
static unsigned char dh512_p[]={
    0xE9,0x4E,0x3A,0x64,0xFA,0x65,0x5F,0xA6,0x44,0xC7,0xFC,0xF1,
    0x16,0x8B,0x11,0x11,0x7A,0xF0,0xB2,0x49,0x80,0x56,0xA3,0xF8,
    0x0F,0x7D,0x01,0x68,0x5D,0xF6,0x8A,0xEA,0x8C,0xDD,0x01,0xDC,
    0x43,0x18,0xE0,0xC4,0x89,0x80,0xE6,0x2D,0x44,0x77,0x45,0xFD,
    0xBA,0xFC,0x43,0x35,0x12,0xC0,0xED,0x32,0xD3,0x16,0xEF,0x51,
    0x09,0x44,0xA2,0xDB,
};
static unsigned char dh512_g[]={
    0x05,
};

static unsigned char dh768_p[]={
    0x8B,0x2A,0x8C,0x6C,0x0F,0x87,0xC7,0x34,0xEE,0x2E,0xFB,0x60,
    0x94,0xB3,0xBF,0x95,0xBA,0x84,0x74,0x86,0xEA,0xE0,0xA4,0x33,
    0xE0,0x8F,0x7C,0x79,0x5C,0x62,0xE2,0x91,0xC5,0x6D,0x68,0xB9,
    0x6C,0x5E,0x4E,0x94,0x0C,0x8E,0x56,0x8E,0xEB,0x98,0x7C,0x6E,
    0x0E,0xF2,0xD5,0xAA,0x22,0x27,0x3F,0x0F,0xAF,0x10,0xB5,0x0B,
    0x16,0xCC,0x05,0x27,0xBB,0x58,0x6D,0x61,0x4B,0x2B,0xAB,0xDC,
    0x6A,0x15,0xBC,0x36,0x75,0x4D,0xEC,0xAB,0xFA,0xB6,0xE1,0xB1,
    0x13,0x70,0xD8,0x77,0xCD,0x5E,0x51,0x77,0x81,0x0D,0x77,0x43,
};
static unsigned char dh768_g[]={
    0x05,
};

static unsigned char dh1024_p[]={
    0xA4,0x75,0xCF,0x35,0x00,0xAF,0x3C,0x17,0xCE,0xB0,0xD0,0x52,
    0x43,0xA0,0x0E,0xFA,0xA2,0xC9,0xBE,0x0B,0x76,0x7A,0xD9,0x2E,
    0xF4,0x97,0xAC,0x02,0x24,0x69,0xF6,0x36,0x4F,0xAB,0xCC,0x43,
    0xC1,0x74,0xFF,0xA3,0xD4,0x04,0x0F,0x11,0x2B,0x6D,0x8C,0x47,
    0xC9,0xCF,0x40,0x93,0x9B,0x7D,0x1E,0x52,0x85,0xB2,0x17,0x55,
    0x9C,0xF2,0x41,0x02,0x2A,0x9D,0x5F,0x24,0x22,0xC6,0x04,0xC4,
    0xAB,0x92,0x6D,0xC7,0xC8,0xF3,0x41,0x58,0x6C,0x86,0xFD,0xB8,
    0x0F,0x2D,0xDD,0xBF,0xA8,0x40,0x0C,0x58,0xC8,0xF2,0x3F,0x18,
    0xEF,0xF1,0x93,0x3E,0xBA,0x16,0x41,0xBE,0x32,0x6C,0xC5,0x63,
    0xFF,0x8A,0x02,0x3D,0xAC,0xD5,0x5A,0x49,0x64,0x34,0x14,0x2E,
    0xFB,0x2E,0xE7,0x39,0x1A,0x0F,0x3C,0x33,
};
static unsigned char dh1024_g[]={
    0x05,
};

static unsigned char dh1536_p[]={
    0xA3,0x2B,0x75,0x0E,0x7B,0x31,0x82,0xCA,0xF2,0xFC,0xF3,0x3D,
    0xCE,0x5F,0xCD,0x5B,0x95,0xF6,0x2F,0xA4,0x5D,0x08,0x26,0xD2,
    0x5F,0xC0,0x3F,0xC5,0xD8,0xA2,0xFE,0x83,0x26,0xBC,0xEB,0x7D,
    0xF0,0x4E,0xD2,0xA6,0xBB,0x3C,0x88,0x63,0xCE,0x98,0xDE,0x08,
    0xE2,0xE1,0xAF,0xE2,0x38,0xA8,0xFA,0x68,0x76,0x8D,0xBF,0xDF,
    0xBB,0x30,0x15,0xFE,0xBD,0x22,0xCC,0x03,0x4E,0x5E,0x33,0xA3,
    0x6D,0xD6,0x68,0x12,0x97,0x17,0x4B,0xB5,0x84,0x5F,0x5F,0xA3,
    0x5C,0x2F,0xA4,0x10,0xC1,0xAD,0xBF,0xAC,0x30,0xCA,0x47,0x64,
    0x63,0xFE,0xEE,0xEE,0xA1,0x64,0x73,0x70,0xAA,0xF9,0xFE,0xC6,
    0xAD,0x5E,0xF6,0xF3,0x9C,0xDF,0x34,0x53,0x34,0x72,0xA6,0xA4,
    0xBB,0x81,0x5A,0x43,0x41,0xFD,0x41,0x05,0x5B,0x77,0x7B,0x84,
    0x03,0xFA,0x8A,0xFA,0xF7,0x8E,0x0F,0xCB,0x51,0xA2,0xB8,0x45,
    0xFF,0x59,0x42,0xEF,0xCF,0xF6,0x25,0x37,0xE2,0x6D,0xFF,0x69,
    0x11,0xF5,0x77,0x59,0x79,0x1C,0x5F,0x05,0xFC,0x7A,0x65,0x81,
    0x03,0x4A,0x78,0xC6,0xE9,0x48,0x73,0xF6,0x10,0xBC,0x99,0x1C,
    0xEE,0x44,0x2F,0x8B,0x70,0xCA,0xA8,0xB6,0x02,0x83,0x3E,0x0B,
};
static unsigned char dh1536_g[]={
    0x05,
};

static unsigned char dh2048_p[]={
    0xFA,0x4E,0xE4,0x3B,0xFA,0xC1,0x87,0xDD,0xE7,0xC6,0x8B,0xE6,
    0x13,0x85,0xBC,0x9B,0x2B,0x8B,0x5B,0x46,0xBB,0x8B,0x86,0x6D,
    0xD7,0xB6,0xD5,0x49,0xC5,0x54,0xF2,0x3E,0xD2,0x39,0x64,0x9B,
    0x0E,0x33,0x39,0x8F,0xFA,0xFA,0xD9,0x78,0xED,0x34,0x82,0x29,
    0x37,0x58,0x4D,0x5D,0x40,0xCB,0x69,0xE3,0x8A,0x9F,0x17,0x0C,
    0x01,0x23,0x6B,0x05,0x01,0xAF,0x33,0xDE,0xDF,0x1A,0xBB,0x7B,
    0x6A,0x9F,0xD8,0xED,0x8D,0x5E,0x44,0x19,0x5B,0xE0,0xB6,0x23,
    0xF9,0x7A,0x96,0x6E,0x94,0x33,0x31,0x49,0xBA,0x84,0xD5,0x12,
    0xD7,0x6D,0xDC,0x35,0x54,0x64,0xA3,0xD8,0x04,0x26,0xC5,0xAF,
    0x7F,0xE3,0xFE,0x6F,0xBE,0xD5,0x17,0x72,0x4B,0xA6,0xD0,0xA7,
    0x5F,0x18,0xF5,0xF0,0x2D,0x11,0x9A,0xF6,0xD5,0x3B,0x6C,0x61,
    0x3C,0x6F,0x8E,0x09,0x4F,0x2C,0xE1,0x26,0x06,0x51,0xB3,0x19,
    0x85,0x85,0x13,0xF9,0xC2,0x6E,0x80,0x28,0x9E,0x8A,0xA0,0x01,
    0x46,0xD1,0x85,0x44,0x8C,0xE6,0xEE,0x7E,0x1E,0x17,0x3D,0xBA,
    0x54,0xFF,0xE8,0x0E,0xDD,0x51,0xF3,0x74,0x7F,0x0D,0x0B,0xAB,
    0xCA,0x84,0x8D,0x24,0x5D,0x56,0xD4,0x47,0x02,0xFC,0x93,0x9F,
    0xAE,0x9B,0x5C,0xDB,0x63,0xEB,0x65,0x01,0x38,0xC2,0x7B,0x30,
    0x1E,0x17,0x1C,0x75,0xF5,0x16,0x3B,0x4F,0x5F,0x41,0x32,0xB5,
    0xFF,0x9E,0x61,0xFD,0xD2,0x62,0x6E,0xFD,0x8A,0x28,0x93,0x59,
    0x2D,0x70,0x14,0x4D,0xE1,0x86,0xD5,0x90,0xB4,0xDF,0x72,0x71,
    0xE0,0xB4,0xD0,0xD6,0x82,0x3A,0x4A,0x04,0x58,0x32,0x0B,0xD3,
    0x51,0x13,0x32,0x63,
};
static unsigned char dh2048_g[]={
    0x02,
};

#if OPENSSL_VERSION_NUMBER < 0x30000000L
static DH *
dh_from_pg(unsigned char *pbytes, int plen,
           unsigned char *gbytes, int glen)
{
    DH *dh = NULL;
    BIGNUM *p = NULL, *g = NULL;

    if (!pbytes || plen <= 0 || !gbytes || glen <= 0)
        return NULL;

    dh = DH_new();
    if (!dh)
        return NULL;

#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    p = BN_bin2bn(pbytes, plen, NULL);
    g = BN_bin2bn(gbytes, glen, NULL);
    if (!p || !g) {
        DH_free(dh);
        BN_free(p);
        BN_free(g);
        return NULL;
    }

    if (DH_set0_pqg(dh, p, NULL, g) == 0) {
        DH_free(dh);
        BN_free(p);
        BN_free(g);
        return NULL;
    }
    /* DH_set0_pqg takes ownership of p and g on success */
#else /* OpenSSL < 1.1.0 */
    dh->p = BN_bin2bn(pbytes, plen, NULL);
    dh->g = BN_bin2bn(gbytes, glen, NULL);
    if ((dh->p == NULL) || (dh->g == NULL)) {
        DH_free(dh);                    /* Frees dh->p and dh->g */
        return(NULL);
    }
#endif
    return dh;
}
#else /* OpenSSL > 3.0.0 */
static DH *
dh_from_pg(unsigned char *pbytes, int plen,
           unsigned char *gbytes, int glen)
{
    EVP_PKEY *pkey = NULL;
    EVP_PKEY_CTX *pctx = NULL;
    OSSL_PARAM params[3];

    if (!pbytes || plen <= 0 || !gbytes || glen <= 0)
        return NULL;

    /* Build an EVP_PKEY for the DH parameters using the centralized helper.
     * The helper hides provider details and returns an EVP_PKEY when
     * successful. For compatibility we try to extract a legacy DH* via
     * `evp_pkey_get1_dh()` (which returns NULL on OpenSSL 3 by design);
     * callers that need raw DH should be migrated to EVP_PKEY.
     */
    pkey = evp_pkey_from_dh_bytes(pbytes, plen, gbytes, glen);
    if (!pkey)
        return NULL;
    /* Attempt to provide a legacy DH* for callers compiled with older OpenSSL.
     * On OpenSSL 3 this will return NULL; on older releases it will return
     * an owned DH* which the caller must free.
     */
    {
        DH *dh = evp_pkey_get1_dh(pkey);
        EVP_PKEY_free(pkey);
        return dh;
    }
}
#endif /* OPENSSL_VERSION_NUMBER */

static DH *
get_dh512()
{
    return dh_from_pg(dh512_p, sizeof(dh512_p), dh512_g, sizeof(dh512_g));
}

static DH *
get_dh768()
{
    return dh_from_pg(dh768_p, sizeof(dh768_p), dh768_g, sizeof(dh768_g));
}

static DH *
get_dh1024()
{
    return dh_from_pg(dh1024_p, sizeof(dh1024_p), dh1024_g, sizeof(dh1024_g));
}

static DH *
get_dh1536()
{
    return dh_from_pg(dh1536_p, sizeof(dh1536_p), dh1536_g, sizeof(dh1536_g));
}

static DH *
get_dh2048()
{
    return dh_from_pg(dh2048_p, sizeof(dh2048_p), dh2048_g, sizeof(dh2048_g));
}
#endif /* NO_DH */

static DH MS_CALLBACK *
#ifdef CK_ANSIC
tmp_dh_cb(SSL * s, int export, int keylength)
#else /* CK_ANSIC */
tmp_dh_cb(s,export,keylength)
SSL *s;
int export;
int keylength;
#endif /* CK_ANSIC */
{
    static DH *dh_tmp=NULL;
    BIO *bio=NULL;
#if OPENSSL_VERSION_NUMBER < 0x30000000L
#ifndef NO_DH
    if (dh_tmp == NULL)
    {
        if (ssl_dh_param_file  &&
             (bio=BIO_new_file(ssl_dh_param_file,"r")) != NULL)
            dh_tmp=PEM_read_bio_DHparams(bio,NULL,NULL,NULL);
        if (bio != NULL)
            BIO_free(bio);

        if ( dh_tmp == NULL ) {
            if ( keylength < 768 )
                dh_tmp = get_dh512();
            else if ( keylength < 1024 )
                dh_tmp = get_dh768();
            else if ( keylength < 1536 )
                dh_tmp = get_dh1024();
            else if ( keylength < 2048 )
                dh_tmp = get_dh1536();
            else
                dh_tmp = get_dh2048();
        }
    }
#else /* NO_DH */
    if (ssl_debug_flag)
        printf("DH not supported...\r\n");
#endif /* NO_DH */
#else /* OpenSSL 3+ */
    /* OpenSSL 3+: do not use legacy DH PEM or DH APIs; providers supply parameters */
    (void)s; (void)export; (void)keylength; (void)bio;
    return NULL;
#endif /* OPENSSL_VERSION_NUMBER */
    return(dh_tmp);
}

static void
ssl_display_comp(SSL * ssl)
{
#ifndef OPENSSL_NO_COMP
    const COMP_METHOD *method;
#endif  /* OPENSSL_NO_COMP */

    if ( quiet )                        /* fdc - Mon Nov 28 11:44:15 2005 */
        return;

    if ( !ck_ssleay_is_installed() )
        return;

    if (ssl == NULL)
        return;

#ifndef OPENSSL_NO_COMP                  /* ifdefs Bernard Spil 12/2015 */
    method = SSL_get_current_compression(ssl);
    if (method == NULL)
#endif /* OPENSSL_NO_COMP */
        printf("Compression: None\r\n");

#ifndef OPENSSL_NO_COMP                  /* ifdefs Bernard Spil 12/2015 */
    else {
        printf("Compression: %s\r\n",SSL_COMP_get_name(method));
    }
#endif /* OPENSSL_NO_COMP */
}

int
#ifdef CK_ANSIC
ssl_display_connect_details(SSL * sslc, int server, int verbose)
#else /* CK_ANSIC */
ssl_display_connect_details(sslc,server,verbose)
SSL *sslc;
int server;
int verbose;
#endif /* CK_ANSIC */
{
    X509 *peer;
    const SSL_CIPHER * cipher;
    const char *cipher_list;
    char buf[512]="";

    if ( quiet )                        /* fdc - Mon Nov 28 11:44:15 2005 */
        return(0);

    if ( !ck_ssleay_is_installed() )
        return(0);

    if ( inserver && !tn_deb )
        return(0);

    /* the cipher list *can* be NULL ... useless but it happens! */
    cipher = SSL_get_current_cipher(sslc);
    cipher_list = SSL_CIPHER_get_name(cipher);
    SSL_CIPHER_description(cipher,buf,sizeof(buf));
    if (cipher_list==NULL)
        cipher_list="<NULL>";
    printf("[TLS - %s",buf);
    ssl_display_comp(sslc);
    {
        const char * group = ssl_negotiated_group(sslc);

        if (group && group[0])
            printf("Key exchange group: %s\r\n", group);
    }

    if ( server ) {
        cipher_list=SSL_get_shared_ciphers(sslc,buf,512);
        if (cipher_list==NULL)
            cipher_list="<NULL>";
        printf("[TLS - shared ciphers=%s]\r\n",
                cipher_list);
        }
    if ( server || tn_deb ) {
        peer=SSL_get_peer_certificate(sslc);
        if (peer != NULL) {
            x509_name_oneline_buf(X509_get_subject_name(peer), buf, 512);
            printf("[TLS - subject=%s]\r\n",buf);
            x509_name_oneline_buf(X509_get_issuer_name(peer), buf, 512);
            printf("[TLS - issuer=%s]\r\n",buf);
            X509_free(peer);
        } else if (!tls_is_krb5(0)) {
            if ( !sstelnet && !tcp_incoming ) {
                printf("[TLS - No certificate provided.]\r\n");
                printf(
     "[TLS - The identity of the host could not be verified.]\r\n");
            }
        }
    }
    return(0);
}

/*
 * Use SSL_CTX_set_default_passwd_cb_userdata(SSL_CTX *, void * userdata)
 * to set the value of the userdata.  We are going to use it to store the
 * prompt.
 */

int
#ifdef CK_ANSIC
ssl_passwd_callback(char *buf, int len, int rwflag, VOID * userdata)
#else /* CK_ANSIC */
ssl_passwd_callback(buf,len,rwflag,userdata)
    char * buf; int len; int rwflag; VOID *userdata;
#endif /* CK_ANSIC */
{
    extern char pwbuf[];
    extern int  pwflg, pwcrypt;
    int   ok;
    char *prompt=NULL;

    if ( pwbuf[0] && pwflg ) {
        int n;
        n = ckstrncpy(buf,pwbuf,len);
#ifdef OS2
        if ( pwcrypt )
            ck_encrypt((char *)buf);
#endif /* OS2 */
        return(n);
    }

    if ( userdata == NULL )
        prompt="Enter certificate passphrase: ";
    else
        prompt=(char*)userdata;
    ok = uq_txt(NULL,prompt,2,NULL,buf,len,NULL,DEFAULT_UQ_TIMEOUT);
    return(ok > 0 ? (int)strlen(buf) : 0);
}


/*
  Add the certificates from the PEM file at path to the chain for the
  current certificate.  Operate on con when con is not NULL.  Otherwise
  operate on ctx.  The most recent certificate loaded into con or ctx is
  the current certificate.  The file at path may contain only
  intermediate certificates, or the current certificate followed by
  intermediate certificates.  Skip any certificate in path that matches
  the current certificate.

  Ignore PEM blocks of other types, such as private keys.

  On success, preserve the OpenSSL error queue.  On failure, leave the
  OpenSSL errors on the queue.

  Return 1 on success.  Return 0 when path cannot be read, contains no
  certificates, or contains a certificate block that fails to parse.
*/
static int
ssl_use_chain_file(SSL_CTX * ctx, SSL * con, const char * path)
{
    BIO * in;
    X509 * x;
    X509 * leaf;
    unsigned long err;
    int n = 0, ok = 1, added;

    if ((!ctx && !con) || !path || !path[0])
        return(0);
    if (!(in = BIO_new_file(path, "r")))
        return(0);
    leaf = con ? SSL_get_certificate(con) : SSL_CTX_get0_certificate(ctx);
    ERR_set_mark();
    while ((x = PEM_read_bio_X509(in, NULL, NULL, NULL)) != NULL) {
        n++;
        if (!leaf || X509_cmp(x, leaf) != 0) {
            added = con ? SSL_add1_chain_cert(con, x) :
                SSL_CTX_add1_chain_cert(ctx, x);
            if (!added)
                ok = 0;
        }
        X509_free(x);
        if (!ok)
            break;
    }
    BIO_free(in);
    /*
      PEM_read_bio_X509() reports PEM_R_NO_START_LINE at end of file.  Any
      other last error means a certificate block failed to parse.
    */
    err = ERR_peek_last_error();
    if (ok && err && !(ERR_GET_LIB(err) == ERR_LIB_PEM &&
                       ERR_GET_REASON(err) == PEM_R_NO_START_LINE))
        ok = 0;
    if (ok && n > 0)
        ERR_pop_to_mark();
    debug(F111,"ssl_use_chain_file",path,n);
    return(ok && n > 0);
}

/*
  Load the chain file path for the current certificate of con or ctx.
  On failure, print an error and set *chainok to 0.
*/
static VOID
ssl_load_chain(SSL_CTX * ctx, SSL * con, const char * path,
               const char * type, int * chainok)
{
    if (ssl_debug_flag)
        printf("Loading %s Certificate Chain into SSL\r\n", type);
    if (!ssl_use_chain_file(ctx, con, path)) {
        *chainok = 0;
        if (!quiet || ssl_debug_flag)
            printf("Error loading certificate chain from %s\r\n", path);
    }
}

/*
  Add a CERTIFICATE entry.  cert names the certificate file.  key names
  the private key file.  A NULL or empty key means the private key is in
  cert.

  Return 1 on success.  Return 0 when the list already contains
  SSL_MAX_CERTS entries, cert is NULL or empty, or memory allocation
  fails.
*/
int
ssl_add_cert(char * cert, char * key)
{
    int i = ssl_cert_count;

    if (!cert || !cert[0] || i >= SSL_MAX_CERTS)
        return(0);
    makestr(&ssl_cert_files[i], cert);
    if (key && key[0])
        makestr(&ssl_cert_key_files[i], key);
    if (!ssl_cert_files[i] || (key && key[0] && !ssl_cert_key_files[i])) {
        makestr(&ssl_cert_files[i], NULL);
        makestr(&ssl_cert_key_files[i], NULL);
        return(0);
    }
    ssl_cert_count++;
    return(1);
}

/*
  Return 1 when RSA-CERT-FILE, DSA-CERT-FILE, or at least one
  CERTIFICATE entry is configured.  Return 0 otherwise.
*/
int
ssl_have_cert(void)
{
    return((ssl_rsa_cert_file || ssl_dsa_cert_file || ssl_cert_count > 0)
           ? 1 : 0);
}

/* Remove all CERTIFICATE entries. */
VOID
ssl_clear_certs(void)
{
    int i;

    for (i = 0; i < ssl_cert_count; i++) {
        makestr(&ssl_cert_files[i], NULL);
        makestr(&ssl_cert_key_files[i], NULL);
    }
    ssl_cert_count = 0;
}

/*
  Copy the key type name of the first certificate in the PEM file at
  path into buf.  len is the size of buf in bytes.  Key type names
  include "RSA", "EC", "ED25519", and "ML-DSA-65".  Certificates with
  the same key type name occupy the same OpenSSL certificate slot.

  Preserve the OpenSSL error queue.

  Return 1 on success.  Return 0 with buf set to the empty string when
  path contains no readable certificate.
*/
int
ssl_cert_key_type(const char * path, char * buf, int len)
{
    BIO * in;
    X509 * x;
    EVP_PKEY * pkey;
    const char * name = NULL;
    int ok = 0;

    if (!buf || len < 1)
        return(0);
    buf[0] = '\0';
    if (!path || !path[0])
        return(0);
    ERR_set_mark();
    if ((in = BIO_new_file(path, "r")) != NULL) {
        x = PEM_read_bio_X509(in, NULL, NULL, NULL);
        BIO_free(in);
    } else {
        x = NULL;
    }
    ERR_pop_to_mark();
    if (!x)
        return(0);
    if ((pkey = X509_get_pubkey(x)) != NULL) {
#if OPENSSL_VERSION_NUMBER >= 0x30000000L && !defined(LIBRESSL_VERSION_NUMBER)
        name = EVP_PKEY_get0_type_name(pkey);
#else
        switch (EVP_PKEY_base_id(pkey)) {
          case EVP_PKEY_RSA: name = "RSA"; break;
#ifdef EVP_PKEY_RSA_PSS
          case EVP_PKEY_RSA_PSS: name = "RSA-PSS"; break;
#endif /* EVP_PKEY_RSA_PSS */
          case EVP_PKEY_DSA: name = "DSA"; break;
          case EVP_PKEY_EC: name = "EC"; break;
#ifdef EVP_PKEY_ED25519
          case EVP_PKEY_ED25519: name = "ED25519"; break;
#endif /* EVP_PKEY_ED25519 */
#ifdef EVP_PKEY_ED448
          case EVP_PKEY_ED448: name = "ED448"; break;
#endif /* EVP_PKEY_ED448 */
          default: name = OBJ_nid2sn(EVP_PKEY_base_id(pkey)); break;
        }
#endif /* OPENSSL_VERSION_NUMBER */
        if (name && name[0]) {
            ckstrncpy(buf, (char *)name, len);
            ok = 1;
        }
        EVP_PKEY_free(pkey);
    }
    X509_free(x);
    return(ok);
}

/*
  Load CERTIFICATE entry i into con when con is not NULL.  Otherwise
  load into ctx.  Load the certificate, any following chain certificates
  from the certificate file, and the private key.  The loaded chain
  replaces any existing chain in the slot for the certificate's key
  type.

  Return 1 on success.  Return 0 on failure.
*/
static int
ssl_load_cert_entry(SSL_CTX * ctx, SSL * con, int i)
{
    char * cert = ssl_cert_files[i];
    char * key = ssl_cert_key_files[i] ? ssl_cert_key_files[i] : cert;
    int rc;

    if (ssl_debug_flag)
        printf("Loading certificate %d into SSL\r\n", i + 1);
    rc = con ? SSL_use_certificate_file(con, cert, X509_FILETYPE_PEM) :
        SSL_CTX_use_certificate_file(ctx, cert, X509_FILETYPE_PEM);
    if (!rc) {
        if (!quiet || ssl_debug_flag)
            printf("Error loading certificate from %s\r\n", cert);
        return(0);
    }
    rc = con ? SSL_clear_chain_certs(con) : SSL_CTX_clear_chain_certs(ctx);
    if (!rc || !ssl_use_chain_file(ctx, con, cert)) {
        if (!quiet || ssl_debug_flag)
            printf("Error loading certificate chain from %s\r\n", cert);
        return(0);
    }
    rc = con ? SSL_use_PrivateKey_file(con, key, X509_FILETYPE_PEM) :
        SSL_CTX_use_PrivateKey_file(ctx, key, X509_FILETYPE_PEM);
    if (!rc) {
        if (!quiet || ssl_debug_flag)
            printf("Error loading key from %s\r\n", key);
        return(0);
    }
    rc = con ? SSL_check_private_key(con) : SSL_CTX_check_private_key(ctx);
    if (!rc) {
        if (!quiet || ssl_debug_flag)
            printf("Private key in %s does not match certificate in %s\r\n",
                   key, cert);
        return(0);
    }
    return(1);
}

/*
  Load each CERTIFICATE entry into con when con is not NULL.  Otherwise
  load into ctx.  Print a warning when an entry shares a key type with
  RSA-CERT-FILE, DSA-CERT-FILE, or an earlier CERTIFICATE entry.
  OpenSSL retains the last certificate loaded for each key type.

  Return 1 when all entries load.  Return 0 otherwise.
*/
static int
ssl_load_cert_entries(SSL_CTX * ctx, SSL * con)
{
    char types[SSL_MAX_CERTS + 2][64];
    int ntypes = 0, i, j, ok = 1;

    if (ssl_cert_count == 0)
        return(1);
    if (ssl_rsa_cert_file)
        ssl_cert_key_type(ssl_rsa_cert_file, types[ntypes++], 64);
    if (ssl_dsa_cert_file)
        ssl_cert_key_type(ssl_dsa_cert_file, types[ntypes++], 64);
    for (i = 0; i < ssl_cert_count; i++) {
        ssl_cert_key_type(ssl_cert_files[i], types[ntypes], 64);
        for (j = 0; types[ntypes][0] && j < ntypes; j++) {
            if (!strcmp(types[j], types[ntypes])) {
                if (!quiet || ssl_debug_flag)
                    printf(
                "Warning: %s replaces an earlier %s certificate\r\n",
                           ssl_cert_files[i], types[ntypes]);
                break;
            }
        }
        ntypes++;
        if (!ssl_load_cert_entry(ctx, con, i))
            ok = 0;
    }
    return(ok);
}

/*
  Load the configured certificates, keys, and server chain files.  Load
  into con when con is not NULL.  Otherwise load into ctx.  When server
  is nonzero, load each chain file for the certificate of the same type.
  Load the CERTIFICATE entries last.

  Return 1 on success.  Return 0 on failure.
*/
int
tls_load_certs(SSL_CTX * ctx, SSL * con, int server)
{
    int rc = 1;
    int chainok = 1;

    if ( !ck_ssleay_is_installed() )
        return(0);

    debug(F110,"tls_load_certs","SSL_CTX",0);
    debug(F110,"tls_load_certs","SSL",0);
    debug(F110,"tls_load_certs","server",0);

    if ( con ) {
        if (ssl_rsa_cert_file) {
            if ( ssl_debug_flag )
                printf("Loading RSA certificate into SSL\r\n");

            rc = SSL_use_certificate_file(con, ssl_rsa_cert_file,
                                               X509_FILETYPE_PEM);
            if (!rc)
            {
                if ( !quiet || ssl_debug_flag )
                    printf("Error loading certificate from %s\r\n",
                            ssl_rsa_cert_file);
            } else {
                if (!ssl_rsa_key_file || !ssl_rsa_key_file[0])
                    makestr(&ssl_rsa_key_file,ssl_rsa_cert_file);

                rc = SSL_use_PrivateKey_file(con, ssl_rsa_key_file,
                                                  X509_FILETYPE_PEM);
                /* OpenSSL 1.1.1 and older drop the certificate when
                   the key does not match.  Reload the certificate
                   before retrying the key. */
                if (!rc && SSL_use_certificate_file(con, ssl_rsa_cert_file,
                                                    X509_FILETYPE_PEM))
                    rc = SSL_use_PrivateKey_file(con, ssl_rsa_cert_file,
                                                      X509_FILETYPE_PEM);
                if (!rc)
                {
                    if ( !quiet || ssl_debug_flag )
                        printf("Error loading key from %s\r\n",
                                ssl_rsa_key_file);
                } else {
                    rc = SSL_check_private_key(con);
                    if (!rc)
                    {
                        if ( ssl_debug_flag )
                            printf(
                "Private key does not match the certificate public key\r\n");
                    }
                }
            }
            if (rc && server && ssl_rsa_cert_chain_file)
                ssl_load_chain(NULL, con, ssl_rsa_cert_chain_file, "RSA",
                               &chainok);
        }

        if (ssl_dsa_cert_file) {
            if ( ssl_debug_flag )
                printf("Loading DSA certificate into SSL\r\n");

            rc = SSL_use_certificate_file(con, ssl_dsa_cert_file,
                                               X509_FILETYPE_PEM);
            if (!rc)
            {
                if ( ssl_debug_flag ) {
                    printf("Error loading certificate from %s\r\n",
                            ssl_dsa_cert_file);
                }
            } else {
                if (!ssl_dsa_key_file || !ssl_dsa_key_file[0])
                    makestr(&ssl_dsa_key_file,ssl_dsa_cert_file);
                rc = SSL_use_PrivateKey_file(con, ssl_dsa_key_file,
                                                  X509_FILETYPE_PEM);
                /* OpenSSL 1.1.1 and older drop the certificate when
                   the key does not match.  Reload the certificate
                   before retrying the key. */
                if (!rc && SSL_use_certificate_file(con, ssl_dsa_cert_file,
                                                    X509_FILETYPE_PEM))
                    rc = SSL_use_PrivateKey_file(con, ssl_dsa_cert_file,
                                                      X509_FILETYPE_PEM);
                if (!rc)
                {
                    if ( !quiet || ssl_debug_flag ) {
                        printf("Error loading key from %s\r\n",
                                ssl_dsa_key_file);
                    }
                } else {
                    rc = SSL_check_private_key(con);
                    if (!rc)
                    {
                        if ( ssl_debug_flag )
                            printf(
                   "Private key does not match the certificate public key\n");
                    }
                }
            }
            if (rc && server && ssl_dsa_cert_chain_file)
                ssl_load_chain(NULL, con, ssl_dsa_cert_chain_file, "DSA",
                               &chainok);
        }
    } else {
        if (ssl_rsa_cert_file) {
            if ( ssl_debug_flag )
                printf("Loading RSA certificate into SSL\r\n");

            rc = SSL_CTX_use_certificate_file(ctx, ssl_rsa_cert_file,
                                       X509_FILETYPE_PEM);
            if (!rc)
            {
                if ( !quiet || ssl_debug_flag )
                    printf("Error loading certificate from %s\r\n",
                            ssl_rsa_cert_file);
            } else {
                if (!ssl_rsa_key_file || !ssl_rsa_key_file[0])
                    makestr(&ssl_rsa_key_file,ssl_rsa_cert_file);

                rc = SSL_CTX_use_PrivateKey_file(ctx, ssl_rsa_key_file,
                                                  X509_FILETYPE_PEM);
                /* OpenSSL 1.1.1 and older drop the certificate when
                   the key does not match.  Reload the certificate
                   before retrying the key. */
                if (!rc &&
                    SSL_CTX_use_certificate_file(ctx, ssl_rsa_cert_file,
                                                 X509_FILETYPE_PEM))
                  rc = SSL_CTX_use_PrivateKey_file(ctx, ssl_rsa_cert_file,
                                                   X509_FILETYPE_PEM);
                if (!rc) {
                    if ( ssl_debug_flag )
                      printf("Error loading key from %s\r\n",ssl_rsa_key_file);
                } else {
                    rc = SSL_CTX_check_private_key(ctx);
                    if (!rc) {
                        if ( ssl_debug_flag )
                          printf(
                "Private key does not match the certificate public key\r\n");
                    }
                }
            }
            if (rc && server && ssl_rsa_cert_chain_file)
                ssl_load_chain(ctx, NULL, ssl_rsa_cert_chain_file, "RSA",
                               &chainok);
        }
        if (ssl_dsa_cert_file) {
            if ( ssl_debug_flag )
              printf("Loading DSA certificate into SSL\r\n");

            rc = SSL_CTX_use_certificate_file(ctx, ssl_dsa_cert_file,
                                              X509_FILETYPE_PEM);
            if (!rc) {
                if ( ssl_debug_flag ) {
                    printf("Error loading certificate from %s\r\n",
                           ssl_dsa_cert_file);
                }
            } else {
                if (!ssl_dsa_key_file || !ssl_dsa_key_file[0])
                    makestr(&ssl_dsa_key_file,ssl_dsa_cert_file);
                rc = SSL_CTX_use_PrivateKey_file(ctx, ssl_dsa_key_file,
                                                  X509_FILETYPE_PEM);
                /* OpenSSL 1.1.1 and older drop the certificate when
                   the key does not match.  Reload the certificate
                   before retrying the key. */
                if (!rc &&
                    SSL_CTX_use_certificate_file(ctx, ssl_dsa_cert_file,
                                                 X509_FILETYPE_PEM))
                  rc = SSL_CTX_use_PrivateKey_file(ctx, ssl_dsa_cert_file,
                                                   X509_FILETYPE_PEM);
                if (!rc) {
                    if ( ssl_debug_flag )
                      printf("Error loading key from %s\r\n",ssl_dsa_key_file);
                } else {
                    rc = SSL_CTX_check_private_key(ctx);
                    if (!rc) {
                        if ( ssl_debug_flag )
                          printf(
                   "Private key does not match the certificate public key\n");
                    }
                }
            }
            if (rc && server && ssl_dsa_cert_chain_file)
                ssl_load_chain(ctx, NULL, ssl_dsa_cert_chain_file, "DSA",
                               &chainok);
        }
    }

    /* Loading a key clears the error queue in OpenSSL 1.1.1 and older.
       Skip CERTIFICATE entries after a failure to preserve the first
       error in the queue. */
    if (!chainok)
        rc = 0;
    if (rc && !ssl_load_cert_entries(ctx, con))
        rc = 0;
    return(rc);
}

/*
  Return the cipher list for a new connection.  SET AUTHENTICATION SSL
  CIPHER-LIST takes precedence over the SSL_CIPHER environment variable.
  DEFAULT_CIPHER_LIST applies when neither is set.
*/
char *
#ifdef CK_ANSIC
ssl_effective_cipher_list(void)
#else
ssl_effective_cipher_list()
#endif /* CK_ANSIC */
{
    char * p;

    if (ssl_cipher_list)
        return(ssl_cipher_list);
    if ((p = getenv("SSL_CIPHER")))
        return(p);
    return(DEFAULT_CIPHER_LIST);
}

/*
  Apply the effective cipher list to con.  Return 1 on success.  Return 0
  when the list matches no cipher.  OpenSSL leaves the previous list in
  place on failure.  The caller must not use con when this returns 0.
*/
int
#ifdef CK_ANSIC
ssl_apply_cipher_list(SSL * con)
#else
ssl_apply_cipher_list(con) SSL * con;
#endif /* CK_ANSIC */
{
    char * list = ssl_effective_cipher_list();

    if (SSL_set_cipher_list(con,list))
        return(1);
    debug(F110,"ssl_apply_cipher_list no cipher matches",list,0);
    if (!inserver)
        printf("?No cipher matches the cipher list \"%s\"\n",list);
    return(0);
}

/*
  Return 1 when list matches at least one cipher and 0 when it does not.
*/
int
#ifdef CK_ANSIC
ssl_cipher_list_ok(char * list)
#else
ssl_cipher_list_ok(list) char * list;
#endif /* CK_ANSIC */
{
    SSL_CTX * ctx;
    int rc;

    SSL_library_init();
    if (!(ctx = SSL_CTX_new(SSLv23_client_method())))
        return(0);
    rc = SSL_CTX_set_cipher_list(ctx,list) ? 1 : 0;
    SSL_CTX_free(ctx);
    ERR_clear_error();
    return(rc);
}

/*
  Set the key exchange group list of con to list using OpenSSL group
  list syntax.  OpenSSL 1.0.2 and 1.1.0 provide only the curve list API
  for TLS 1.2 ECDHE curves.

  Return 1 on success.  Return 0 when the library rejects list.  Return
  -1 when the library provides neither API.
*/
static int
ssl_set_groups(SSL * con, char * list)
{
#ifdef SSL_set1_groups_list
    return(SSL_set1_groups_list(con, list) ? 1 : 0);
#else
#ifdef SSL_set1_curves_list
    return(SSL_set1_curves_list(con, list) ? 1 : 0);
#else
    return(-1);
#endif /* SSL_set1_curves_list */
#endif /* SSL_set1_groups_list */
}

/*
  Return 1 when at least one element of list is a group that con
  accepts alone.  Elements are separated by ":" or "/".  Strip leading
  "?" and "*" prefixes.  An element starting with "-" removes a group
  and does not count.  Modifies the group list on con.  The caller must
  pass a scratch SSL.
*/
static int
ssl_groups_usable(SSL * con, char * list)
{
    char elem[64];
    char * q;
    size_t n;

    while (*list) {
        n = strcspn(list, ":/");
        if (n > 0 && n < sizeof(elem)) {
            memcpy(elem, list, n);
            elem[n] = '\0';
            for (q = elem; *q == '?' || *q == '*'; q++)
                ;
            if (*q && *q != '-' && ssl_set_groups(con, q) == 1)
                return(1);
        }
        list += n;
        if (*list)
            list++;
    }
    return(0);
}

/*
  Check list for SET AUTHENTICATION SSL GROUPS against a scratch SSL.

  Return 1 when the library accepts list.  Return 0 when the library
  rejects list.  Return -1 when the library has no group list API.
  Return -2 when list names no group that the library supports.
  OpenSSL 3.5 accepts "?NoSuchGroup" and fails every handshake.
*/
int
ssl_groups_list_ok(char * list)
{
    SSL_CTX * ctx;
    SSL * con;
    int rc;

    if (!list || !list[0])
        return(0);
    SSL_library_init();
    if (!(ctx = SSL_CTX_new(SSLv23_client_method())))
        return(0);
    if (!(con = SSL_new(ctx))) {
        SSL_CTX_free(ctx);
        return(0);
    }
    rc = ssl_set_groups(con, list);
    if (rc == 1 && !ssl_groups_usable(con, list))
        rc = -2;
    SSL_free(con);
    SSL_CTX_free(ctx);
    ERR_clear_error();
    return(rc);
}

/*
  Apply ssl_groups_list (SET AUTHENTICATION SSL GROUPS) to con.  When
  ssl_groups_list is NULL, con keeps the library default.  Return 1 on
  success.  Return 0 when the library rejects ssl_groups_list.  The
  caller must not use con when ssl_apply_groups() returns 0.
*/
int
ssl_apply_groups(SSL * con)
{
    if (!ssl_groups_list)
        return(1);
    if (ssl_set_groups(con, ssl_groups_list) == 1)
        return(1);
    debug(F110,"ssl_apply_groups rejected",ssl_groups_list,0);
    if (!inserver)
        printf("?Unusable group list \"%s\"\n",ssl_groups_list);
    return(0);
}

/*
  Return the name of the key exchange group that con negotiated, or
  NULL.  OpenSSL 3.0 and later report the group.  Older OpenSSL
  versions and LibreSSL return NULL.  A TLS 1.2 handshake with RSA key
  transport has no group.
*/
const char *
ssl_negotiated_group(SSL * con)
{
#if OPENSSL_VERSION_NUMBER >= 0x30200000L && !defined(LIBRESSL_VERSION_NUMBER)
    return(SSL_get0_group_name(con));
#else
#if OPENSSL_VERSION_NUMBER >= 0x30000000L && !defined(LIBRESSL_VERSION_NUMBER)
    int id = SSL_get_negotiated_group(con);

    return(id ? SSL_group_to_name(con, id) : NULL);
#else
    return(NULL);
#endif /* OPENSSL_VERSION_NUMBER >= 0x30000000L */
#endif /* OPENSSL_VERSION_NUMBER >= 0x30200000L */
}

/*
  Set the lowest protocol version that ctx accepts to ssl_min_version.
  Return 1 on success and 0 on failure.
*/
int
#ifdef CK_ANSIC
ssl_set_min_version(SSL_CTX * ctx)
#else
ssl_set_min_version(ctx) SSL_CTX * ctx;
#endif /* CK_ANSIC */
{
#if OPENSSL_VERSION_NUMBER >= 0x10100000L
    return(SSL_CTX_set_min_proto_version(ctx,ssl_min_version) ? 1 : 0);
#else /* OPENSSL_VERSION_NUMBER < 0x10100000L */
    long op = 0;

    if (ssl_min_version > SSL3_VERSION)
        op |= SSL_OP_NO_SSLv3;
    if (ssl_min_version > TLS1_VERSION)
        op |= SSL_OP_NO_TLSv1;
    if (ssl_min_version > TLS1_1_VERSION)
        op |= SSL_OP_NO_TLSv1_1;
    SSL_CTX_clear_options(ctx,
                          SSL_OP_NO_SSLv3|SSL_OP_NO_TLSv1|SSL_OP_NO_TLSv1_1);
    SSL_CTX_set_options(ctx,op);
    return(1);
#endif /* OPENSSL_VERSION_NUMBER >= 0x10100000L */
}

/* Return the name of protocol version v for display. */
char *
#ifdef CK_ANSIC
ssl_version_name(int v)
#else
ssl_version_name(v) int v;
#endif /* CK_ANSIC */
{
    switch (v) {
      case SSL3_VERSION:   return("SSL 3.0");
      case TLS1_VERSION:   return("TLS 1.0");
      case TLS1_1_VERSION: return("TLS 1.1");
      case TLS1_2_VERSION: return("TLS 1.2");
#ifdef TLS1_3_VERSION
      case TLS1_3_VERSION: return("TLS 1.3");
#endif /* TLS1_3_VERSION */
      default:             return("unknown");
    }
}

VOID
#ifdef CK_ANSIC
ssl_once_init(void)
#else
ssl_once_init()
#endif /* CK_ANSIC */
{
#ifndef OPENSSL_NO_COMP
    COMP_METHOD * cm;
#endif
    char * s;

    if ( !ck_ssleay_is_installed() )
        return;
/*
  Pre-OpenSSL 1.0.0 comment:
  OpenSSL does not provide for ABI compatibility between releases prior
  to version 1.0.0.  If the version does not match, it is not safe to
  assume that any function you call takes the same parameters or does
  the same thing with them.  Removing this test prior to the OpenSSL 1.0.0
  release will result in an increase in unexplained or incorrect behaviors.
  The test should be revised once OpenSSL 1.0.0 is released and we see what
  its claims are as to ABI compatibility.
*/
/*
  Post-OpenSSL 1.0.0 comment:
  OpenSSL does not provide for ABI compatibility between releases prior
  to version 1.0.0.  After 1.0, the following holds:

  Changes to last letter: security and bugfix only, no new features.
  E.g.  1.0.0->1.0.0a
  Changes to last number: new ABI compatible features.
  E.g. 1.0.0->1.0.1
  Changes to middle number: major release, ABI compatibility not guaranteed.
  E.g. 1.0.0->1.1.0

  (per Dr. Stephen Henson)
*/
#ifdef NO_OPENSSL_VERSION_CHECK
/*
 * Accept any version of OpenSSL regardless of the potential risk
 * of ABI compatibility.
 */
#define COMPAT_VERSION_MASK 0x00000000  /* MNNffppS */
#else /* NO_OPENSSL_VERSION_CHECK */
#ifdef OPENSSL_300
/*
 * Different major version or development version of OpenSSL means
 * means ABI may break compatibility.  OpenSSL >= 3.0.0
 */
#define COMPAT_VERSION_MASK 0xf000000f  /* MNNffppS, major+status */
#else /* OPENSSL_300 */
/* Different major/minor version or development version of OpenSSL
 * means ABI may break compatibility.
 * Modified by Adam Friedlander for OpenSSL >= 1.0.0
 * (See <openssl/opensslv.h> for OpenSSL version encoding details.)
 */
#define COMPAT_VERSION_MASK 0xfff0000f  /* MNNffppS, major+minor+status */
#endif /* OPENSSL_300 */
#endif /* NO_OPENSSL_VERSION_CHECK */

    debug(F111,"Kermit built for OpenSSL",OPENSSL_VERSION_TEXT,SSLEAY_VERSION_NUMBER);
    debug(F111,"OpenSSL Library",SSLeay_version(SSLEAY_VERSION),
          SSLeay());
    debug(F110,"OpenSSL Library",SSLeay_version(SSLEAY_BUILT_ON),0);
    debug(F110,"OpenSSL Library",SSLeay_version(SSLEAY_CFLAGS),0);
    debug(F110,"OpenSSL Library",SSLeay_version(SSLEAY_PLATFORM),0);

    /* The following test is suggested by Richard Levitte */
    /* if (((OPENSSL_VERSION_NUMBER ^ OpenSSL_version_num()) & 0xffffff0f) */
    /* Modified by Adam Friedlander for OpenSSL >= 1.0.0 */
    if (SSLEAY_VERSION_NUMBER > SSLeay()
        || ((SSLEAY_VERSION_NUMBER ^ SSLeay()) & COMPAT_VERSION_MASK)
#ifdef OS2
/* DG 2024-08-05: Not sure what the point of this was. Presumably the goal was
 *    to prevent updated OpenSSL libraries from being used, though why you'd
 *    want to do that I'm not sure. Might have been to do with how Kermit 95s
 *    SSH code was built way back in the early 2000s I guess. Today Kermit 95s
 *    use of OpenSSL is largely the same as how C-Kermit uses it on other
 *    platforms so I don't see any reason to treat it differently here.
 *
 * JA 2025-11-20: Kermit 95 was a commercial product that shipped with its own
 *    version of OpenSSL which included the exact set of crypto algorithms for
 *    which Columbia University was granted an export license and excluded all
 *    algorithms for which there might be patent claims.
 *
 *    In addition, on both Windows and OS/2 there was no equivalent of
 *    Assemblies https://learn.microsoft.com/en-us/windows/win32/msi/assemblies
 *    to ensure that only the desired DLL could be loaded by LoadLibrary().
 *    The check below ensured that only the custom built OpenSSL DLL against
 *    which Kermit 95 was built could be loaded.
 *
        || ckstrcmp(OPENSSL_VERSION_TEXT,(char *)SSLeay_version(SSLEAY_VERSION),-1,1)
 */
#endif /* OS2 */
         ) {
        ssl_installed = 0;
         debug(F111,"OpenSSL Version does not match.  Built with",
             SSLeay_version(SSLEAY_VERSION),SSLEAY_VERSION_NUMBER);
        printf("?OpenSSL libraries do not match required version:\r\n");
        printf("  . C-Kermit built with %s\r\n",OPENSSL_VERSION_TEXT);
        printf("  . Version found  %s\r\n",SSLeay_version(SSLEAY_VERSION));
#ifdef OPENSSL_300
        printf("  OpenSSL versions 3.0.0 or newer must be the same\r\n");
        printf("  major version number, and Kermit may not be used with\r\n");
        printf("  a version of OpenSSL older than the one supplied at\r\n");
        printf("  compilation time.\r\n");
#else /* OPENSSL_300 */
        printf("  OpenSSL versions 1.0.0 or newer must be the same\r\n");
        printf("  major and minor version number, and Kermit may not\r\n");
        printf("  be used with a version of OpenSSL older than the one\r\n");
        printf("  supplied at compile time.\r\n");
#endif /* OPENSSL_300 */

        s = "R";
#ifdef SOLARIS
        printf("  Set CD_LIBRARY_PATH for %s.\r\n",OPENSSL_VERSION_TEXT);
        s = " Or r";
#endif  /* SOLARIS */

#ifdef HPUX
        printf("  Set SHLIB_PATH for %s.\r\n",OPENSSL_VERSION_TEXT);
        s = " Or r";
#endif  /* HPUX */

#ifdef AIX
        printf("  Set LIBPATH for %s.\r\n",OPENSSL_VERSION_TEXT);
        s = " Or r";
#endif  /* AIX */

#ifdef LINUX
        printf("  Set LD_LIBRARY_PATH for %s.\r\n",OPENSSL_VERSION_TEXT);
        s = " Or r";
#endif  /* LINUX */

        printf(" %sebuild C-Kermit from source on this computer to make \
versions agree.\r\n",s);

#ifdef KTARGET
        {
            char * kts;
            kts = KTARGET;
            if (!kts) kts = "";
            if (!*kts) kts = "(unknown)";
            printf("  C-Kermit makefile target: %s\r\n",kts);
        }
#endif  /* KTARGET */
        printf("  Or if that is what you did then try to find out why\r\n");
        printf("  the program loader (image activator) is choosing a\r\n");
        printf("  different OpenSSL library than the one specified in \
the build.\r\n\r\n");
        printf("  All SSL/TLS features disabled.\r\n\r\n");
        bleep(BP_FAIL);
#ifdef SSLDLL
        ck_ssl_unloaddll();
        ck_crypto_unloaddll();
#endif /* SSLDLL */
        return;
    }

    /* init things so we will get meaningful error messages
     * rather than numbers
     */
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
    /* OpenSSL 3.0+: use the new init functions */
    OPENSSL_init_ssl(OPENSSL_INIT_LOAD_SSL_STRINGS
#ifdef OPENSSL_INIT_ADD_ALL_CIPHERS
                     | OPENSSL_INIT_ADD_ALL_CIPHERS
#endif
#ifdef OPENSSL_INIT_ADD_ALL_DIGESTS
                     | OPENSSL_INIT_ADD_ALL_DIGESTS
#endif
                     , NULL);
#else
    SSL_load_error_strings();

#ifdef SSHBUILTIN
    OPENSSL_add_all_algorithms_noconf();
#else
    /* SSL_library_init() only loads those ciphers needed for SSL */
    SSL_library_init();
#endif /* SSHBUILTIN */
#endif /* OPENSSL_VERSION_NUMBER >= 3.0.0 */

#ifndef OPENSSL_NO_COMP
#ifdef ZLIB
    cm = COMP_zlib();
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    if (cm != NULL && COMP_get_type(cm) != NID_undef) {
#else
    if (cm != NULL && cm->type != NID_undef) {
#endif
        SSL_COMP_add_compression_method(0xe0, cm); /* EAY's ZLIB ID */
    }
#endif /* ZLIB */
#ifdef NID_rle_compression
    cm = COMP_rle();
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    if (cm != NULL && COMP_get_type(cm) != NID_undef)
#else
    if (cm != NULL && cm->type != NID_undef)
#endif
        SSL_COMP_add_compression_method(0xe1, cm); /* EAY's RLE ID */
#endif /* NID_rle_compression */
#endif /* OPENSSL_NO_COMP */

    /* Ensure the Random number generator has enough entropy */
    if ( !RAND_status() ) {
        char buffer[256]="";
        int rc1 = -1, rc2 = 1;  /* assume failure and success */

        debug(F110,"ssl_once_init","!RAND_status()",0);

        if ( ssl_rnd_file == NULL ) {
            debug(F110,"ssl_rnd_file","ssl_rnd_file is NULL",0);
            RAND_file_name(buffer,256);
            if ( buffer[0] )
                makestr(&ssl_rnd_file, buffer);
            else
                makestr(&ssl_rnd_file,".rnd");
        }
        debug(F110,"ssl_rnd_file",ssl_rnd_file,0);

#ifndef OPENSSL_NO_EGD                    /* ifdef Bernard Spil 12/2015 */
        rc1 = RAND_egd(ssl_rnd_file);
        debug(F111,"ssl_once_init","RAND_egd()",rc1);
        if ( rc1 <= 0 ) {
            rc2 = RAND_load_file(ssl_rnd_file, -1);
            debug(F111,"ssl_once_init","RAND_load_file()",rc2);
        }
#endif /* OPENSSL_NO_EGD */

        /* No other seed source: refuse SSL and TLS */
        if ( !RAND_status() ) {
            debug(F110,"ssl_once_init","Unable to initialize PRNG",0);
            printf(" Unable to load 'random state'\n");
            printf(" SSL and TLS are unavailable.\n");
            printf(" Use SET AUTH SSL RANDOM-FILE <file> command to provide random data.\n");
            printf(" Specified file will be overwritten with new random data after use.\n");
            return;
        }

        if ( ssl_rnd_file ) {
            int rc = RAND_write_file(ssl_rnd_file);
            debug(F111,"ssl_once_init","RAND_write_file()",rc);
        }
    }

#ifdef NT
    // Initialize additional OID types for use when saving certs to a file
    OBJ_create("2.99999.3","SET.ex3","SET x509v3 extension 3");
#endif /* NT */

    /* make sure we have somewhere we can log errors to */
    bio_err=BIO_new(BIO_s_mem());

    debug(F100,"ssl_once_init() complete","",0);
}

/*
  Return 1 if name is an IPv4 or IPv6 address literal, 0 if it is a
  host name.  SNI carries host names only.
*/
int
#ifdef CK_ANSIC
ssl_hostisaddr(char * name)
#else
ssl_hostisaddr(name) char * name;
#endif /* CK_ANSIC */
{
    char * p;
    if (strchr(name,':'))               /* IPv6 */
      return(1);
    for (p = name; *p; p++)
      if (!isdigit((unsigned char)*p) && *p != '.')
        return(0);
    return(1);                          /* Digits and dots: IPv4 */
}

/*
  ssl_tn_init() marks ssl_ctx, tls_ctx and crl_store as needing the
  default certificate locations.  ssl_load_default_paths() loads them
  for the context of con before its handshake.  Reading the system CA
  bundle takes several milliseconds.  A connection that starts neither
  SSL nor TLS does not read it.
*/
static int ssl_ctx_paths_pending = 0;
static int tls_ctx_paths_pending = 0;
static int crl_paths_pending = 0;

static VOID
#ifdef CK_ANSIC
ssl_load_default_paths(SSL * con)
#else
ssl_load_default_paths(con) SSL * con;
#endif /* CK_ANSIC */
{
    SSL_CTX * ctx;

    if (!con)
      return;
    ctx = SSL_get_SSL_CTX(con);
    if (ctx && ctx == ssl_ctx && ssl_ctx_paths_pending) {
        debug(F100,"ssl_load_default_paths ssl_ctx","",0);
        SSL_CTX_set_default_verify_paths(ssl_ctx);
        ssl_ctx_paths_pending = 0;
    }
    if (ctx && ctx == tls_ctx && tls_ctx_paths_pending) {
        debug(F100,"ssl_load_default_paths tls_ctx","",0);
        SSL_CTX_set_default_verify_paths(tls_ctx);
        tls_ctx_paths_pending = 0;
    }
    if (crl_paths_pending) {
        debug(F100,"ssl_load_default_paths crl_store","",0);
        if (crl_store)
          X509_STORE_set_default_paths(crl_store);
        crl_paths_pending = 0;
    }
}

int
#ifdef CK_ANSIC
ssl_tn_init(int mode)
#else
ssl_tn_init(mode) int mode;
#endif /* CK_ANSIC */
{
#ifdef KRB5
    extern char * k5_keytab;
    extern char * krb5_d_srv;
#endif /* KRB5 */
    static int last_ssl_mode = -1;
    SSL * ssl_conx=NULL, * tls_conx=NULL;

    ssl_initialized = 0;

    if ( !ck_ssleay_is_installed() )
        return(0);

    debug(F111,"ssl_tn_init","mode",mode);

    if (ssl_debug_flag)
        printf("SSL_DEBUG_FLAG on\r\n");

    if (last_ssl_mode != mode) {
        if (ssl_ctx) {
            SSL_CTX_free(ssl_ctx);
            ssl_ctx = NULL;
        }
        if (tls_ctx) {
            SSL_CTX_free(tls_ctx);
            tls_ctx = NULL;
        }
    }

    if ( (last_ssl_mode != mode) || !ssl_ctx || !tls_ctx ) {
        if ( mode == SSL_CLIENT ) {
            ssl_ctx=(SSL_CTX *)SSL_CTX_new(SSLv23_client_method());
            /* This can fail because we do not have RSA available */
            if ( !ssl_ctx ) {
                debug(F110,"ssl_tn_init","SSLv23_client_method failed",0);
                last_ssl_mode = -1;
                return(0);
            }
            /*
              TLS 1.0 is the new default as of 5 Feb 2015.
              Previously this was commented out because
              "too many web servers still do not support TLSv1".
              Now we try TLS 1.0 first, falling back to SSL 2.3
              and SSL 3.0 in that order.  Maybe there should be
              an option not to fall back.

              2022-09-06: 7+ years later and TLS 1.0/1.1 are now deprecated and
                usually disabled for security reasons. Use TLS_client_method
                where available as this negotiates the newest version of TLS
                supported by both ends. Else use TLS 1.2 or 1.0.
        */

#if OPENSSL_VERSION_NUMBER >= 0x10100000L
            /* OpenSSL >= 1.1.0: Negotiate the best TLS version possible */
            tls_ctx=(SSL_CTX *)SSL_CTX_new(TLS_client_method());
#else /* OPENSSL_VERSION_NUMBER < 0x10100000L */
            /* OpenSSL 1.0.2: ssl_set_min_version() sets the minimum */
            tls_ctx=(SSL_CTX *)SSL_CTX_new(SSLv23_client_method());
#endif /* OPENSSL_VERSION_NUMBER >= 0x10100000L */
            if ( tls_ctx ) {
                debug(F110,"ssl_tn_init","TLS_client_method OK",0);
            } else {
                debug(F110,"ssl_tn_init","TLS_client_method failed",0);
                /* This can fail because we do not have RSA available */
                tls_ctx=(SSL_CTX *)SSL_CTX_new(SSLv23_client_method());
                if ( !tls_ctx ) {
                    debug(F110,"ssl_tn_init","SSLv23_client_method OK",0);
                } else {
                    debug(F110,"ssl_tn_init","SSLv23_client_method failed",0);
#if !defined(OPENSSL_NO_SSL3) && OPENSSL_VERSION_NUMBER < 0x40000000L
                    /* ifdef Bernard Spil 12/2015 */
                    tls_ctx=(SSL_CTX *)SSL_CTX_new(SSLv3_client_method());
#endif /* !OPENSSL_NO_SSL3 && OPENSSL_VERSION_NUMBER < 0x40000000L */
                    if ( !tls_ctx ) {
                        debug(F110,
                              "ssl_tn_init","TLS_client_method failed",0);
                        debug(F110,
                              "ssl_tn_init","All SSL client methods failed",0);
                        last_ssl_mode = -1;
                        return(0);
                    }
                }
            }
#ifdef USE_CERT_CB
            SSL_CTX_set_client_cert_cb(ssl_ctx,ssl_client_cert_callback);
            SSL_CTX_set_client_cert_cb(tls_ctx,ssl_client_cert_callback);
#endif /* USE_CERT_CB */
        } else if (mode == SSL_SERVER) {
            /* We are a server */

#if OPENSSL_VERSION_NUMBER >= 0x10100000L
            /* Since OpenSSL 1.1.0, SSLv23_server_method() has been renamed to
             * TLS_server_method with the old name #defined to the new one. This
             * is still the case in OpenSSL 3.1 but perhaps someday the old name
             * will disappear so for OpenSSL 1.1.0 and newer we'll just use the
             * new name. */

            ssl_ctx=(SSL_CTX *)SSL_CTX_new(TLS_server_method());
            /* This can fail because we do not have RSA available */
            if ( !ssl_ctx ) {
                debug(F110,"ssl_tn_init","TLS_server_method failed",0);
                last_ssl_mode = -1;
                return(0);
            }

            tls_ctx=(SSL_CTX *)SSL_CTX_new(TLS_server_method());

            if ( !tls_ctx ) {
                debug(F110,"ssl_tn_init","TLS_server_method failed",0);
                last_ssl_mode = -1;
                return(0);
            }

#else /* OPENSSL_VERSION_NUMBER < 0x10100000L */

            ssl_ctx=(SSL_CTX *)SSL_CTX_new(SSLv23_server_method());
            /* This can fail because we do not have RSA available */
            if ( !ssl_ctx ) {
                debug(F110,"ssl_tn_init","SSLv23_server_method failed",0);
                last_ssl_mode = -1;
                return(0);
            }

            tls_ctx=(SSL_CTX *)SSL_CTX_new(SSLv23_server_method());
            /* This can fail because we do not have RSA available */
            if ( !tls_ctx ) {
                debug(F110,"ssl_tn_init","SSLv23_server_method failed",0);
                tls_ctx=(SSL_CTX *)SSL_CTX_new(TLSv1_server_method());
            }
            if ( !tls_ctx ) {
                debug(F110,"ssl_tn_init","TLSv1_server_method failed",0);
                last_ssl_mode = -1;
                return(0);
            }
#endif /* OPENSSL_VERSION_NUMBER >= 0x10100000L */
        } else /* Unknown mode */
            return(0);

        if ( !inserver ) {
            SSL_CTX_set_default_passwd_cb(ssl_ctx,
                                   (pem_password_cb *)ssl_passwd_callback);
            SSL_CTX_set_default_passwd_cb(tls_ctx,
                                   (pem_password_cb *)ssl_passwd_callback);
        }

        /* for SSL switch on all the interoperability and bug
         * workarounds so that we will communicate with people
         * that cannot read poorly written specs :-)
         * for TLS be sure to prevent use of SSLv2
         */
        SSL_CTX_set_options(ssl_ctx,SSL_OP_ALL|SSL_OP_NO_SSLv2);
        SSL_CTX_set_options(tls_ctx,
                 SSL_OP_NO_SSLv2|SSL_OP_SINGLE_DH_USE|SSL_OP_EPHEMERAL_RSA);

        SSL_CTX_set_info_callback(ssl_ctx,ssl_client_info_callback);
        SSL_CTX_set_info_callback(tls_ctx,ssl_client_info_callback);

        /* Set the proper caching mode */
        if ( mode == SSL_SERVER ) {
            SSL_CTX_set_session_cache_mode(ssl_ctx,SSL_SESS_CACHE_SERVER);
            SSL_CTX_set_session_cache_mode(tls_ctx,SSL_SESS_CACHE_SERVER);
        } else {
            SSL_CTX_set_session_cache_mode(ssl_ctx,SSL_SESS_CACHE_CLIENT);
            SSL_CTX_set_session_cache_mode(tls_ctx,SSL_SESS_CACHE_CLIENT);
        }
        SSL_CTX_set_session_id_context(ssl_ctx,(CHAR *)"1",1);
        SSL_CTX_set_session_id_context(tls_ctx,(CHAR *)"2",1);
#ifndef OS2
        ssl_ctx_paths_pending = 1;
        tls_ctx_paths_pending = 1;
#endif /* OS2 */
    }

    /* SET AUTHENTICATION SSL MINIMUM-VERSION can change between calls. */
    if (!ssl_set_min_version(ssl_ctx) || !ssl_set_min_version(tls_ctx)) {
        debug(F110,"ssl_tn_init","ssl_set_min_version failed",0);
        return(0);
    }

    /* The server uses defaults for the certificate files. */
    /* The client does not.                                */
    if (mode == SSL_SERVER) {
        char cert_filepath[CKMAXPATH+1];
        const char * defdir = NULL;
        DH * dh = NULL;
        int n = 0;

        defdir = getenv("SSL_CERT_DIR");
        if ( !defdir ) {
#ifdef OS2
            defdir = exedir;
#else /* OS2 */
            defdir = X509_get_default_cert_dir();
#endif /* OS2 */
            debug(F110,"ssl_tn_init - setting default directory to",defdir,0);
        }
        if ( !defdir )
            defdir = "";

        if (!ssl_rsa_cert_file) {
            /* we need to know the fullpath to the location of the
            * certificate that we will be running with as we cannot
            * be sure of the cwd when we are launched
            */
            n = snprintf(cert_filepath, sizeof(cert_filepath), "%s/%s",
                defdir, "telnetd-rsa.pem");
            if (n < 0 || (size_t)n >= sizeof(cert_filepath)) {
                debug(F110, "ssl_tn_init", "cert_filepath truncation", 0);
                last_ssl_mode = -1;
                return(0);
            }
            if (zchki(cert_filepath) > 0)
                makestr(&ssl_rsa_cert_file,cert_filepath);
        }
        if (ssl_rsa_cert_file && !ssl_rsa_key_file) {
            /* we need to know the fullpath to the location of the
            * certificate that we will be running with as we cannot
            * be sure of the cwd when we are launched
            */
            n = snprintf(cert_filepath, sizeof(cert_filepath), "%s/%s",
                defdir, "telnetd-rsa-key.pem");
            if (n < 0 || (size_t)n >= sizeof(cert_filepath)) {
                debug(F110, "ssl_tn_init", "cert_filepath truncation", 0);
                last_ssl_mode = -1;
                return(0);
            }
            if (zchki(cert_filepath) > 0)
                makestr(&ssl_rsa_key_file,cert_filepath);
        }
        if (!ssl_dsa_cert_file) {
            /* we need to know the fullpath to the location of the
            * certificate that we will be running with as we cannot
            * be sure of the cwd when we are launched
            */
            n = snprintf(cert_filepath, sizeof(cert_filepath), "%s/%s",
                defdir, "telnetd-dsa.pem");
            if (n < 0 || (size_t)n >= sizeof(cert_filepath)) {
                debug(F110, "ssl_tn_init", "cert_filepath truncation", 0);
                last_ssl_mode = -1;
                return(0);
            }
            if (zchki(cert_filepath) > 0)
                makestr(&ssl_dsa_cert_file,cert_filepath);
        }
        if (ssl_dsa_cert_file && !ssl_dsa_key_file) {
            /* we need to know the fullpath to the location of the
            * certificate that we will be running with as we cannot
            * be sure of the cwd when we are launched
            */
            n = snprintf(cert_filepath, sizeof(cert_filepath), "%s/%s",
                defdir, "telnetd-dsa-key.pem");
            if (n < 0 || (size_t)n >= sizeof(cert_filepath)) {
                debug(F110, "ssl_tn_init", "cert_filepath truncation", 0);
                last_ssl_mode = -1;
                return(0);
            }
            if (zchki(cert_filepath) > 0)
                makestr(&ssl_dsa_key_file,cert_filepath);
        }
        if (!ssl_crl_dir) {
            /* we need to know the fullpath to the location of the
            * certificate that we will be running with as we cannot
            * be sure of the cwd when we are launched
            */
            n = snprintf(cert_filepath, sizeof(cert_filepath), "%s/crl",
                defdir);
            if (n < 0 || (size_t)n >= sizeof(cert_filepath)) {
                debug(F110, "ssl_tn_init", "cert_filepath truncation", 0);
                last_ssl_mode = -1;
                return(0);
            }
            if (zchki(cert_filepath) > 0)
                makestr(&ssl_crl_dir,cert_filepath);
        }

        if (ssl_only_flag && !tls_load_certs(ssl_ctx,ssl_con,1)) {
            debug(F110,"ssl_tn_init","Unable to load SSL certs",0);
            last_ssl_mode = -1;
            return(0);
        }
        if (tls_only_flag && !tls_load_certs(tls_ctx,tls_con,1)) {
            debug(F110,"ssl_tn_init","Unable to load TLS certs",0);
            last_ssl_mode = -1;
            return(0);
        }

        if ( (last_ssl_mode != mode) || !ssl_ctx || !tls_ctx ) {
            /* we may require a temp 512 bit RSA key because of the
             * wonderful way export things work ... if so we generate
             * one now!
             */

#if OPENSSL_VERSION_NUMBER < 0x30000000L
            SSL_CTX_set_tmp_rsa_callback(ssl_ctx, tmp_rsa_cb);
            SSL_CTX_set_tmp_dh_callback( ssl_ctx, tmp_dh_cb);
            SSL_CTX_set_tmp_rsa_callback(tls_ctx, tmp_rsa_cb);
            SSL_CTX_set_tmp_dh_callback( tls_ctx, tmp_dh_cb);

            dh = tmp_dh_cb(NULL,0,512);
            SSL_CTX_set_tmp_dh(ssl_ctx,dh);
            SSL_CTX_set_tmp_dh(tls_ctx,dh);
#if OPENSSL_VERSION_NUMBER < 0x10100000L && defined(SSL_CTX_set_ecdh_auto)
            /* OpenSSL 1.0.2 servers require ecdh_auto to offer ECDHE.
               OpenSSL 1.1.0 and later enable ECDHE automatically. */
            SSL_CTX_set_ecdh_auto(ssl_ctx, 1);
            SSL_CTX_set_ecdh_auto(tls_ctx, 1);
#endif
#else
            /* OpenSSL 3+: temporary RSA/DH callbacks and raw DH/RSA APIs are
             * deprecated. Providers will provide appropriate ephemeral keys
             * so we skip installing legacy callbacks.
             */
#endif

            /* The following code is only called if we are using a
             * certificate with an RSA public key and where the
             * certificate has a key length less than 512 bits or is
             * marked for signing only.  This is so we can support
             * the greatest legal privacy level with exportable clients.
             */

#if OPENSSL_VERSION_NUMBER < 0x30000000L
            if (SSL_CTX_need_tmp_RSA(ssl_ctx) ||
                 SSL_CTX_need_tmp_RSA(tls_ctx))
            {
                RSA *rsa = NULL;

                if ( ssl_debug_flag )
                    printf("Generating temp (512 bit) RSA key ...\r\n");

/* Prefer EVP key generation and extract an RSA when needed. */
                {
                    EVP_PKEY *pkey = evp_generate_rsa_key(512);
                    if (pkey) {
                        rsa = evp_pkey_get1_rsa(pkey);
                        EVP_PKEY_free(pkey);
                    }
                }

#if OPENSSL_VERSION_NUMBER < 0x30000000L
                if (!rsa) {
                    rsa = RSA_new();
                    if (rsa) {
                        int error = RSA_generate_key_ex(rsa,512,get_RSA_F4(),NULL);
                        if (error == 0) {
                            RSA_free(rsa);
                            rsa = NULL;
                        }
                    }
                }
#endif

                if ( ssl_debug_flag )
                    printf("Generation of temp (512 bit) RSA key done\r\n");

                if (rsa) {
                    if (SSL_CTX_need_tmp_RSA(ssl_ctx)) {
                        if (!SSL_CTX_set_tmp_rsa(ssl_ctx,rsa)) {
                            if ( ssl_debug_flag )
                                printf(
  "Failed to assign generated temp RSA key to SSL!\r\n");
                        }
                    }
                    if (SSL_CTX_need_tmp_RSA(tls_ctx)) {
                        if (!SSL_CTX_set_tmp_rsa(tls_ctx,rsa)) {
                            if ( ssl_debug_flag )
                                printf(
  "Failed to assign generated temp RSA key to TLS!\r\n");
                        }
                    }
                    RSA_free(rsa);
                    if ( ssl_debug_flag )
                        printf("Assigned temp (512 bit) RSA key\r\n");
                }
            }
#else
            /* OpenSSL 3+: providers supply ephemeral keys; no legacy temp RSA needed */
#endif
        }
    }

    /* OS/2 and Windows load certificates from the Kermit directories.
     * Elsewhere ssl_load_default_paths() loads the standard locations
     * before the handshake.
     */

#ifdef OS2
#ifdef NT
    {
        /* The defaults in the SSL crypto library are not appropriate for OS/2 */
        char path[CKMAXPATH];

        ckmakmsg(path,CKMAXPATH,exedir,"certs",NULL,NULL);
        if (isdir(path) &&
            SSL_CTX_load_verify_locations(tls_ctx,NULL,path) == 1)  {
            debug(F110,"ssl_tn_init certificate verify dir",path,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification Directory: %s\r\n",path);
            SSL_CTX_load_verify_locations(ssl_ctx,NULL,path);
        }
        ckmakmsg(path,CKMAXPATH,GetAppData(1),"kermit 95/certs",NULL,NULL);
        if (isdir(path) &&
            SSL_CTX_load_verify_locations(tls_ctx,NULL,path) == 1)  {
            debug(F110,"ssl_tn_init certificate verify dir",path,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification Directory: %s\r\n",path);
            SSL_CTX_load_verify_locations(ssl_ctx,NULL,path);
        }
        ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/certs",NULL,NULL);
        if (isdir(path) &&
            SSL_CTX_load_verify_locations(tls_ctx,NULL,path) == 1)  {
            debug(F110,"ssl_tn_init certificate verify dir",path,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification Directory: %s\r\n",path);
            SSL_CTX_load_verify_locations(ssl_ctx,NULL,path);
        }
        ckmakmsg(path,CKMAXPATH,exedir,"ca_certs.pem",NULL,NULL);
        if (zchki(path) > 0 &&
            SSL_CTX_load_verify_locations(tls_ctx,path,NULL) == 1) {
            debug(F110,"ssl_tn_init certificate verify file",path,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification File: %s\r\n",path);
            SSL_CTX_load_verify_locations(ssl_ctx,path,NULL);
        }
        ckmakmsg(path,CKMAXPATH,GetAppData(1),"kermit 95/ca_certs.pem",NULL,NULL);
        if (zchki(path) > 0 &&
            SSL_CTX_load_verify_locations(tls_ctx,path,NULL) == 1) {
            debug(F110,"ssl_tn_init certificate verify file",path,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification File: %s\r\n",path);
            SSL_CTX_load_verify_locations(ssl_ctx,path,NULL);
        }
        ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/ca_certs.pem",NULL,NULL);
        if (zchki(path) > 0 &&
            SSL_CTX_load_verify_locations(tls_ctx,path,NULL) == 1) {
            debug(F110,"ssl_tn_init certificate verify file",path,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification File: %s\r\n",path);
            SSL_CTX_load_verify_locations(ssl_ctx,path,NULL);
        }
    }
#else /* NT */
    {
        /* The defaults in the SSL crypto library are not appropriate for OS/2 */
        char path[CKMAXPATH];

        ckmakmsg(path,CKMAXPATH,exedir,"certs",NULL,NULL);
        if (isdir(path) &&
            SSL_CTX_load_verify_locations(tls_ctx,NULL,path) == 1)  {
            debug(F110,"ssl_tn_init certificate verify dir",path,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification Directory: %s\r\n",path);
            SSL_CTX_load_verify_locations(ssl_ctx,NULL,path);
        }
        ckmakmsg(path,CKMAXPATH,exedir,"ca_certs.pem",NULL,NULL);
        if (zchki(path) > 0 &&
            SSL_CTX_load_verify_locations(tls_ctx,path,NULL) == 1) {
            debug(F110,"ssl_tn_init certificate verify file",path,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification File: %s\r\n",path);
            SSL_CTX_load_verify_locations(ssl_ctx,path,NULL);
        }
    }
#endif /* NT */
#endif /* OS2 */

    if (ssl_verify_file) {
        if (zchki(ssl_verify_file) > 0 &&
            SSL_CTX_load_verify_locations(tls_ctx,ssl_verify_file,NULL) == 1) {
            debug(F110,"ssl_tn_init certificate verify file",ssl_verify_file,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification File: %s\r\n",ssl_verify_file);
            SSL_CTX_load_verify_locations(ssl_ctx,ssl_verify_file,NULL);
        }
    }
    if (ssl_verify_dir && isdir(ssl_verify_dir)) {
        if (SSL_CTX_load_verify_locations(tls_ctx,NULL,ssl_verify_dir) == 1)  {
            debug(F110,"ssl_tn_init certificate verify dir",ssl_verify_dir,0);
            if (ssl_debug_flag)
                printf("  Certificate Verification Directory: %s\r\n",ssl_verify_dir);
            SSL_CTX_load_verify_locations(ssl_ctx,NULL,ssl_verify_dir);
        }
    }
    if (mode == SSL_SERVER) {
        SSL_CTX_set_verify(ssl_ctx,
                     ssl_verify_flag?ssl_verify_flag|SSL_VERIFY_CLIENT_ONCE:0,
                           ssl_server_verify_callback);
        SSL_CTX_set_verify(tls_ctx,
                     ssl_verify_flag?ssl_verify_flag|SSL_VERIFY_CLIENT_ONCE:0,
                           ssl_server_verify_callback);
    } else {
        SSL_CTX_set_verify(ssl_ctx,ssl_verify_flag,
                           ssl_client_verify_callback);
        SSL_CTX_set_verify(tls_ctx,ssl_verify_flag,
                           ssl_client_verify_callback);
    }

    /* Free the existing CRL Store */
    if (crl_store) {
        X509_STORE_free(crl_store);
        crl_store = NULL;
    }
    crl_paths_pending = 0;

    /* set up the new CRL Store */
    crl_store = X509_STORE_new();
    if (crl_store) {
#ifdef OS2
        char path[CKMAXPATH];

        ckmakmsg(path,CKMAXPATH,exedir,"crls",NULL,NULL);
        if (isdir(path) &&
            X509_STORE_load_locations(crl_store,NULL,path) == 1) {
            debug(F110,"ssl_tn_init crl dir",path,0);
            if (ssl_debug_flag)
                printf("  CRL Directory: %s\r\n",path);
        }
#ifdef NT
        ckmakmsg(path,CKMAXPATH,GetAppData(1),"kermit 95/crls",NULL,NULL);
        if (isdir(path) &&
            X509_STORE_load_locations(crl_store,NULL,path) == 1) {
            debug(F110,"ssl_tn_init crl dir",path,0);
            if (ssl_debug_flag)
                printf("  CRL Directory: %s\r\n",path);
        }
        ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/crls",NULL,NULL);
        if (isdir(path) &&
            X509_STORE_load_locations(crl_store,NULL,path) == 1) {
            debug(F110,"ssl_tn_init crl dir",path,0);
            if (ssl_debug_flag)
                printf("  CRL Directory: %s\r\n",path);
        }
#endif /* NT */

        ckmakmsg(path,CKMAXPATH,exedir,"ca_crls.pem",NULL,NULL);
        if (zchki(path) > 0 &&
            X509_STORE_load_locations(crl_store,path,NULL) == 1) {
            debug(F110,"ssl_tn_init crl file",path,0);
            if (ssl_debug_flag)
                printf("  CRL File: %s\r\n",path);
        }
#ifdef NT
        ckmakmsg(path,CKMAXPATH,GetAppData(1),"kermit 95/ca_crls.pem",NULL,NULL);
        if (zchki(path) > 0 &&
            X509_STORE_load_locations(crl_store,path,NULL) == 1) {
            debug(F110,"ssl_tn_init crl file",path,0);
            if (ssl_debug_flag)
                printf("  CRL File: %s\r\n",path);
        }
        ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/ca_crls.pem",NULL,NULL);
        if (zchki(path) > 0 &&
            X509_STORE_load_locations(crl_store,path,NULL) == 1) {
            debug(F110,"ssl_tn_init crl file",path,0);
            if (ssl_debug_flag)
                printf("  CRL File: %s\r\n",path);
        }
#endif /* NT */
#endif /* OS2 */

        if (ssl_crl_file || ssl_crl_dir) {
            if (ssl_crl_file && zchki(ssl_crl_file) > 0 &&
                X509_STORE_load_locations(crl_store,ssl_crl_file,NULL) == 1) {
                debug(F110,"ssl_tn_init crl file",ssl_crl_file,0);
                if (ssl_debug_flag)
                    printf("  CRL File: %s\r\n",ssl_crl_file);
            }
            if (ssl_crl_dir && isdir(ssl_crl_dir) &&
                X509_STORE_load_locations(crl_store,NULL,ssl_crl_dir) == 1) {
                debug(F110,"ssl_tn_init crl dir",ssl_crl_dir,0);
                if (ssl_debug_flag)
                    printf("  CRL Directory: %s\r\n",ssl_crl_dir);
            }
        }
#ifndef OS2
        else {
            crl_paths_pending = 1;
        }
#endif /* OS2 */
    }

#ifndef COMMENT
    ssl_conx = ssl_con;
    ssl_con=(SSL *)SSL_new(ssl_ctx);
    if ( !ssl_con ) {
        debug(F110,"ssl_tn_init","SSL_new(ssl_con) failed",0);
        last_ssl_mode = -1;
        ssl_con = ssl_conx;
        return(0);
    }
    if (ssl_conx) {
        if ( mode == SSL_CLIENT ) {
            SSL_set_session(ssl_con, SSL_get_session(ssl_conx));
        }
#ifdef SSL_KRB5
                if (ssl_conx->kssl_ctx) {
                        kssl_ctx_free(ssl_conx->kssl_ctx);
                        ssl_conx->kssl_ctx = NULL;
                }
#endif /* SSL_KRB5 */
        SSL_free(ssl_conx);
        ssl_conx = NULL;
    }
    tls_conx = tls_con;
    tls_con=(SSL *)SSL_new(tls_ctx);
    if ( !tls_con ) {
        debug(F110,"ssl_tn_init","SSL_new(tls_con) failed",0);
        last_ssl_mode = -1;
        tls_con = tls_conx;
        return(0);
    }
    if (tls_conx) {
        if ( mode == SSL_CLIENT )
            SSL_set_session(tls_con, SSL_get_session(tls_conx));
#ifdef SSL_KRB5
                if (tls_conx->kssl_ctx) {
                        kssl_ctx_free(tls_conx->kssl_ctx);
                        tls_conx->kssl_ctx = NULL;
                }
#endif /* SSL_KRB5 */
        SSL_free(tls_conx);
        tls_conx = NULL;
    }
#else /* COMMENT */
    /* I don't know why this does not work to reuse the connection. */
    if ( ssl_con ) {
        SSL_clear(ssl_con);
        SSL_set_session(ssl_con,NULL);
        SSL_set_accept_state(ssl_con) ;
    } else {
        ssl_con=(SSL *)SSL_new(ssl_ctx);
        if (!ssl_con) {
            debug(F110,"ssl_tn_init","SSL_new(ssl_ctx) failed",0);
            last_ssl_mode = -1;
            ssl_con = ssl_conx;
            return(0);
        }
    }

    if ( tls_con ) {
        SSL_clear(tls_con);
        SSL_set_session(tls_con,NULL);
        SSL_set_accept_state(tls_con) ;
    } else {
        tls_con=(SSL *)SSL_new(tls_ctx);
        if ( !tls_con ) {
            debug(F110,"ssl_tn_init","SSL_new(tls_ctx) failed",0);
            last_ssl_mode = -1;
            tls_con = tls_conx;
            return(0);
        }
    }
#endif /* COMMENT */



#ifdef SSL_KRB5
#ifndef KRB5_SERVICE_NAME
#define KRB5_SERVICE_NAME    "host"
#endif

    if (ssl_con->kssl_ctx == NULL)
        ssl_con->kssl_ctx = kssl_ctx_new();
    if (tls_con->kssl_ctx == NULL)
    tls_con->kssl_ctx = kssl_ctx_new();
    if (mode == SSL_SERVER) {
        if (ssl_con->kssl_ctx != NULL)
            kssl_ctx_setstring(ssl_con->kssl_ctx, KSSL_KEYTAB, k5_keytab);
        if (tls_con->kssl_ctx != NULL)
            kssl_ctx_setstring(tls_con->kssl_ctx, KSSL_KEYTAB, k5_keytab);
    } else {
        if (ssl_con->kssl_ctx != NULL)
          kssl_ctx_setstring(ssl_con->kssl_ctx, KSSL_SERVER, szHostName);
        if (tls_con->kssl_ctx != NULL)
          kssl_ctx_setstring(tls_con->kssl_ctx, KSSL_SERVER, szHostName);
    }
    kssl_ctx_setstring(ssl_con->kssl_ctx, KSSL_SERVICE,
                        krb5_d_srv ? krb5_d_srv : KRB5_SERVICE_NAME);
    kssl_ctx_setstring(tls_con->kssl_ctx, KSSL_SERVICE,
                        krb5_d_srv ? krb5_d_srv : KRB5_SERVICE_NAME);
#endif /* SSL_KRB5 */

    /* Send the host name (SNI) unless the host is an address literal */
    if (mode == SSL_CLIENT && szTlsHostName[0] &&
        !ssl_hostisaddr(szTlsHostName)) {
        if (!SSL_set_tlsext_host_name(ssl_con, szTlsHostName))
          debug(F100,"ssl_tn_init SSL_set_tlsext_host_name failed","",0);
        if (!SSL_set_tlsext_host_name(tls_con, szTlsHostName))
          debug(F100,"ssl_tn_init SSL_set_tlsext_host_name failed","",0);
    }

    if (!ssl_apply_cipher_list(ssl_con) || !ssl_apply_cipher_list(tls_con) ||
        !ssl_apply_groups(ssl_con) || !ssl_apply_groups(tls_con)) {
        last_ssl_mode = -1;
        return(0);
    }

    ssl_verify_depth = -1;

    if ( ssl_debug_flag )
        printf("SSL/TLS init done!\r\n");

    ssl_initialized = 1;
    last_ssl_mode = mode;
    debug(F110,"ssl_tn_init","done",0);
    return(1);
}

#ifndef NOHTTP
int
#ifdef CK_ANSIC
ssl_http_init(char * hostname)
#else
ssl_http_init(hostname) char * hostname;
#endif /* CK_ANSIC */
{
#ifdef KRB5
    extern char * k5_keytab;
    extern char * krb5_d_srv;
#endif /* KRB5 */
    SSL * tls_conx=NULL;

    ssl_http_initialized = 0;

    if ( !ck_ssleay_is_installed() )
        return(0);
    debug(F110,"ssl_http_init",hostname,0);

    if (ssl_debug_flag)
        printf("SSL_DEBUG_FLAG on\r\n");

    if (!tls_http_ctx ) {
        /*
          TLS 1.0 is the new default as of 5 Feb 2015.
          Previously this was commented out because
          "too many web servers still do not support TLSv1".
          Now we try TLS 1.0 first, falling back to SSL 2.3
          and SSL 3.0 in that order.  Maybe there should be
          an option not to fall back.

          2022-09-06: 7+ years later and TLS 1.0/1.1 are now deprecated and
            usually disabled for security reasons. Use TLS_client_method where
            available as this negotiates the newest version of TLS supported by
            both ends. Else use TLS 1.2 or 1.0.
        */

#if OPENSSL_VERSION_NUMBER >= 0x10100000L
        /* OpenSSL >= 1.1.0: Negotiate the best TLS version possible */
        tls_http_ctx=(SSL_CTX *)SSL_CTX_new(TLS_client_method());
#else /* OPENSSL_VERSION_NUMBER < 0x10100000L */
        /* OpenSSL 1.0.2: ssl_set_min_version() sets the minimum */
        tls_http_ctx=(SSL_CTX *)SSL_CTX_new(SSLv23_client_method());
#endif /* OPENSSL_VERSION_NUMBER >= 0x10100000L */
        if ( tls_http_ctx ) {
            debug(F110,"ssl_http_init","TLS_client_method OK",0);
        }
    }
    if (!tls_http_ctx)
        return(0);
    if (!ssl_set_min_version(tls_http_ctx)) {
        debug(F110,"ssl_http_init","ssl_set_min_version failed",0);
        return(0);
    }
    SSL_CTX_set_default_passwd_cb(tls_http_ctx,
                                  (pem_password_cb *)ssl_passwd_callback);

    /* for SSL switch on all the interoperability and bug
     * workarounds so that we will communicate with people
     * who cannot read poorly written specs :-)
     * for TLS be sure to prevent use of SSLv2
     */
    SSL_CTX_set_options(tls_http_ctx,
            SSL_OP_NO_SSLv2|SSL_OP_SINGLE_DH_USE|SSL_OP_EPHEMERAL_RSA);

    SSL_CTX_set_info_callback(tls_http_ctx,ssl_client_info_callback);

#ifndef COMMENT
    SSL_CTX_set_session_cache_mode(tls_http_ctx,SSL_SESS_CACHE_CLIENT);
    SSL_CTX_set_session_id_context(tls_http_ctx,(CHAR *)"3",1);
#else /* COMMENT */
    SSL_CTX_set_session_cache_mode(tls_http_ctx,SSL_SESS_CACHE_OFF);
#endif /* COMMENT */

    /* make sure we will find certificates in the standard
     * location ... otherwise we don't look anywhere for
     * these things which is going to make client certificate
     * exchange rather useless :-)
     */

#ifdef OS2
#ifdef NT
    {
        /* The defaults in the SSL crypto library are not appropriate for OS/2 */
        char path[CKMAXPATH];

        ckmakmsg(path,CKMAXPATH,exedir,"certs",NULL,NULL);
        if (SSL_CTX_load_verify_locations(tls_http_ctx,NULL,path) == 0)  {
            debug(F110,"ssl_http_init unable to load path",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load verify-dir: %s\r\n",path);
        }

        ckmakmsg(path,CKMAXPATH,GetAppData(1),"kermit 95/certs",NULL,NULL);
        if (SSL_CTX_load_verify_locations(tls_http_ctx,NULL,path) == 0)  {
            debug(F110,"ssl_http_init unable to load path",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load verify-dir: %s\r\n",path);
        }

        ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/certs",NULL,NULL);
        if (SSL_CTX_load_verify_locations(tls_http_ctx,NULL,path) == 0)  {
            debug(F110,"ssl_http_init unable to load path",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load verify-dir: %s\r\n",path);
        }

        ckmakmsg(path,CKMAXPATH,exedir,"ca_certs.pem",NULL,NULL);
        if (SSL_CTX_load_verify_locations(tls_http_ctx,path,NULL) == 0) {
            debug(F110,"ssl_http_init unable to load path",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load verify-file: %s\r\n",path);
        }

        ckmakmsg(path,CKMAXPATH,GetAppData(1),"kermit 95/ca_certs.pem",NULL,NULL);
        if (SSL_CTX_load_verify_locations(tls_http_ctx,path,NULL) == 0) {
            debug(F110,"ssl_http_init unable to load path",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load verify-file: %s\r\n",path);
        }

        ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/ca_certs.pem",NULL,NULL);
        if (SSL_CTX_load_verify_locations(tls_http_ctx,path,NULL) == 0) {
            debug(F110,"ssl_http_init unable to load path",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load verify-file: %s\r\n",path);
        }
    }
#else /* NT */
    {
        /* The defaults in the SSL crypto library are not appropriate for OS/2 */
        char path[CKMAXPATH];

        ckmakmsg(path,CKMAXPATH,exedir,"certs",NULL,NULL);
        if (SSL_CTX_load_verify_locations(tls_http_ctx,NULL,path) == 0)  {
            debug(F110,"ssl_http_init unable to load path",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load verify-dir: %s\r\n",path);
        }
        ckmakmsg(path,CKMAXPATH,exedir,"ca_certs.pem",NULL,NULL);
        if (SSL_CTX_load_verify_locations(tls_http_ctx,path,NULL) == 0) {
            debug(F110,"ssl_http_init unable to load path",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load verify-file: %s\r\n",path);
        }
    }
#endif /* NT */
#else /* OS2 */
    SSL_CTX_set_default_verify_paths(tls_http_ctx);
#endif /* OS2 */

    if (ssl_verify_file &&
        SSL_CTX_load_verify_locations(tls_http_ctx,ssl_verify_file,NULL) == 0)  {
        debug(F110,"ssl_http_init unable to load ssl_verify_file",ssl_verify_file,0);
        if (ssl_debug_flag)
            printf("?Unable to load verify-file: %s\r\n",ssl_verify_file);
    }
    if (ssl_verify_dir &&
        SSL_CTX_load_verify_locations(tls_http_ctx,NULL,ssl_verify_dir) == 0)  {
        debug(F110,"ssl_http_init unable to load ssl_verify_dir",ssl_verify_dir,0);
        if (ssl_debug_flag)
            printf("?Unable to load verify-dir: %s\r\n",ssl_verify_dir);
    }

    SSL_CTX_set_verify(tls_http_ctx,ssl_verify_flag,
                           ssl_client_verify_callback);

    /* Free the existing CRL Store */
    if (crl_store) {
        X509_STORE_free(crl_store);
        crl_store = NULL;
    }
    crl_paths_pending = 0;

    /* set up the new CRL Store */
    crl_store = X509_STORE_new();
    if (crl_store) {
#ifdef OS2
        char path[CKMAXPATH];

        ckmakmsg(path,CKMAXPATH,exedir,"crls",NULL,NULL);
        if (X509_STORE_load_locations(crl_store,NULL,path) == 0) {
            debug(F110,"ssl_http_init unable to load dir",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load crl-dir: %s\r\n",path);
        }
#ifdef NT
        ckmakmsg(path,CKMAXPATH,GetAppData(1),"kermit 95/crls",NULL,NULL);
        if (X509_STORE_load_locations(crl_store,NULL,path) == 0) {
            debug(F110,"ssl_http_init unable to load dir",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load crl-dir: %s\r\n",path);
        }
        ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/crls",NULL,NULL);
        if (X509_STORE_load_locations(crl_store,NULL,path) == 0) {
            debug(F110,"ssl_http_init unable to load dir",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load crl-dir: %s\r\n",path);
        }
#endif /* NT */

        ckmakmsg(path,CKMAXPATH,exedir,"ca_crls.pem",NULL,NULL);
        if (X509_STORE_load_locations(crl_store,path,NULL) == 0) {
            debug(F110,"ssl_http_init unable to load file",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load crl-file: %s\r\n",path);
        }
#ifdef NT
        ckmakmsg(path,CKMAXPATH,GetAppData(1),"kermit 95/ca_crls.pem",NULL,NULL);
        if (X509_STORE_load_locations(crl_store,path,NULL) == 0) {
            debug(F110,"ssl_http_init unable to load file",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load crl-file: %s\r\n",path);
        }
        ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/ca_crls.pem",NULL,NULL);
        if (X509_STORE_load_locations(crl_store,path,NULL) == 0) {
            debug(F110,"ssl_http_init unable to load file",path,0);
            if (ssl_debug_flag)
                printf("?Unable to load crl-file: %s\r\n",path);
        }
#endif /* NT */
#endif /* OS2 */

        if (ssl_crl_file || ssl_crl_dir) {
            if (ssl_crl_file &&
                X509_STORE_load_locations(crl_store,ssl_crl_file,NULL) == 0) {
                debug(F110,"ssl_http_init unable to load ssl_crl_file",ssl_crl_file,0);
                if (ssl_debug_flag)
                    printf("?Unable to load crl-file: %s\r\n",ssl_crl_file);
            }
            if (ssl_crl_dir &&
                X509_STORE_load_locations(crl_store,NULL,ssl_crl_dir) == 0) {
                debug(F110,"ssl_http_init unable to load ssl_crl_dir",ssl_crl_dir,0);
                if (ssl_debug_flag)
                    printf("?Unable to load crl-dir: %s\r\n",ssl_crl_dir);
            }
        } else {
            X509_STORE_set_default_paths(crl_store);
        }
    }

#ifndef COMMENT
    tls_conx = tls_http_con;
    tls_http_con=(SSL *)SSL_new(tls_http_ctx);
    if ( !tls_http_con ) {
        debug(F110,"ssl_http_init","SSL_new(tls_http_con) failed",0);
        tls_http_con = tls_conx;
        return(0);
    }
    if (tls_conx) {
        SSL_set_session(tls_http_con, SSL_get_session(tls_conx));
#ifdef SSL_KRB5
                if (tls_conx->kssl_ctx) {
                        kssl_ctx_free(tls_conx->kssl_ctx);
                        tls_conx->kssl_ctx = NULL;
                }
#endif /* SSL_KRB5 */
        SSL_free(tls_conx);
        tls_conx = NULL;
    }
#else /* COMMENT */
    /* I don't know why this does not work to reuse the connection. */
    if ( tls_http_con ) {
        SSL_clear(tls_http_con);
        SSL_set_session(tls_http_con,NULL);
        SSL_set_accept_state(tls_http_con) ;
    } else {
        tls_http_con=(SSL *)SSL_new(tls_http_ctx);
        if ( !tls_http_con ) {
            debug(F110,"ssl_http_init","SSL_new(tls_http_ctx) failed",0);
            tls_http_con = tls_conx;
            return(0);
        }
    }
#endif /* COMMENT */

    if (!SSL_set_tlsext_host_name(tls_http_con, hostname)) {
        debug(F100, "ssl_http_init: SSL_set_tlsext_host_name failed", "", 0);
    }

#ifdef SSL_KRB5
#ifndef KRB5_SERVICE_NAME
#define KRB5_SERVICE_NAME    "host"
#endif

    if (tls_http_con->kssl_ctx == NULL)
    tls_http_con->kssl_ctx = kssl_ctx_new();
    if (tls_http_con->kssl_ctx != NULL)
        kssl_ctx_setstring(tls_http_con->kssl_ctx, KSSL_SERVER, hostname);

    kssl_ctx_setstring(tls_http_con->kssl_ctx, KSSL_SERVICE,
                        krb5_d_srv ? krb5_d_srv : KRB5_SERVICE_NAME);
#endif /* SSL_KRB5 */

    if (!ssl_apply_cipher_list(tls_http_con) ||
        !ssl_apply_groups(tls_http_con))
        return(0);

    ssl_verify_depth = -1;

    if ( ssl_debug_flag )
        printf("SSL/TLS init done!\r\n");

    ssl_http_initialized = 1;
    return(1);
}
#endif /* NOHTTP */

char *
#ifdef CK_ANSIC
ssl_get_dNSName(SSL *ssl)
#else
ssl_get_dNSName(ssl) SSL * ssl;
#endif  /* CK_ANSIC */
{
    static char *dns = NULL;
    X509 *server_cert = NULL;
    int i;
    X509_EXTENSION *ext = NULL;
    STACK_OF(GENERAL_NAME) *ialt = NULL;
    GENERAL_NAME *gen = NULL;

    if ( dns ) {
        free(dns);
        dns = NULL;
    }

    if ((server_cert = SSL_get_peer_certificate(ssl))) {
        if ((i = X509_get_ext_by_NID(server_cert, NID_subject_alt_name, -1))<0)
            goto cleanup;
        if (!(ext = (X509_EXTENSION *)X509_get_ext(server_cert, i)))
            goto cleanup;
        X509V3_add_standard_extensions();
        if (!(ialt = X509V3_EXT_d2i(ext)))
            goto cleanup;
        for (i = 0; i < sk_GENERAL_NAME_num(ialt); i++) {
            gen = sk_GENERAL_NAME_value(ialt, i);
            if (gen->type == GEN_DNS) {
                if (!gen->d.ia5 || !CK_ASN1_STRING_LEN(gen->d.ia5))
                  continue;             /* Empty: look at the next one */
                if (strlen((const char *)CK_ASN1_STRING_DATA(gen->d.ia5)) !=
                    (size_t)CK_ASN1_STRING_LEN(gen->d.ia5)) {
                    /* Ignoring IA5String containing null character */
                    continue;
                }
                dns = malloc(CK_ASN1_STRING_LEN(gen->d.ia5) + 1);
                if (dns) {
                    memcpy(dns, CK_ASN1_STRING_DATA(gen->d.ia5),
                           CK_ASN1_STRING_LEN(gen->d.ia5));
                    dns[CK_ASN1_STRING_LEN(gen->d.ia5)] = 0;
                }
                break;
            }
        }
#ifndef LIBRESSL_VERSION_NUMBER
        /* This function was removed in LibreSSL 3.9
         *     https://github.com/libressl/portable/issues/1050
         * In both LibreSSL 3.9 and OpenSSL 3.4, X509V3_add_standard_extensions
         * does nothing so possibly there is nothing to clean up these days.
         *        -- DG
         */
        X509V3_EXT_cleanup();
#endif /* LIBRESSL_VERSION_NUMBER */
    }
cleanup:
    if (ialt)           GENERAL_NAMES_free(ialt); /* Stack and entries */
    if (server_cert)    X509_free(server_cert);
    return dns;
}

char *
#ifdef CK_ANSIC
ssl_get_commonName(SSL *ssl)
#else
ssl_get_commonName(ssl) SSL * ssl;
#endif  /* CK_ANSIC */
{
    static char name[256];
    int name_text_len;
    int err;
    X509 *server_cert;

    name_text_len = 0;
    if ((server_cert = SSL_get_peer_certificate(ssl))) {
        name_text_len =
            X509_NAME_get_text_by_NID(X509_get_subject_name(server_cert),
                                      NID_commonName, name, sizeof(name));
        X509_free(server_cert);
    }
    if (name_text_len <= 0) {
        /* Common Name was empty or not retrieved */
        err = 0;
    } else if (strlen(name) != (size_t)name_text_len) {
        /* Ignoring Common Name containing null character */
        err = 0;
    } else {
        err = 1;
    }
    if (err > 0)
      return name;
    else
      return NULL;
}

char *
#ifdef CK_ANSIC
ssl_get_issuer_name(SSL *ssl)
#else
ssl_get_issuer_name(ssl) SSL * ssl;
#endif  /* CK_ANSIC */
{
    static char name[256];
    X509 *server_cert;

    name[0] = '\0';
    if ((server_cert = SSL_get_peer_certificate(ssl))) {
        x509_name_oneline_buf(X509_get_issuer_name(server_cert), name, sizeof(name));
        X509_free(server_cert);
        return name;
    }
    else {
        return NULL;
    }
}

char *
#ifdef CK_ANSIC
ssl_get_subject_name(SSL *ssl)
#else
ssl_get_subject_name(ssl) SSL * ssl;
#endif  /* CK_ANSIC */
{
    static char name[256];
    X509 *server_cert;

    name[0] = '\0';
     if ((server_cert = SSL_get_peer_certificate(ssl))) {
         x509_name_oneline_buf(X509_get_subject_name(server_cert), name, sizeof(name));
       X509_free(server_cert);
       return name;
    }
    else
        return NULL;
}

/*
  This one is (very much!) based on work by
  Ralf S. Engelschall <rse@engelschall.com>.
  Comments by Ralf.
*/
int
ssl_verify_crl(int ok, X509_STORE_CTX *ctx)
{
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    X509_OBJECT *obj;
#else
    X509_OBJECT obj;
#endif
    X509_NAME *subject = NULL;
    X509_NAME *issuer = NULL;
    X509 *xs = NULL;
    X509_CRL *crl = NULL;
    X509_REVOKED *revoked = NULL;
    X509_STORE_CTX * store_ctx = NULL;
    long serial;
    BIO *bio = NULL;
    int i, n, rc;
    char *cp;
    char *cp2;

    /*
     * Unless a revocation store for CRLs was created we
     * cannot do any CRL-based verification, of course.
     */
    if (!crl_store)
        return ok;

#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    obj = X509_OBJECT_new();
    if (!obj)
        return(ok);
#else
    memset((char *)&obj, 0, sizeof(obj));
#endif

    store_ctx = X509_STORE_CTX_new();
    if ( !store_ctx ) {
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
        X509_OBJECT_free(obj);
#endif
        return(ok);
    }

    /*
     * Determine certificate ingredients in advance
     */
    xs      = X509_STORE_CTX_get_current_cert(ctx);
    subject = (X509_NAME *)X509_get_subject_name(xs);
    issuer  = (X509_NAME *)X509_get_issuer_name(xs);

    /*
     * OpenSSL provides the general mechanism to deal with CRLs but does not
     * use them automatically when verifying certificates, so we do it
     * explicitly here. We will check the CRL for the currently checked
     * certificate, if there is such a CRL in the store.
     *
     * We come through this procedure for each certificate in the certificate
     * chain, starting with the root-CA's certificate. At each step we've to
     * both verify the signature on the CRL (to make sure it's a valid CRL)
     * and it's revocation list (to make sure the current certificate isn't
     * revoked).  But because to check the signature on the CRL we need the
     * public key of the issuing CA certificate (which was already processed
     * one round before), we've a little problem. But we can both solve it and
     * at the same time optimize the processing by using the following
     * verification scheme (idea and code snippets borrowed from the GLOBUS
     * project):
     *
     * 1. We'll check the signature of a CRL in each step when we find a CRL
     *    through the _subject_ name of the current certificate. This CRL
     *    itself will be needed the first time in the next round, of course.
     *    But we do the signature processing one round before this where the
     *    public key of the CA is available.
     *
     * 2. We'll check the revocation list of a CRL in each step when
     *    we find a CRL through the _issuer_ name of the current certificate.
     *    This CRLs signature was then already verified one round before.
     *
     * This verification scheme allows a CA to revoke its own certificate as
     * well, of course.
     */

    /*
     * Try to retrieve a CRL corresponding to the _subject_ of
     * the current certificate in order to verify it's integrity.
     */
    X509_STORE_CTX_init(store_ctx, crl_store, NULL, NULL);
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    rc = X509_STORE_get_by_subject(store_ctx, X509_LU_CRL, subject, obj);
    X509_STORE_CTX_cleanup(store_ctx);
    crl = X509_OBJECT_get0_X509_CRL(obj);
#else
    rc = X509_STORE_get_by_subject(store_ctx, X509_LU_CRL, subject, &obj);
    X509_STORE_CTX_cleanup(store_ctx);
    crl = obj.data.crl;
#endif
    if (rc > 0 && crl != NULL) {
        /*
         * Verify the signature on this CRL
         */
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
        if (X509_CRL_verify(crl, X509_get0_pubkey(xs)) <= 0) {
#else
        if (X509_CRL_verify(crl, X509_get_pubkey(xs)) <= 0) {
#endif
            fprintf(stderr, "Invalid signature on CRL!\n");
            X509_STORE_CTX_set_error(ctx, X509_V_ERR_CRL_SIGNATURE_FAILURE);
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
            X509_OBJECT_free(obj);
#else
            X509_OBJECT_free_contents(&obj);
#endif
            X509_STORE_CTX_free(store_ctx);
            return 0;
        }

        /*
         * Check date of CRL to make sure it's not expired
         */
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
        i = X509_cmp_current_time(X509_CRL_get0_nextUpdate(crl));
#else
        i = X509_cmp_current_time(X509_CRL_get_nextUpdate(crl));
#endif
        if (i == 0) {
            fprintf(stderr, "Found CRL has invalid nextUpdate field.\n");
            X509_STORE_CTX_set_error(ctx,
                                    X509_V_ERR_ERROR_IN_CRL_NEXT_UPDATE_FIELD);
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
            X509_OBJECT_free(obj);
#else
            X509_OBJECT_free_contents(&obj);
#endif
            X509_STORE_CTX_free(store_ctx);
            return 0;
        }
        if (i < 0) {
            fprintf(stderr,
"Found CRL is expired - revoking all certificates until you get updated CRL.\n"
                    );
            X509_STORE_CTX_set_error(ctx, X509_V_ERR_CRL_HAS_EXPIRED);
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
            X509_OBJECT_free(obj);
#else
            X509_OBJECT_free_contents(&obj);
#endif
            X509_STORE_CTX_free(store_ctx);
            return 0;
        }
#if OPENSSL_VERSION_NUMBER < 0x10100005L
        X509_OBJECT_free_contents(&obj);
#endif
    }

    /*
     * Try to retrieve a CRL corresponding to the _issuer_ of
     * the current certificate in order to check for revocation.
     * The issuer lookup needs an empty object.
     */
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    X509_OBJECT_free(obj);
    obj = X509_OBJECT_new();
    if (!obj) {
        X509_STORE_CTX_free(store_ctx);
        return(ok);
    }
#else
    memset((char *)&obj, 0, sizeof(obj));
#endif
    X509_STORE_CTX_init(store_ctx, crl_store, NULL, NULL);
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    rc = X509_STORE_get_by_subject(store_ctx, X509_LU_CRL, issuer, obj);
    X509_STORE_CTX_free(store_ctx);            /* calls X509_STORE_CTX_cleanup() */
    crl = X509_OBJECT_get0_X509_CRL(obj);
#else
    rc = X509_STORE_get_by_subject(store_ctx, X509_LU_CRL, issuer, &obj);
    X509_STORE_CTX_free(store_ctx);             /* calls X509_STORE_CTX_cleanup() */
    crl = obj.data.crl;
#endif
    if (rc > 0 && crl != NULL) {
        /*
         * Check if the current certificate is revoked by this CRL
         */
        n = sk_X509_REVOKED_num(X509_CRL_get_REVOKED(crl));
        for (i = 0; i < n; i++) {
            revoked = sk_X509_REVOKED_value(X509_CRL_get_REVOKED(crl), i);
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
            if (ASN1_INTEGER_cmp(X509_REVOKED_get0_serialNumber(revoked),
                                 X509_get_serialNumber(xs)) == 0) { // }

                serial = ASN1_INTEGER_get(X509_REVOKED_get0_serialNumber(revoked));
#else
            if (ASN1_INTEGER_cmp(revoked->serialNumber,
                                 X509_get_serialNumber(xs)) == 0) {

                serial = ASN1_INTEGER_get(revoked->serialNumber);
#endif
                cp = x509_name_oneline_alloc(issuer);
                if (cp) free(cp);

                X509_STORE_CTX_set_error(ctx, X509_V_ERR_CERT_REVOKED);
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
                X509_OBJECT_free(obj);
#else
                X509_OBJECT_free_contents(&obj);
#endif
                return 0;
            }
        }
#if OPENSSL_VERSION_NUMBER < 0x10100005L
        X509_OBJECT_free_contents(&obj);
#endif
    }
#if OPENSSL_VERSION_NUMBER >= 0x10100005L
    X509_OBJECT_free(obj);                  /* Found or not */
#endif
    return ok;
}

char *
#ifdef CK_ANSIC
tls_userid_from_client_cert(SSL *ssl)
#else
tls_userid_from_client_cert(ssl) SSL * ssl;
#endif  /* CK_ANSIC */
{
    /* DavidG 2022-09-05: On Windows and OS/2, X509_to_user is expected to be
     * provided by a user-supplied DLL as described here:
     *   http://www.columbia.edu/kermit/security70.html#x3.1.4
     * This DLL would normally be loaded in ckossl.c (search for X5092UID) but
     * at the moment that only happens when K95 is built with SSLDLL. SSLDLL is
     * only compatible with OpenSSL 0.9.x so in practice X509_to_user is never
     * available. It wouldn't be hard to make it work without SSLDLL if needed.
     */
#ifndef OS2 /* [jt] 2013/11/21 - K-95 doesn't have X509_to_user */
    static char cn[256];
    static char *r = cn;
    int err;
    X509 *client_cert;

    if ((client_cert = SSL_get_peer_certificate(ssl))) {
        /* call the custom function */
        err = X509_to_user(client_cert, cn, sizeof(cn));
        X509_free(client_cert);
        if (err)
            return r = NULL;
        else
            return r;
    }
    else
        return r = NULL;
#else
    return NULL;
#endif /* OS2 */
}

unsigned char **
tls_get_SAN_objs(SSL * ssl, int type)
/* returns NULL or an array of malloc'ed objects of type `type' from the server's
 * subjectAltName, remember to free() them all!
 */
{
#define NUM_SAN_OBJS 64
    static unsigned char *objs[NUM_SAN_OBJS];
    unsigned char **rv = NULL;
    X509 *server_cert = NULL;
    int i, j;
    X509_EXTENSION *ext = NULL;
    STACK_OF(GENERAL_NAME) *ialt = NULL;
    GENERAL_NAME *gen = NULL;

    memset(objs, 0, sizeof(objs));
    if ((server_cert = SSL_get_peer_certificate(ssl))) {
        if ((i = X509_get_ext_by_NID(server_cert, NID_subject_alt_name, -1)) < 0)
            goto eject;
        if (!(ext = (X509_EXTENSION *)X509_get_ext(server_cert, i)))
            goto eject;
        X509V3_add_standard_extensions();
        if (!(ialt = X509V3_EXT_d2i(ext)))
            goto eject;
        rv = objs;
        for (i = 0, j = 0; i < sk_GENERAL_NAME_num(ialt) && j < NUM_SAN_OBJS - 2; i++) {
            gen = sk_GENERAL_NAME_value(ialt, i);
            /* The use of V_ASN1_CONTEXT_SPECIFIC is because OpenSSL 0.9.6 defined its
             * types | V_ASN1_CONTEXT_SPECIFIC.  0.9.7 does not.  In case, we are built
             * with one and linked to the other we use this hack.
             */
            if ((gen->type | V_ASN1_CONTEXT_SPECIFIC) == (type | V_ASN1_CONTEXT_SPECIFIC)) {
                ASN1_STRING * as = NULL;
                if ((type | V_ASN1_CONTEXT_SPECIFIC) ==
                    (GEN_OTHERNAME | V_ASN1_CONTEXT_SPECIFIC)) {
                    /* An otherName holds a typed value.  Use string ones. */
                    ASN1_TYPE * v = gen->d.otherName ?
                      gen->d.otherName->value : NULL;
                    if (v && (v->type == V_ASN1_UTF8STRING ||
                              v->type == V_ASN1_IA5STRING ||
                              v->type == V_ASN1_PRINTABLESTRING))
                      as = v->value.asn1_string;
                } else
                  as = gen->d.ia5;
                if (!as || !CK_ASN1_STRING_LEN(as))
                  continue;             /* Empty: look at the next one */
                if (strlen((const char *)CK_ASN1_STRING_DATA(as)) !=
                    (size_t)CK_ASN1_STRING_LEN(as)) {
                    /* Ignoring a string containing a null character */
                    continue;
                }
                objs[j] = malloc(CK_ASN1_STRING_LEN(as) + 1);
                if (objs[j]) {
                    memcpy(objs[j], CK_ASN1_STRING_DATA(as),
                           CK_ASN1_STRING_LEN(as));
                    objs[j][CK_ASN1_STRING_LEN(as)] = 0;
                    j++;
                }
            }
        }
#ifndef LIBRESSL_VERSION_NUMBER
        /* This function was removed in LibreSSL 3.9
         *     https://github.com/libressl/portable/issues/1050
         * In both LibreSSL 3.9 and OpenSSL 3.4, X509V3_add_standard_extensions
         * does nothing so possibly there is nothing to clean up these days.
         *        -- DG
         */
        X509V3_EXT_cleanup();
#endif /* LIBRESSL_VERSION_NUMBER */
    }
eject:
    if (ialt)           GENERAL_NAMES_free(ialt); /* Stack and entries */
    if (server_cert)    X509_free(server_cert);
    return rv;
}


/*
  Copy the IPv4 addresses from the server certificate's subjectAltName
  into addrs[], up to max of them.  Only iPAddress entries of exactly
  4 bytes are IPv4; 16-byte IPv6 entries are skipped.  Returns the
  number copied.
*/
static int
tls_get_SAN_ipv4(SSL * ssl, struct in_addr * addrs, int max)
{
    X509 *server_cert = NULL;
    X509_EXTENSION *ext = NULL;
    STACK_OF(GENERAL_NAME) *ialt = NULL;
    GENERAL_NAME *gen = NULL;
    int i, n = 0;

    if (!(server_cert = SSL_get_peer_certificate(ssl)))
      return(0);
    if ((i = X509_get_ext_by_NID(server_cert, NID_subject_alt_name, -1)) >= 0
        && (ext = (X509_EXTENSION *)X509_get_ext(server_cert, i))
        && (ialt = X509V3_EXT_d2i(ext))) {
        for (i = 0; i < sk_GENERAL_NAME_num(ialt) && n < max; i++) {
            gen = sk_GENERAL_NAME_value(ialt, i);
            if ((gen->type | V_ASN1_CONTEXT_SPECIFIC) !=
                (GEN_IPADD | V_ASN1_CONTEXT_SPECIFIC) || !gen->d.ia5)
              continue;
            if (CK_ASN1_STRING_LEN(gen->d.ia5) != (int)sizeof(struct in_addr))
              continue;
            memcpy(&addrs[n++], CK_ASN1_STRING_DATA(gen->d.ia5),
                   sizeof(struct in_addr));
        }
    }
    if (ialt)
      GENERAL_NAMES_free(ialt);
    X509_free(server_cert);
    return(n);
}





static int
show_hostname_warning(char *s1, char *s2)
{
    char prefix[1024];
    int ok = 1;
    setverbosity();
    ckmakxmsg(prefix,1024,
              "Warning: Hostname (\"", s1,
              "\") does not match server's certificate (\"", s2, "\")",
              NULL,NULL,NULL,NULL,NULL,NULL,NULL);
    if (ssl_verify_flag)
        ok = ssl_confirm(prefix, "Continue? (Y/N) ");
    else if (verbosity)
        printf("%s",prefix);
    return(ok);
}


#define NUM_SAN_IPV4 64                 /* IPv4 SANs examined */

/*
  Check that the server's certificate names hostname.  Returns 0 if it
  does, or if the user accepts the mismatch warning, else -1.

  An address is matched against the iPAddress entries, IPv4 or IPv6,
  and a name against the dNSName entries, or the commonName when there
  are none.  A wildcard matches only as the leftmost label.
*/
int
ssl_check_server_name(SSL * ssl, char * hostname)
{
    unsigned char ** dNSName;

    setverbosity();
    if (verbosity && !inserver) {
        if ((dNSName = tls_get_SAN_objs(ssl,GEN_DNS))) {
            int i = 0;
            for (i = 0; dNSName[i]; i++) {
                printf("Certificate[0] altSubjectName DNS=%s\r\n",dNSName[i]);
                free(dNSName[i]);
            }
        }
        {
            struct in_addr sanip[NUM_SAN_IPV4];
            int i, n = tls_get_SAN_ipv4(ssl, sanip, NUM_SAN_IPV4);

            for (i = 0; i < n; i++)
              printf("Certificate[0] altSubjectName IPAddr=%s\r\n",
                     inet_ntoa(sanip[i]));
        }
        if ((dNSName = tls_get_SAN_objs(ssl,GEN_EMAIL))) {
            int i = 0;
            for (i = 0; dNSName[i]; i++) {
                printf("Certificate[0] altSubjectName Email=%s\r\n",dNSName[i]);
                free(dNSName[i]);
            }
        }
        if ((dNSName = tls_get_SAN_objs(ssl,GEN_URI))) {
            int i = 0;
            for (i = 0; dNSName[i]; i++) {
                printf("Certificate[0] altSubjectName URI=%s\r\n",dNSName[i]);
                free(dNSName[i]);
            }
        }
        if ((dNSName = tls_get_SAN_objs(ssl,GEN_OTHERNAME))) {
            int i = 0;
            for (i = 0; dNSName[i]; i++) {
                printf("Certificate[0] altSubjectName Other=%s\r\n",dNSName[i]);
                free(dNSName[i]);
            }
        }
    }

    {
        X509 * cert;
        int ok, isaddr;
        char * shown;

        if (!(cert = SSL_get_peer_certificate(ssl)))
          return(-1);
        isaddr = ssl_hostisaddr(hostname);
        if (isaddr)
          ok = (X509_check_ip_asc(cert, hostname, 0) == 1);
        else
          ok = (X509_check_host(cert, hostname, strlen(hostname), 0,
                                NULL) == 1);
        X509_free(cert);
        if (ok)
          return(0);
        if (isaddr) {                   /* Name an address for the warning */
            struct in_addr sanip[NUM_SAN_IPV4];
            int n = tls_get_SAN_ipv4(ssl, sanip, NUM_SAN_IPV4);
            shown = (n > 0) ? inet_ntoa(sanip[n - 1]) : "NO IP IN CERT";
        } else if (!(shown = ssl_get_dNSName(ssl)) &&
                   !(shown = ssl_get_commonName(ssl))) {
            shown = "UNKNOWN";
        }
        return(show_hostname_warning(hostname, shown) ? 0 : -1);
    }
}

/* Is 'user' authorized to access the system without a login */
int
tls_is_user_valid(SSL * ssl, const char *user)
{
#ifndef OS2              /* [jt] 2013/11/21 - K-95 doesn't have X509_userok */
    X509 *client_cert;
    int r = 0;

    if ( !ssl || !user || !user[0] )
        return(0);

    if (!(client_cert = SSL_get_peer_certificate(ssl)))
        return 0;

    /* Use user supplied function */
    r = X509_userok(client_cert,user);

    X509_free(client_cert);
    return r;
#else
    return 0;
#endif /* OS2 */
}

int
tls_is_anon(int x)
{
    char buf[128];
    const SSL_CIPHER * cipher;
    SSL * ssl = NULL;

    switch ( x ) {
#ifndef NOFTP
#ifndef SYSFTP
    case 1:     /* ftp command */
        if ( ssl_ftp_active_flag )
            ssl = ssl_ftp_con;
        else
            return(0);
        break;
    case 2:     /* ftp data */
        if ( ssl_ftp_data_active_flag )
            ssl = ssl_ftp_data_con;
        else
            return(0);
        break;
#endif /* SYSFTP */
#endif /* NOFTP */
    default:
        if (tls_active_flag)
            ssl = tls_con;
        else if (ssl_active_flag)
            ssl = ssl_con;
        else
            return(0);
    }

    cipher = SSL_get_current_cipher(ssl);
    if (SSL_CIPHER_description(cipher,buf,sizeof(buf))) {
        if (ckindex("Au=None",buf,0,0,0) != 0)
            return(1);                  /* anonymous */
        return(0);                  /* known */
    } else {
        /* could not get cipher description.  Assume anonymous */
        return(1);
    }
}

int
tls_is_krb5(int x)
{
    char buf[128];
    const SSL_CIPHER * cipher;
    SSL * ssl = NULL;

    switch ( x ) {
#ifndef NOFTP
#ifndef SYSFTP
    case 1:     /* ftp command */
        if ( ssl_ftp_active_flag )
            ssl = ssl_ftp_con;
        else
            return(0);
        break;
    case 2:     /* ftp data */
        if ( ssl_ftp_data_active_flag )
            ssl = ssl_ftp_data_con;
        else
            return(0);
        break;
#endif /* SYSFTP */
#endif /* NOFTP */
#ifndef NOHTTP
    case 3:
        if ( tls_http_active_flag )
            ssl = tls_http_con;
        break;
#endif /* NOHTTP */
    default:
        if (tls_active_flag)
            ssl = tls_con;
        else if (ssl_active_flag)
            ssl = ssl_con;
        else
            return(0);
    }

    cipher = SSL_get_current_cipher(ssl);
    if (cipher && SSL_CIPHER_description(cipher,buf,sizeof(buf))) {
        if (ckindex("Au=KRB5",buf,0,0,0) != 0)
            return(1);                  /* krb5 */
    }
    return(0);                          /* not */
}

int
ssl_get_client_finished(char *buf, int count)
{
#ifdef NO_GET_FINISHED
    return(0);
#else
    if (sstelnet || tcp_incoming) {
        return((int)SSL_get_peer_finished(ssl_active_flag?ssl_con:tls_con,
                                      buf,count));
    } else {
        return((int)SSL_get_finished(ssl_active_flag?ssl_con:tls_con,
                                      buf,count));
    }
#endif /* NO_GET_FINISHED */
}

int
ssl_get_server_finished(char *buf, int count)
{
#ifdef NO_GET_FINISHED
    return(0);
#else
    if (sstelnet || tcp_incoming) {
        return((int)SSL_get_finished(ssl_active_flag?ssl_con:tls_con,
                                      buf,count));
    } else {
        return((int)SSL_get_peer_finished(ssl_active_flag?ssl_con:tls_con,
                                      buf,count));
    }
#endif /* NO_GET_FINISHED */
}


#ifdef CK_AUTHENTICATION
/*
  Check the server certificate on ssl_con after the client's handshake
  for the Telnet AUTHENTICATION option.  With SSL_VERIFY_PEER, the
  server must present a certificate for szTlsHostName, or the user must
  accept the warning.  Returns 0 to continue, -1 to fail.
*/
static int
ssl_tn_check_server(VOID)
{
    if (ssl_certsok_flag || !(ssl_verify_flag & SSL_VERIFY_PEER) ||
        tls_is_krb5(0))
      return(0);
    if (!ssl_get_subject_name(ssl_con)) {
        if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT)
          return(-1);
        return(ssl_confirm("Warning: Server didn't provide a certificate",
                           "Continue? (Y/N)") ? 0 : -1);
    }
    return(ssl_check_server_name(ssl_con, szTlsHostName) ? -1 : 0);
}

int
#ifdef CK_ANSIC
ssl_reply(int how, unsigned char *data, int cnt)
#else
ssl_reply(how,data,cnt) int how; unsigned char *data; int cnt;
#endif
{
    char * str=NULL;

    setverbosity();
    data += 4;                          /* Point to status byte */
    cnt  -= 4;

    if(cnt-- < 1) {
        auth_finished(AUTH_REJECT);
        return AUTH_FAILURE;
    }

    switch(*data++) {
    case SSL_ACCEPT:
        if (tn_deb || debses)
            tn_debug("[SSL - handshake starting]");
        else if ( verbosity )
            printf("[SSL - handshake starting]\r\n");
        debug(F110,"ssl_reply","[SSL - handshake starting]",0);

        /* right ... now we drop into the SSL library */
        if (!ssl_only_flag) {
            if (ssl_dummy_flag) {
                if (tn_deb || debses)
                    tn_debug("[SSL - Dummy Connected]");
                else if ( verbosity ) {
                    printf("[SSL - Dummy Connected]\r\n");
                }
                debug(F110,"ssl_reply","[SSL - Dummy Connected]",0);
                auth_finished(AUTH_UNKNOWN);
                accept_complete = 1;
                return AUTH_SUCCESS;
            }

            ssl_load_default_paths(ssl_con);
            if (SSL_connect(ssl_con) <= 0) {
                int len;
                if (tn_deb || debses) {
                    tn_debug("[SSL - FAILED]");
                    ERR_print_errors(bio_err);
                    len = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
                    printf("%s",ssl_err);
                } else if ( verbosity ) {
                    printf("[SSL - FAILED]\r\n");
                    ERR_print_errors(bio_err);
                    len = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
                    printf("%s",ssl_err);
                }
                debug(F110,"ssl_reply","[SSL - FAILED]",0);
                auth_finished(AUTH_REJECT);
                ssl_auth_failed_flag = 1;
                ttclos(0);
                return AUTH_FAILURE;
            } else {
                if (tn_deb || debses)
                    tn_debug("[SSL - OK]");
                else if ( verbosity ) {
                    printf("[SSL - OK]\r\n");
                }
                debug(F110,"ssl_reply","[SSL - OK]",0);

                ssl_active_flag = 1;
                ssl_display_connect_details(ssl_con,0,verbosity);
                if (ssl_tn_check_server() < 0) {
                    if (tn_deb || debses)
                      tn_debug("[SSL - FAILED]");
                    else if ( verbosity )
                      printf("[SSL - FAILED]\r\n");
                    debug(F110,"ssl_reply","[SSL - server check FAILED]",0);
                    auth_finished(AUTH_REJECT);
                    ssl_auth_failed_flag = 1;
                    ttclos(0);
                    return AUTH_FAILURE;
                }
            }
        }
        auth_finished(AUTH_UNKNOWN);
        accept_complete = 1;
        break;

    case SSL_REJECT:
        if (tn_deb || debses) {
            tn_debug(
                 "[SSL - failed to switch on SSL - trying plaintext login]");
        } else if ( verbosity ) {
            printf("[SSL - failed to switch on SSL]\r\n");
            printf("Trying plaintext login:\r\n");
        }
        debug(F110,"ssl_reply","[SSL - failed to switch on SSL]",0);
        auth_finished(AUTH_REJECT);
        return AUTH_FAILURE;

    default:
        return AUTH_FAILURE;
    }
    return AUTH_SUCCESS;
}

int
#ifdef CK_ANSIC
ssl_is(unsigned char *data, int cnt)
#else
ssl_is(data,cnt) unsigned char *data; int cnt;
#endif
{
    if ((cnt -= 4) < 1)
        return AUTH_FAILURE;

    setverbosity();
    data += 4;
    switch(*data++) {
    case SSL_START:
        /* server starts the SSL stuff now ... */
        if (!ssl_only_flag) {
            if ( !tls_load_certs(ssl_ctx,ssl_con,1) ) {
                auth_finished(AUTH_REJECT);
                return AUTH_FAILURE;
            }

            if (tn_deb || debses)
                tn_debug("[SSL - handshake starting]");
            else if ( verbosity )
                printf("[SSL - handshake starting]\r\n");
            debug(F110,"ssl_is","[SSL - handshake starting]",0);

            SendSSLAuthSB(SSL_ACCEPT, (void *)0, 0);

            auth_ssl_valid = 1;

            if (ssl_dummy_flag) {
                if (tn_deb || debses)
                    tn_debug("[SSL - Dummy Connected]");
                else if ( verbosity ) {
                    printf("[SSL - Dummy Connected]\r\n");
                }
                debug(F110,"ssl_is","[SSL - Dummy Connected]",0);
                accept_complete = 1;
                auth_finished(AUTH_UNKNOWN);
                return AUTH_SUCCESS;
            }

            ssl_load_default_paths(ssl_con);
            if (SSL_accept(ssl_con) <= 0) {
                char errbuf[1024];
                int n;

                n = snprintf(errbuf, sizeof(errbuf),
                    "[SSL - SSL_accept error: %s",
                    ERR_error_string(ERR_get_error(), NULL));
                if (n < 0 || (size_t)n >= sizeof(errbuf)) {
                    debug(F110, "ssl_is", "errbuf truncation", 0);
                }

                if (tn_deb || debses)
                    tn_debug(errbuf);
                else if ( ssl_debug_flag )
                    printf("%s\r\n",errbuf);
                else if ( verbosity )
                    printf("[SSL - SSL_accept error]\r\n");

                debug(F110,"ssl_is",errbuf,0);

                auth_finished(AUTH_REJECT);
                ttclos(0);
                return AUTH_FAILURE;
            }

            if (tn_deb || debses)
                tn_debug("[SSL - OK]");
            else if ( verbosity ) {
                printf("[SSL - OK]\r\n");
            }
            debug(F110,"ssl_is","[SSL - OK]",0);
            ssl_active_flag = 1;
            ssl_display_connect_details(ssl_con,1,verbosity);

            /* now check to see that we got exactly what we
            * wanted from the caller ... if a certificate is
            * required then we make 100% sure that we were
            * given one during the handshake (as it is an optional
            * part of SSL)
            */

#ifdef SSL_KRB5
            if ( tls_is_krb5(0) ) {
                if (ssl_con->kssl_ctx->client_princ)
                    debug(F110,"ssl_is KRB5",ssl_con->kssl_ctx->client_princ,0);
            } else
#endif /* SSL_KRB5 */
            if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                X509 * peer = SSL_get_peer_certificate(ssl_con);
                if (peer == NULL) {
                    if (tn_deb || debses)
                        tn_debug("[SSL - peer check failed]");
                    else if (ssl_debug_flag)
                        printf("[SSL - peer check failed]\r\n");
                    debug(F110,"ssl_is","[SSL - peer check failed]",0);

                    /* LOGGING REQUIRED HERE! */
                    auth_finished(AUTH_REJECT);
                    return AUTH_FAILURE;
                }
                X509_free(peer);
            }
            auth_finished(AUTH_UNKNOWN);
            accept_complete = 1;
        }
        break;

    default:
        SendSSLAuthSB(SSL_REJECT, (void *) "Unknown option received", -1);
        if (tn_deb || debses)
            tn_debug("[SSL - Unknown option received]");
        else
            printf("Unknown SSL option %d\r\n", data[-1]);
        debug(F111,"ssl_is","[SSL - Unknown option received]",data[-1]);
        auth_ssl_valid = 0;
        auth_finished(AUTH_REJECT);
        return(AUTH_FAILURE);
    }
    return AUTH_SUCCESS;
}

#endif /* CK_AUTHENTICATION */

int
ck_tn_tls_negotiate(VOID)
{
    X509 * peer = NULL;
    char str[256], *uid=NULL;
    extern int sstelnet;

    if ( !ck_ssleay_is_installed() )
        return(-1);

    setverbosity();
    if (sstelnet) {
        /* server starts the TLS stuff now ... */
        if (!tls_only_flag) {
            if ( !tls_load_certs(tls_ctx,tls_con,1) ) {
                auth_finished(AUTH_REJECT);
                return -1;
            }

            if (tn_deb || debses)
                tn_debug("[TLS - handshake starting]");
            else if ( verbosity )
                printf("[TLS - handshake starting]\r\n");
            debug(F110,"ck_tn_tls_negotiate","[TLS - handshake starting]",0);

            if (ssl_dummy_flag) {
                if (tn_deb || debses)
                    tn_debug("[TLS - Dummy Connected]");
                else if ( verbosity ) {
                    printf("[TLS - Dummy Connected]\r\n");
                }
                debug(F110,"ck_tn_tls_negotiate","[TLS - Dummy Connected]",0);
                accept_complete = 1;
                auth_finished(AUTH_REJECT);
                return 0;
            }

            ssl_load_default_paths(tls_con);
            if (SSL_accept(tls_con) <= 0) {
                char errbuf[1024];
                int n;

                n = snprintf(errbuf, sizeof(errbuf),
                    "[TLS - SSL_accept error: %s",
                    ERR_error_string(ERR_get_error(), NULL));
                if (n < 0 || (size_t)n >= sizeof(errbuf)) {
                    debug(F110, "ck_tn_tls_negotiate", "errbuf truncation", 0);
                }

                if (tn_deb || debses)
                    tn_debug(errbuf);
                else if ( ssl_debug_flag )
                    printf("%s\r\n",errbuf);
                else if ( verbosity )
                    printf("[TLS - SSL_accept error]\r\n");

                debug(F110,"ck_tn_tls_negotiate",errbuf,0);
                auth_finished(AUTH_REJECT);
                return -1;
            }

            if (tn_deb || debses)
                tn_debug("[TLS - OK]");
            else if ( verbosity ) {
                printf("[TLS - OK]\r\n");
            }

            debug(F110,"ck_tn_tls_negotiate","[TLS - OK]",0);
            tls_active_flag = 1;
            ssl_display_connect_details(tls_con,1,verbosity);


#ifdef SSL_KRB5
            if ( tls_is_krb5(0) ) {
                if (tls_con->kssl_ctx->client_princ) {
                    char *p;
                    ckstrncpy(szUserNameAuthenticated,
                               tls_con->kssl_ctx->client_princ,
                               UIDBUFLEN);
                    ckstrncpy(szUserNameRequested,
                               tls_con->kssl_ctx->client_princ,
                               UIDBUFLEN);
                    for ( p = szUserNameRequested; *p ; p++ ) {
                        if ( *p == '@' || *p == '/' ) {
                            *p = '\0';
                            break;
                        }
                    }
                } else {
                    szUserNameRequested[0] = '\0';
                    szUserNameAuthenticated[0] = '\0';
                }
#ifdef CK_LOGIN
                if (zvuser(szUserNameRequested))
                    auth_finished(AUTH_VALID);
                else
#endif /* CK_LOGIN */
                    auth_finished(AUTH_USER);
            } else
#endif /* SSL_KRB5 */
            {
            /* now check to see that we got exactly what we
            * wanted from the caller ... if a certificate is
            * required then we make 100% sure that we were
            * given one during the handshake (as it is an optional
            * part of TLS)
            */
            peer=SSL_get_peer_certificate(tls_con);
            if (peer == NULL) {
                debug(F100,"SSL_get_peer_certificate() == NULL","",0);
                auth_finished(AUTH_REJECT);
                if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                    if (tn_deb || debses)
                        tn_debug("[TLS - peer check failed]");
                    else if (ssl_debug_flag) {
                        printf("[TLS - peer check failed]\r\n");
                    }
                    debug(F110,
                           "ck_tn_tls_negotiate",
                           "[TLS - peer check failed]",
                           0
                           );
                    /* LOGGING REQUIRED HERE! */
                    return -1;
                }
            } else {
                debug(F100,"SSL_get_peer_certificate() != NULL","",0);
                X509_NAME_get_text_by_NID(X509_get_subject_name(peer),
                                           NID_commonName,str,
                                           256
                                           );
                if ( verbosity )
                    printf("[TLS - commonName=%s]\r\n",str);

                X509_NAME_get_text_by_NID(X509_get_subject_name(peer),
#ifndef NID_x500UniqueIdentifier
                                           NID_uniqueIdentifier,
#else
                                           NID_x500UniqueIdentifier,
#endif
                                           str,
                                           256
                                           );
                if ( verbosity )
                    printf("[TLS - uniqueIdentifier=%s]\r\n",str);
                X509_free(peer);        /* SSL_get_peer_certificate() ref */
                peer = NULL;

                /* Try to determine user name */
                uid = tls_userid_from_client_cert(tls_con);
                if ( uid ) {
                    /* This code is very questionable.
                     * How should it behave?
                     * The client has presented a certificate that
                     * contains a username.  We have validated the
                     * certificate but we do not automatically
                     * log the user in unless there is a .tlslogin
                     * file.
                     */

                    ckstrncpy(szUserNameRequested,uid,UIDBUFLEN);
#ifdef CK_LOGIN
                    if (zvuser(uid))
                        auth_finished(AUTH_VALID);
                    else
#endif /* CK_LOGIN */
                        auth_finished(AUTH_USER);
                }
                else {
                    szUserNameRequested[0] = '\0';
                    auth_finished(AUTH_REJECT);
                }
            }
            }
        }
    } else {
        char * hsstr=NULL;

        if (tn_deb || debses)
            tn_debug("[TLS - handshake starting]");
        else if ( verbosity )
            printf("[TLS - handshake starting]\r\n");
        debug(F110,"ck_tn_tls_negotiate","[TLS - handshake starting]",0);

        /* right ... now we drop into the SSL library */
        if (!tls_only_flag) {
            char *subject=NULL, *issuer=NULL, *commonName=NULL, *dNSName=NULL;

            if (ssl_dummy_flag) {
                if (tn_deb || debses)
                    tn_debug("[TLS - Dummy Connected]");
                else if ( verbosity ) {
                    printf("[TLS - Dummy Connected]\r\n");
                }
                debug(F110,"ck_tn_tls_negotiate","[TLS - Dummy Connected]",0);
                auth_finished(AUTH_REJECT);
                accept_complete = 1;
                return 0;
            }

#ifndef USE_CERT_CB
            if (!tls_load_certs(tls_ctx,tls_con,0))
                return(-1);
#endif /* USE_CERT_CB */
            ssl_load_default_paths(tls_con);
            if (SSL_connect(tls_con) <= 0) {
                int len;
                if (tn_deb || debses) {
                    tn_debug("[TLS - FAILED]");
                    ERR_print_errors(bio_err);
                    len = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
                    printf("%s",ssl_err);
                } else if ( verbosity ) {
                    printf("[TLS - FAILED]\r\n");
                    ERR_print_errors(bio_err);
                    len = ck_bio_gets(bio_err,ssl_err,SSL_ERR_BFSZ);
                    printf("%s",ssl_err);
                }
                debug(F110,"ck_tn_tls_negotiate","[TLS - FAILED]",0);
                auth_finished(AUTH_REJECT);
                return -1;
            }

            tls_active_flag = 1;
            if ( !ssl_certsok_flag && (ssl_verify_flag & SSL_VERIFY_PEER)
                 && !tls_is_krb5(0)) {
                char prmpt[1024];
                subject = ssl_get_subject_name(tls_con);

                if (!subject) {
                    if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT)
                    {
                        if (tn_deb || debses)
                            tn_debug("[TLS - FAILED]");
                        else if ( verbosity )
                            printf("[TLS - FAILED]\r\n");
                        debug(F110,"ck_tn_tls_negotiate","[TLS - FAILED]",0);
                        auth_finished(AUTH_REJECT);
                        return -1;
                    } else {
                        int ok;
                        ok = ssl_confirm(
                            "Warning: Server didn't provide a certificate",
                            "Continue? (Y/N)");
                        if (!ok) {
                            if (tn_deb || debses)
                                tn_debug("[TLS - FAILED]");
                            else if ( verbosity )
                                printf("[TLS - FAILED]\r\n");
                            debug(F110,
                                   "ck_tn_tls_negotiate","[TLS - FAILED]",0);
                            auth_finished(AUTH_REJECT);
                            return -1;
                        }
                    }
                } else if (ssl_check_server_name(tls_con, szTlsHostName)) {
                    if (tn_deb || debses)
                        tn_debug("[TLS - FAILED]");
                    else if ( verbosity )
                        printf("[TLS - FAILED]\r\n");
                    debug(F110,
                           "ck_tn_tls_negotiate","[TLS - FAILED]",0);
                    auth_finished(AUTH_REJECT);
                    return -1;
                }
            }

            if ( ssl_debug_flag && ssl_finished_messages) {
                /*
                  The getters copy at most sizeof(msg) bytes but return
                  the full length of the finished message.  That length
                  is 48 bytes for SHA-384 suites.
                */
                unsigned char msg[64];
                char hx[4];
                int i, len;
                extern char tn_msg[];

                tn_msg[0] = '\0';
                len = ssl_get_client_finished((char *)msg,(int)sizeof(msg));
                if (len > (int)sizeof(msg))
                  len = (int)sizeof(msg);
                if ( len > 0 ) {
                    for ( i=0;i<len;i++ ) {
                        snprintf(hx,sizeof(hx),"%02X ",msg[i]);
                        ckstrncat(tn_msg,hx,TN_MSG_LEN);
                    }
                    printf("TLS client finished: %s\r\n",tn_msg);
                }
                tn_msg[0] = '\0';
                len = ssl_get_server_finished((char *)msg,(int)sizeof(msg));
                if (len > (int)sizeof(msg))
                  len = (int)sizeof(msg);
                if ( len > 0 ) {
                    for ( i=0;i<len;i++ ) {
                        snprintf(hx,sizeof(hx),"%02X ",msg[i]);
                        ckstrncat(tn_msg,hx,TN_MSG_LEN);
                    }
                    printf("TLS server finished: %s\r\n",tn_msg);
                }
            }

            if (tn_deb || debses)
                tn_debug("[TLS - OK]");
            else if ( verbosity )
                printf("[TLS - OK]\r\n");
            debug(F110,"ck_tn_tls_negotiate","[TLS - OK]",0);

            ssl_display_connect_details(tls_con,0,verbosity);
        }
        auth_finished(AUTH_REJECT);
    }
    accept_complete = 1;
    auth_ssl_valid = 1;
    return(0);
}

int
#ifdef CK_ANSIC
ck_ssl_incoming(int fd)
#else
ck_ssl_incoming(fd) int fd;
#endif  /* CK_ANSIC */
{
    /* if we are not running in debug then any error
    * stuff from SSL debug *must* not go down
    * the socket (which 0,1,2 are all pointing to by
    * default)
    */

    int timo = 2000;

    setverbosity();
    if ( !ck_ssleay_is_installed() )
        return(-1);

    /* do the SSL stuff now ... before we play with pty's */
    SSL_set_fd(ssl_con,fd);
    SSL_set_fd(tls_con,fd);

    if (tls_only_flag) {
        if (tn_deb || debses)
            tn_debug("[TLS - handshake starting]");
        else if ( verbosity )
            printf("[TLS - handshake starting]\r\n");
        debug(F110,"ck_ssl_incoming","[TLS - handshake starting]",0);

        /* hmm ... only when running talking to things like
        * https servers should we hit this code and then
        * we really don't care *who* we talk to :-)
        */
        ssl_load_default_paths(tls_con);
        if (SSL_accept(tls_con) <= 0) {
            char errbuf[1024];
            int n;

            n = snprintf(errbuf, sizeof(errbuf),
                "[TLS - SSL_accept error: %s",
                ERR_error_string(ERR_get_error(), NULL));
            if (n < 0 || (size_t)n >= sizeof(errbuf)) {
                debug(F110, "ck_ssl_incoming", "errbuf truncation", 0);
            }

            if (tn_deb || debses)
                tn_debug(errbuf);
            else if ( ssl_debug_flag )
                printf("%s\r\n",errbuf);
            else if ( verbosity )
                printf("[TLS - SSL_accept error]\r\n");

            debug(F110,"ck_ssl_incoming",errbuf,0);
            return(-1);
        } else {
            if (tn_deb || debses)
                tn_debug("[TLS - OK]");
            else if ( verbosity )
                printf("[TLS - OK]\r\n");
            debug(F110,"ck_ssl_incoming","[TLS - OK]",0);
            tls_active_flag = 1;
        }
    } else if (ssl_only_flag) {
        if (tn_deb || debses)
            tn_debug("[SSL - handshake starting]");
        else if ( verbosity )
            printf("[SSL - handshake starting]\r\n");
        debug(F110,"ck_ssl_incoming","[SSL - handshake starting]",0);

        /* hmm ... only when running talking to things like
         * https servers should we hit this code and then
         * we really don't care *who* we talk to :-)
         */
        ssl_load_default_paths(ssl_con);
        if (SSL_accept(ssl_con) <= 0) {
            char errbuf[1024];
            int n;

            n = snprintf(errbuf, sizeof(errbuf),
                "[SSL - SSL_accept error: %s",
                ERR_error_string(ERR_get_error(), NULL));
            if (n < 0 || (size_t)n >= sizeof(errbuf)) {
                debug(F110, "ck_ssl_incoming", "errbuf truncation", 0);
            }

            if (tn_deb || debses)
                tn_debug(errbuf);
            else if ( ssl_debug_flag )
                printf("%s\r\n",errbuf);
            else if ( verbosity )
                printf("[SSL - SSL_accept error]\r\n");

            debug(F110,"ck_ssl_incoming",errbuf,0);
            return(-1);
        } else {
            if (tn_deb || debses)
                tn_debug("[SSL - OK]");
            else if ( verbosity )
            printf("[SSL - OK]\r\n");
            debug(F110,"ssl_is","[SSL - OK]",0);
            ssl_active_flag = 1;
        }
    }
    if (ssl_active_flag || tls_active_flag) {
        X509 *peer = NULL;
        char str[256], *uid=NULL;
        SSL * con = tls_active_flag ? tls_con : ssl_con; /* Active one */

        /* now check to see that we got exactly what we
         * wanted from the caller ... if a certificate is
         * required then we make 100% sure that we were
         * given on during the handshake (as it is an optional
         * part of SSL and TLS)
         */

        if ( tls_active_flag ) {
            peer=SSL_get_peer_certificate(tls_con);
        } else if ( ssl_active_flag ) {
            peer=SSL_get_peer_certificate(ssl_con);
        }

        if (peer == NULL) {
            debug(F100,"SSL_get_peer_certificate() == NULL","",0);
            auth_finished(AUTH_REJECT);

            if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT) {
                if (tn_deb || debses)
                    tn_debug("[SSL/TLS - peer check failed]");
                else if (ssl_debug_flag) {
                    printf("[SSL/TLS - peer check failed]\r\n");
                }
                debug(F110,
                       "ck_tn_tls_negotiate",
                       "[SSL/TLS - peer check failed]",
                       0
                       );
                /* LOGGING REQUIRED HERE! */
                return -1;
            }

        } else {
            debug(F100,"SSL_get_peer_certificate() != NULL","",0);
/*
  In an IKSD, stdout is the connection, so the certificate fields go
  only to the debug log.
*/
            str[0] = '\0';
            if (X509_NAME_get_text_by_NID(X509_get_subject_name(peer),
                                          NID_commonName,str,
                                          sizeof(str)) < 0)
              str[0] = '\0';
            debug(F110,"ck_ssl_incoming peer commonName",str,0);
            if (!inserver)
              printf("[TLS - commonName=%s]\r\n",str);

            str[0] = '\0';
            if (X509_NAME_get_text_by_NID(X509_get_subject_name(peer),
#ifndef NID_x500UniqueIdentifier
                                          NID_uniqueIdentifier,
#else
                                          NID_x500UniqueIdentifier,
#endif
                                          str,sizeof(str)) < 0)
              str[0] = '\0';
            debug(F110,"ck_ssl_incoming peer uniqueIdentifier",str,0);
            if (!inserver)
              printf("[TLS - uniqueIdentifier=%s]\r\n",str);
            X509_free(peer);            /* SSL_get_peer_certificate() ref */
            peer = NULL;

            /* Try to determine user name */
            uid = tls_userid_from_client_cert(con);
            if ( uid ) {
                /* This code is very questionable.
                * How should it behave?
                * The client has presented a certificate that
                * contains a username.  We have validated the
                * certificate but we do not automatically
                * log the user in unless there is a .tlslogin
                * file.
                */

                ckstrncpy(szUserNameRequested,uid,UIDBUFLEN);
#ifdef CK_LOGIN
                if (zvuser(uid))
                    auth_finished(AUTH_VALID);
                else
#endif /* CK_LOGIN */
                    auth_finished(AUTH_USER);
            }
            else {
                szUserNameRequested[0] = '\0';
                auth_finished(AUTH_REJECT);
            }
        }
    }
    return(0);  /* success */
}

int
#ifdef CK_ANSIC
ck_ssl_outgoing(int fd)
#else
ck_ssl_outgoing(fd) int fd;
#endif  /* CK_ANSIC */
{
    int timo = 2000;

    setverbosity();
    if ( !ck_ssleay_is_installed() )
        return(-1);

    /* bind in the network descriptor */
    SSL_set_fd(ssl_con,fd);
    SSL_set_fd(tls_con,fd);

    /* If we are doing raw TLS then start it now ... */
    if (tls_only_flag) {
#ifndef USE_CERT_CB
        if (!tls_load_certs(tls_ctx,tls_con,0)) {
            debug(F110,"ck_ssl_outgoing","tls_load_certs() failed",0);
            return(-1);
        }
#endif /* USE_CERT_CB */
        if (tn_deb || debses)
            tn_debug("[TLS - handshake starting]");
        else if (verbosity)
            printf("[TLS - handshake starting]\r\n");
        debug(F110,"ck_ssl_outgoing","[TLS - handshake starting]",0);
        ssl_load_default_paths(tls_con);
        if (SSL_connect(tls_con) <= 0) {
            char errbuf[1024];
            int n;

            n = snprintf(errbuf, sizeof(errbuf),
                "[TLS - SSL_connect error: %s",
                ERR_error_string(ERR_get_error(), NULL));
            if (n < 0 || (size_t)n >= sizeof(errbuf)) {
                debug(F110, "ck_ssl_outgoing", "errbuf truncation", 0);
            }

            if (tn_deb || debses)
                tn_debug(errbuf);
            else if ( ssl_debug_flag )
                printf("%s\r\n",errbuf);

            if (tn_deb || debses)
                tn_debug("[TLS - FAILED]");
            else if ( verbosity )
                printf("[TLS - FAILED]\r\n");
            debug(F110,"ck_ssl_outgoing","[TLS - FAILED]",0);
            netclos();
            return(-1);
        } else {
            tls_active_flag = 1;
            if ( !ssl_certsok_flag && (ssl_verify_flag & SSL_VERIFY_PEER) &&
                 !tls_is_krb5(0) ) {
                char *subject = ssl_get_subject_name(tls_con);

                if (!subject) {
                    if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT)
                    {
                        if (tn_deb || debses)
                            tn_debug("[TLS - FAILED]");
                        else if ( verbosity )
                            printf("[TLS - FAILED]\r\n");
                        debug(F110,"ck_tn_tls_negotiate","[TLS - FAILED]",0);

                        auth_finished(AUTH_REJECT);
                        return -1;
                    } else {
                        char prmpt[1024];
                        int ok;
                        ok = ssl_confirm(
                            "Warning: Server didn't provide a certificate",
                            "Continue? (Y/N)");
                        if (!ok) {
                            if (tn_deb || debses)
                                tn_debug("[TLS - FAILED]");
                            else if ( verbosity )
                                printf("[TLS - FAILED]\r\n");
                            debug(F110,
                                   "ck_tn_tls_negotiate","[TLS - FAILED]",0);
                            auth_finished(AUTH_REJECT);
                            return -1;
                        }
                    }
                } else if (ssl_check_server_name(tls_con, szTlsHostName)) {
                    if (tn_deb || debses)
                        tn_debug("[TLS - FAILED]");
                    else if ( verbosity )
                        printf("[TLS - FAILED]\r\n");
                    debug(F110,
                           "ck_tn_tls_negotiate","[TLS - FAILED]",0);
                    auth_finished(AUTH_REJECT);
                    return -1;
                }
            }
            if (tn_deb || debses)
                tn_debug("[TLS - OK]");
            else if (!quiet)
                printf("[TLS - OK]\r\n");
            debug(F110,"ck_ssl_outgoing","[TLS - OK]",0);
            ssl_display_connect_details(tls_con,0,verbosity);
        }
    }
    /* if we are doing raw SSL then start it now ... */
    else if (ssl_only_flag) {
#ifndef USE_CERT_CB
        if (!tls_load_certs(ssl_ctx,ssl_con,0))
            return(-1);
#endif /* USE_CERT_CB */
        if (tn_deb || debses)
            tn_debug("[SSL - handshake starting]");
        else if ( verbosity )
            printf("[SSL - handshake starting]\r\n");
        debug(F110,"ck_ssl_outgoing","[SSL - handshake starting]",0);
        ssl_load_default_paths(ssl_con);
        if (SSL_connect(ssl_con) <= 0) {
            if ( ssl_debug_flag ) {
                char errbuf[1024];
                int n;

                n = snprintf(errbuf, sizeof(errbuf),
                    "[SSL - SSL_connect error: %s",
                    ERR_error_string(ERR_get_error(), NULL));
                if (n < 0 || (size_t)n >= sizeof(errbuf)) {
                    debug(F110, "ck_ssl_outgoing", "errbuf truncation", 0);
                }
                printf("%s\r\n",errbuf);
            }
            if (tn_deb || debses)
                tn_debug("[SSL - FAILED]");
            else if ( verbosity )
                printf("[SSL - FAILED]\r\n");
            debug(F110,"ck_ssl_outgoing","[SSL - FAILED]",0);
            return(-1);
        } else {
            ssl_active_flag = 1;

            if ( !ssl_certsok_flag && (ssl_verify_flag & SSL_VERIFY_PEER) &&
                 !tls_is_krb5(0)) {
                char *subject = ssl_get_subject_name(ssl_con);

                if (!subject) {
                    if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT)
                    {
                        if (tn_deb || debses)
                            tn_debug("[SSL - FAILED]");
                        else if ( verbosity )
                            printf("[SSL - FAILED]\r\n");
                        debug(F110,"ck_tn_tls_negotiate","[SSL - FAILED]",0);

                        auth_finished(AUTH_REJECT);
                        return -1;
                    } else {
                        char prmpt[1024];
                        int ok;
                        ok = ssl_confirm(
                            "Warning: Server didn't provide a certificate",
                            "Continue? (Y/N)");
                        if (!ok) {
                            if (tn_deb || debses)
                                tn_debug("[SSL - FAILED]");
                            else if ( verbosity )
                                printf("[SSL - FAILED]\r\n");
                            debug(F110,
                                   "ck_tn_tls_negotiate","[SSL - FAILED]",0);
                            auth_finished(AUTH_REJECT);
                            return -1;
                        }
                    }
                } else if (ssl_check_server_name(ssl_con, szTlsHostName)) {
                    if (tn_deb || debses)
                        tn_debug("[SSL - FAILED]");
                    else if ( verbosity )
                        printf("[SSL - FAILED]\r\n");
                    debug(F110, "ck_tn_tls_negotiate","[SSL - FAILED]",0);
                    auth_finished(AUTH_REJECT);
                    return -1;
                }
            }
            if (tn_deb || debses)
                tn_debug("[SSL - OK]");
            else if (!quiet)
                printf("[SSL - OK]\r\n");
            debug(F110,"ck_ssl_outgoing","[SSL - OK]",0);
            ssl_display_connect_details(ssl_con,0,verbosity);
        }
    }
    return(0);  /* success */
}

#ifndef NOHTTP
int
#ifdef CK_ANSIC
ck_ssl_http_client(int fd, char *hostname)
#else
ck_ssl_http_client(fd, hostname) int fd; char * hostname;
#endif  /* CK_ANSIC */
{
    int timo = 2000;

    if ( !ck_ssleay_is_installed() )
        return(-1);

    setverbosity();

    /* bind in the network descriptor */
    SSL_set_fd(tls_http_con,fd);

    /* If we are doing raw TLS then start it now ... */
    if (1) {
#ifndef USE_CERT_CB
        if (!tls_load_certs(tls_http_ctx,tls_http_con,0)) {
            debug(F110,"ck_ssl_http_client","tls_load_certs() failed",0);
            return(-1);
        }
#endif /* USE_CERT_CB */
        if (tn_deb || debses)
            tn_debug("[TLS - handshake starting]");
        else if (verbosity)
            printf("[TLS - handshake starting]\r\n");
        debug(F110,"ck_ssl_outgoing","[TLS - handshake starting]",0);
        if (SSL_connect(tls_http_con) <= 0) {
            char errbuf[1024];
            int n;

            n = snprintf(errbuf, sizeof(errbuf),
                "[TLS - SSL_connect error: %s",
                ERR_error_string(ERR_get_error(), NULL));
            if (n < 0 || (size_t)n >= sizeof(errbuf)) {
                debug(F110, "ck_ssl_http_client", "errbuf truncation", 0);
            }

            if (tn_deb || debses)
                tn_debug(errbuf);
            else if ( ssl_debug_flag )
                printf("%s\r\n",errbuf);

            if (tn_deb || debses)
                tn_debug("[TLS - FAILED]");
            else if ( verbosity )
                printf("[TLS - FAILED]\r\n");
            debug(F110,"ck_ssl_http_client","[TLS - FAILED]",0);
            http_close();
            return(-1);
        } else {
            tls_http_active_flag = 1;
            if ( !ssl_certsok_flag && (ssl_verify_flag & SSL_VERIFY_PEER) &&
                 !tls_is_krb5(3) ) {
                char *subject = ssl_get_subject_name(tls_http_con);

                if (!subject) {
                    if (ssl_verify_flag & SSL_VERIFY_FAIL_IF_NO_PEER_CERT)
                    {
                        if (tn_deb || debses)
                            tn_debug("[TLS - FAILED]");
                        else if ( verbosity )
                            printf("[TLS - FAILED]\r\n");
                        debug(F110,"ck_tn_tls_negotiate","[TLS - FAILED]",0);
                        return -1;
                    } else {
                        char prmpt[1024];
                        int ok;
                        ok = ssl_confirm(
                            "Warning: Server didn't provide a certificate",
                            "Continue? (Y/N)");
                        if (!ok) {
                            if (tn_deb || debses)
                                tn_debug("[TLS - FAILED]");
                            else if ( verbosity )
                                printf("[TLS - FAILED]\r\n");
                            debug(F110,
                                   "ck_tn_tls_negotiate","[TLS - FAILED]",0);
                            return -1;
                        }
                    }
                } else if (ssl_check_server_name(tls_http_con, hostname)) {
                    if (tn_deb || debses)
                        tn_debug("[TLS - FAILED]");
                    else if ( verbosity )
                        printf("[TLS - FAILED]\r\n");
                    debug(F110,
                           "ck_tn_tls_negotiate","[TLS - FAILED]",0);
                    return -1;
                }
            }

            printf("[TLS - OK]\r\n");
            if (tn_deb || debses)
                tn_debug("[TLS - OK]");
            debug(F110,"ck_ssl_outgoing","[TLS - OK]",0);
            ssl_display_connect_details(tls_http_con,0,verbosity);
        }
    }
    return(0);  /* success */
}
#endif /* NOHTTP */

#ifdef NT
int
ck_X509_save_cert_to_user_store(X509 *cert)
{
#ifdef X509V3_EXT_DUMP_UNKNOWN
    char path[CKMAXPATH];
    char hash[16];
    char * GetAppData(int);
    BIO * out=NULL;

    if ( cert == NULL )
        return(0);

    sprintf(hash,"%08lx",X509_subject_name_hash(cert));
    ckmakmsg(path,CKMAXPATH,GetAppData(0),"kermit 95/certs/",
             hash,".0");


    out=BIO_new(BIO_s_file());
    if (out == NULL)
    {
        ERR_print_errors(bio_err);
        return(0);
    }
    if (BIO_write_filename(out,path) <= 0) {
        perror(path);
        return(0);
    }

    X509_print_ex(out, cert, XN_FLAG_SEP_MULTILINE, X509V3_EXT_DUMP_UNKNOWN);
    if (!PEM_write_bio_X509(out,cert)) {
        BIO_printf(bio_err,"unable to write certificate\n");
        ERR_print_errors(bio_err);
        BIO_free_all(out);
        return(0);
    }
    BIO_free_all(out);
    return(1);
#else /* X509V3_EXT_DUMP_UNKNOWN */
    return(0);
#endif /* X509V3_EXT_DUMP_UNKNOWN */
}
#endif /* NT */

#ifndef OS2
/* The following function should be replaced by institution specific */
/* code that will convert an X509 cert structure to a userid for the */
/* purposes of client to host login.  The example code included      */
/* simply returns the UID field of the Subject if it exists.         */

/* X509_to_user() returns 0 if valid userid in 'userid', else -1 */
int
X509_to_user(X509 *peer_cert, char *userid, int len)
{
#ifdef X509_UID_TO_USER
    /* BEGIN EXAMPLE */
    int err;

    if (!(peer_cert && userid) || len <= 0)
        return -1;

    userid[0] = '\0';
    {
        char *__tmp = x509_name_oneline_alloc(X509_get_subject_name(peer_cert));
        debug(F110,"X509_to_user() subject", __tmp ? __tmp : "(null)",0);
        if (__tmp) free(__tmp);
    }

    /* userid is in cert subject /UID */
    err = X509_NAME_get_text_by_NID(X509_get_subject_name(peer_cert),
#ifndef NID_x500UniqueIdentifier
                                     NID_uniqueIdentifier,
#else
                                     NID_x500UniqueIdentifier,
#endif
                                     userid, len);

    debug(F111,"X509_to_user() userid",userid,err);
    if (err > 0)
        return 0;

    /* END EXAMPLE */
#else /* X509_UID_TO_USER */
#ifdef X509_SUBJECT_ALT_NAME_TO_USER
    /* BEGIN EXAMPLE */
    int i;
    X509_EXTENSION *ext = NULL;
    STACK_OF(GENERAL_NAME) *ialt = NULL;
    GENERAL_NAME *gen = NULL;
    char email[256];

    if (!(peer_cert && userid) || len <= 0)
        return -1;

    userid[0] = '\0';
    email[0] = '\0';
    {
        char *__tmp = x509_name_oneline_alloc(X509_get_subject_name(peer_cert));
        debug(F110,"X509_to_user() subject", __tmp ? __tmp : "(null)",0);
        if (__tmp) free(__tmp);
    }

    if ((i = X509_get_ext_by_NID(peer_cert, NID_subject_alt_name, -1))<0)
        return -1;
    if (!(ext = (X509_EXTENSION *)X509_get_ext(peer_cert, i)))
        return -1;
    X509V3_add_standard_extensions();
    if (!(ialt = X509V3_EXT_d2i(ext)))
        return -1;
    for (i = 0; i < sk_GENERAL_NAME_num(ialt); i++) {
        gen = sk_GENERAL_NAME_value(ialt, i);
        if (gen->type == GEN_DNS) {
            if (!gen->d.ia5 || !CK_ASN1_STRING_LEN(gen->d.ia5))
              break;
            if (strlen((const char *)CK_ASN1_STRING_DATA(gen->d.ia5)) !=
                (size_t)CK_ASN1_STRING_LEN(gen->d.ia5)) {
                /* Ignoring IA5String containing null character */
                continue;
            }
            if ( CK_ASN1_STRING_LEN(gen->d.ia5) + 1 > sizeof(email) ) {
                goto cleanup;
            }
            memcpy(email, CK_ASN1_STRING_DATA(gen->d.ia5),
                   CK_ASN1_STRING_LEN(gen->d.ia5));
            email[CK_ASN1_STRING_LEN(gen->d.ia5)] = 0;
            break;
        }
    }
  cleanup:
#ifndef LIBRESSL_VERSION_NUMBER
    /* This function was removed in LibreSSL 3.9
     *     https://github.com/libressl/portable/issues/1050
     * In both LibreSSL 3.9 and OpenSSL 3.4, X509V3_add_standard_extensions
     * does nothing so possibly there is nothing to clean up these days.
     *        -- DG
     */
    X509V3_EXT_cleanup();
#endif /* LIBRESSL_VERSION_NUMBER */
    if (ialt)
        sk_GENERAL_NAME_free(ialt);

    debug(F110,"X509_to_user() email",email,0);

    if ( email[0] ) {
        char * domain = NULL;

        /* Find domain */
        for ( i=0 ; email[i] ; i++ ) {
            if ( email[i] == '@' ) {
                email[i] = '\0';
                domain = &email[i+1];
                break;
            }
        }

        if ( domain ) {
            /* XXX - Put code to Verify domain here */

            if ( /* domain is okay */ 1 )
                ckstrncpy(userid,email,len);
        }
    }

    return(userid[0] ? 0 : -1);
    /* END EXAMPLE */
#endif /* X509_SUBJECT_ALT_NAME_TO_USER */
#endif /* X509_UID_TO_USER */
    return -1;
}

/* The following function should be replaced by institution specific */
/* code that will determine whether or not the combination of the    */
/* provided X509 certificate and username is valid for automatic     */
/* login.   Whereas X509_to_user() is used to provide authentication */
/* of the user, the X509_userok() function is used to provide        */
/* authorization.  The certificate passed into X509_userok() does    */
/* need to map to a userid; nor would the userid it would map to     */
/* need to match the userid provided to the function.  There are     */
/* numerous circumstances in which it is beneficial to have the ability */
/* for multiple users to gain access to a common account such as     */
/* 'root' on Unix; or a class account on a web server.  In Unix we   */
/* implement this capability with the ~userid/.tlslogin file which   */
/* a list of X509 certificates which may be used to access the       */
/* account 'userid'.                                                 */

/* X509_to_user() returns 0 if access is denied; 1 is access is permitted */
int
X509_userok(X509 * peer_cert, const char * userid)
{
#ifndef VMS
    /* check if clients cert is in "user"'s ~/.tlslogin file */
    char buf[512];
    int r = 0;
    FILE *fp;
    struct passwd *pwd;
    X509 *file_cert;

    if ( peer_cert == NULL )
        return(0);

    if (!(pwd = getpwnam(userid)))
       return 0;
    if (strlen(pwd->pw_dir) > 500)
       return(0);
    ckmakmsg(buf, sizeof(buf), pwd->pw_dir, "/.tlslogin", NULL, NULL);

    if (!(fp = fopen(buf, "r")))
        return 0;
    /*
      Accept the peer only if its certificate is identical to one listed
      in the file.  The TLS handshake proves the peer holds that
      certificate's key.
    */
    while (!r && (file_cert = PEM_read_X509(fp, NULL, NULL, NULL))) {
        if (X509_cmp(peer_cert, file_cert) == 0)
            r = 1;
        X509_free(file_cert);
    }
    fclose(fp);
    return(r);
#else /* VMS */
    /* Need to implement an appropriate function for VMS */
    return(0);
#endif /* VMS */
}
#endif /* OS2 */
#endif /* CK_SSL */
#endif /* NOSSL */
