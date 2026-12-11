/*
  C K _ S S L . H --  OpenSSL Interface Header for C-Kermit

  Copyright (C) 1985, 2020,
    Trustees of Columbia University in the City of New York.
  Copyright (c) 2026 John Goerzen
    All rights reserved.  See the C-Kermit COPYING.TXT file or the
    copyright text in the ckcmai.c module for disclaimer and permissions.

    Authors:  Jeffrey E Altman (jaltman@secure-endpoints.com)
               Secure Endpoints Inc., New York City
              David Goodwin, New Zealand
              SMS
              John Goerzen (jgoerzen@complete.org)
                The Open Kermit Project, Kansas
    Last update: Fri Oct 30 2026
*/

#ifdef CK_SSL
#ifndef CK_ANSIC
#define NOPROTO
#endif /* CK_ANSIC */

#ifdef COMMENT                          /* Not for C-Kermit 7.1 */
#ifdef KRB5
#ifndef NOSSLK5
#ifndef SSL_KRB5
#define SSL_KRB5
#endif /* SSL_KRB5 */
#endif /* NOSSLK5 */
#endif /* KRB5 */
#endif /* COMMENT */

#ifdef OS2
#ifndef ZLIB
#define ZLIB
#endif /* ZLIB */
#endif /* OS2 */

#ifdef ZLIB
#ifndef OPENSSL_NO_COMP
#include <openssl/comp.h>
#endif /* OPENSSL_NO_COMP */
#endif /* ZLIB */
/* We place the following to avoid loading openssl/mdc2.h since it
 * relies on the OpenSSL des.h.  Since we do not need the MDC2
 * definitions there is no reason to have it included by openssl/evp.h
 */
#define OPENSSL_NO_MDC2

#ifdef OPENSSL_300                     /* sms 15 November 2022 */
#ifndef OPENSSL_100
#define OPENSSL_100
#endif  /* OPENSSL_100 */
#endif /* def OPENSSL_300 */

#ifdef OPENSSL_100
#ifndef OPENSSL_098                     /* sms 15 November 2022 */
#define OPENSSL_098
#endif /* OPENSSL_098 */
#endif  /* OPENSSL_100 */

#ifdef OPENSSL_098
#ifndef OPENSSL_097                     /* sms 15 November 2022 */
#define OPENSSL_097
#endif  /* OPENSSL_097 */
#endif /* OPENSSL_098 */
#ifdef CK_DES
#include <openssl/des.h>
#endif  /* CK_DES */
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <openssl/rand.h>
#include <openssl/x509_vfy.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/bn.h>
#include <openssl/blowfish.h>
#include <openssl/dh.h>
#include <openssl/rc4.h>
#include <openssl/cast.h>
#include <openssl/dsa.h>
#include <openssl/rsa.h>
#include <openssl/md5.h>
#include <openssl/sha.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#if OPENSSL_VERSION_NUMBER < 0x10002000L
#error "C-Kermit needs OpenSSL 1.0.2 or later, or LibreSSL"
#endif /* OPENSSL_VERSION_NUMBER < 1.0.2 */
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
#include <openssl/core.h>
#include <openssl/params.h>
#include <openssl/core_names.h>
#endif
#ifdef SSL_KRB5
#include <openssl/kssl.h>
#endif /* SSL_KRB5 */

/* ASN1_STRING is opaque as of OpenSSL 4.0, so direct ->data/->length
 * member access no longer compiles. Use accessor functions instead. */
#if OPENSSL_VERSION_NUMBER >= 0x10100000L
#define CK_ASN1_STRING_DATA(s) ASN1_STRING_get0_data(s)
#else
#define CK_ASN1_STRING_DATA(s) ASN1_STRING_data(s)
#endif /* OPENSSL_VERSION_NUMBER >= 0x10100000L */
#define CK_ASN1_STRING_LEN(s) ASN1_STRING_length(s)

extern BIO *bio_err;
extern SSL *ssl_con;
extern SSL_CTX *ssl_ctx;
extern int ssl_debug_flag;
extern int ssl_only_flag;
extern int ssl_active_flag;
extern int ssl_auth_failed_flag;
extern int ssl_verify_flag;
extern int ssl_verbose_flag;
extern int ssl_certsok_flag;
extern int ssl_dummy_flag;
extern int ssl_verify_depth;

extern char *ssl_rsa_cert_file;
extern char *ssl_rsa_cert_chain_file;
extern char *ssl_rsa_key_file;
extern char *ssl_dsa_cert_file;
extern char *ssl_dsa_cert_chain_file;
extern char *ssl_dsa_key_file;
extern char *ssl_cipher_list;
extern char *ssl_groups_list;
extern int ssl_min_version;
extern char *ssl_crl_file;
extern char *ssl_crl_dir;
extern char *ssl_verify_file;
extern char *ssl_verify_dir;
extern char *ssl_dh_param_file;
extern char *ssl_rnd_file;

#define SSL_MAX_CERTS 8                 /* Max CERTIFICATE entries */
extern char *ssl_cert_files[];
extern char *ssl_cert_key_files[];
extern int ssl_cert_count;

extern SSL_CTX *tls_ctx;
extern SSL *tls_con;
extern int tls_only_flag;
extern int tls_active_flag;
extern int x509_cert_valid;
extern X509_STORE *crl_store;

extern int ssl_raw_flag;
extern int tls_raw_flag;

#ifndef NOHTTP
extern SSL_CTX *tls_http_ctx;
extern SSL *tls_http_con;
extern int tls_http_active_flag;
#endif /* NOHTTP */

extern int ssl_initialized;

_PROTOTYP(VOID ssl_once_init,(void));
_PROTOTYP(char * ssl_effective_cipher_list,(void));
_PROTOTYP(int ssl_apply_cipher_list,(SSL *));
_PROTOTYP(int ssl_cipher_list_ok,(char *));
_PROTOTYP(int ssl_apply_groups,(SSL *));
_PROTOTYP(int ssl_groups_list_ok,(char *));
_PROTOTYP(const char * ssl_negotiated_group,(SSL *));
_PROTOTYP(int ssl_set_min_version,(SSL_CTX *));
_PROTOTYP(char * ssl_version_name,(int));
_PROTOTYP(int ck_bio_gets,(BIO *, char *, int));
_PROTOTYP(int ssl_hostisaddr,(char *));
_PROTOTYP(int ssl_tn_init,(int));
_PROTOTYP(int ssl_http_init,(char *));
_PROTOTYP(int ck_ssl_http_client,(int,char *));
_PROTOTYP(int ssl_display_connect_details,(SSL *,int,int));
_PROTOTYP(int ssl_server_verify_callback,(int, X509_STORE_CTX *));
_PROTOTYP(int ssl_client_verify_callback,(int, X509_STORE_CTX *));
_PROTOTYP(int ssl_reply,(int, unsigned char *, int));
_PROTOTYP(int ssl_is,(unsigned char *, int));
_PROTOTYP(int ck_ssl_incoming,(int));
_PROTOTYP(int ck_ssl_outgoing,(int));
_PROTOTYP(int tls_is_user_valid,(SSL *, const char *));
_PROTOTYP(char * ssl_get_dnsName,(SSL *));
_PROTOTYP(char * ssl_get_commonName,(SSL *));
_PROTOTYP(char * ssl_get_issuer_name,(SSL *));
_PROTOTYP(char * ssl_get_subject_name,(SSL *));
_PROTOTYP(int ssl_get_client_finished,(char *, int));
_PROTOTYP(int ssl_get_server_finished,(char *, int));
_PROTOTYP(int ssl_passwd_callback,(char *, int, int, VOID *));
_PROTOTYP(VOID ssl_client_info_callback,(const SSL *,int, int));
_PROTOTYP(int ssl_anonymous_cipher,(SSL * ssl));
_PROTOTYP(int tls_load_certs,(SSL_CTX * ctx, SSL * con, int server));
_PROTOTYP(int ssl_add_cert,(char *, char *));
_PROTOTYP(int ssl_have_cert,(void));
_PROTOTYP(VOID ssl_clear_certs,(void));
_PROTOTYP(int ssl_cert_key_type,(const char *, char *, int));
_PROTOTYP(int ssl_verify_crl,(int, X509_STORE_CTX *));
_PROTOTYP(int tls_is_krb5,(int));
_PROTOTYP(int X509_userok,(X509 *,const char *));
_PROTOTYP(int ck_X509_save_cert_to_user_store,(X509 *));
/* SMS 2007/02/15 */
_PROTOTYP(int ssl_check_server_name,(SSL * ssl, char * hostname));
#ifdef COMMENT
/* [jt] 2013/11/21 - Kermit 95 is no longer a special case */
#ifdef OS2
#include "ckosslc.h"
#include "ckossl.h"
#endif /* OS2 */
#endif /* COMMENT */

#define SSL_CLIENT 0
#define SSL_SERVER 1
#define SSL_HTTP   2

#define SSL_ERR_BFSZ 4096

/*
  Select high- and medium-strength cipher suites for TLS 1.2 and earlier.
  Exclude anonymous (aNULL), unencrypted (eNULL), export, and low-strength
  suites.  OpenSSL ignores unknown cipher names such as EXPORT in OpenSSL
  1.1.0 and later.
*/
#ifdef SSL_KRB5
#define DEFAULT_CIPHER_LIST \
    "HIGH:MEDIUM:+KRB5:!aNULL:!eNULL:!EXPORT:!LOW"
#else
#define DEFAULT_CIPHER_LIST "HIGH:MEDIUM:!aNULL:!eNULL:!EXPORT:!LOW"
#endif /* SSL_KRB5 */

/*
  The lowest protocol version for Telnet, raw SSL/TLS, HTTPS and FTP.
  SET AUTHENTICATION SSL MINIMUM-VERSION changes it.
*/
#define DEFAULT_MIN_VERSION TLS1_2_VERSION
#endif /* CK_SSL */
