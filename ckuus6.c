#include "ckcsym.h"
#include "ckcdeb.h"
#ifndef NOICP

/*
  Authors:
    Frank da Cruz <fdc@columbia.edu>,
      The Kermit Project, New York City
    Jeffrey E Altman <jaltman@secure-endpoints.com>
      Secure Endpoints Inc., New York City
    John Goerzen <jgoerzen@complete.org>
      The Open Kermit Project, Kansas

  Copyright (C) 1985, 2024,
    Trustees of Columbia University in the City of New York.
  Copyright (c) 2026 John Goerzen
    All rights reserved.  See the C-Kermit COPYING.TXT file or the
    copyright text in the ckcmai.c module for disclaimer and permissions.

  Last updates:
    Tue Mar 26 15:00:12 2024 (fix debug(F110,"GREP tmpstr","",tmpstr);)
    Mon Aug 22 20:11:01 2022 (for TYPE /INTERPRET)
    Mon Aug 22 20:11:01 2022 (for TYPE /INTERPRET)
    Wed Aug 31 15:46:35 2022 (to disable TYPE /INTERPRET in Windows)
    Tue Sep 20 15:40:49 2022 (for COPY /TOSCREEN and /INTERPRET)
    Fri Sep 23 16:40:42 2022 (corrections from David Goodwin)
    Wed Oct  5 14:44:10 2022 (fixed "dir filespec1 filespec2 filespec3.." -fdc)
    Mon Dec 12 05:41:18 2022 (new GREP options)
    Sat Mar 18 20:47:32 2023 (fix new GREP options, notably GREP /ARRAY)
    Wed Apr 12 19:48:13 2023 (function prototypes and declarations)
    Mon Jul  3 07:10:28 2023 (isatty definition for very old Windows versions)
    Fri Oct 30 12:00:00 2026 (GET destination, ENABLE/DISABLE, TYPE /WIDTH,
                              COPY, RENAME, and GREP /ARRAY fixes - jgoerzen)
*/

/* Includes */

#include "ckcasc.h"
#include "ckcker.h"
#include "ckuusr.h"
#include "ckcxla.h"
#include "ckcnet.h"                     /* Network symbols */
#include <signal.h>

#ifndef NOSTAT
#ifdef VMS
/* 2010-03-09 SMS.  VAX C needs help to find "sys".  It's easier not to try. */
#include <stat.h>
#else /* def VMS */
#include <sys/stat.h>
#endif /* def VMS [else] */
#endif /* NOSTAT */

#ifdef VMS
#ifndef TCPSOCKET
#include <errno.h>
#endif /* TCPSOCKET */
#endif /* VMS */

#ifdef datageneral
#define fgets(stringbuf,max,fd) dg_fgets(stringbuf,max,fd)
#endif /* datageneral */

#ifdef QNX6
#define readblock kreadblock
#endif /* QNX6 */

/* External Kermit Variables, see ckmain.c for description. */

extern xx_strp xxstring;

extern int local, xitsta, binary, parity, escape, flow, cmd_rows, turn,
  turnch, duplex, ckxech, seslog, dfloc, cnflg, tlevel, pflag, msgflg, mdmtyp,
  zincnt, quiet, repars, techo, network, nzxopts, what, filepeek, recursive;

extern int xaskmore, tt_rows, tt_cols, cmd_cols, g_matchdot, diractive,
  xcmdsrc, nscanfile, reliable, nolinks, cmflgs;

#ifdef VMSORUNIX
extern int zgfs_dir, zgfs_link;
#endif /* VMSORUNIX */

#ifdef CK_IFRO
  extern int remonly;
#endif /* CK_IFRO */

#ifdef OS2
extern int StartedFromDialer ;
extern BYTE vmode;
extern int k95stdout;
#ifndef NT
#define INCL_NOPM
#define INCL_VIO                        /* Needed for ckocon.h */
#include <os2.h>
#undef COMMENT
#else
#define APIRET ULONG
#include <windows.h>
#ifdef CK_TAPI
#include <tapi.h>
#include "ckntap.h"
#endif  /* CK_TAPI */
#ifndef isatty
/* This usually isn't required as oldnames.lib handles it - except in some
 * very old Windows SDKs where it doesn't - David Goodwin 2 July 2023 */
#define isatty _isatty
#endif /* isaatty */
#endif /* NT */
#include "ckocon.h"
#include "ckodir.h"                     /* [jt] 2013/11/21 - for MAXPATHLEN */

int zlink(char *,char *);               /* ckofio.c */
int ttgcwsz();                          /* ckocon.c */

int popup_readpass(int,char*,const char*,char*,int,int); /* ckocon.c */
int popup_readtext(int,char*,const char*,char*,int,int); /* ckocon.c */

#ifdef KUI
int gui_txt_dialog(char*,char*,int,char*,int,char*,int); /* cknwin.c */
#endif /* KUI */

#endif /* OS2 */

#include "ckcfnp.h"                     /* Prototypes (must be last) */

extern long vernum, speed;
extern char *versio, *protv, *ckxv, *ckzv, *fnsv, *connv, *dftty, *cmdv;
extern char *dialv, *loginv, *for_def[], *whil_def[], *xif_def[], *sw_def[];
extern char *foz_def[];
extern char *ckxsys, *ckzsys;
#ifndef OS2
extern char *DIRCMD;
#ifndef UNIX
extern char *DELCMD;
#endif /* UNIX */
#endif /* OS2 */
extern char ttname[], filnam[];
extern CHAR sstate, feol;
extern char *zinptr;

#ifdef UNIX
extern char ** mtchs;                   /* zxpand() file list */
#endif /* UNIX */

#ifndef NOXFER
extern int oopts, omode, oname, opath;  /* O-Packet options */

extern int stdinf, sndsrc, size, rpsiz, urpsiz, fncnv, fnrpath, displa,
  stdouf, isguest, pktlog, nfils, keep, maxrps, fblksiz, frecl, frecfm,
  atcapr, atdiso, spsizf, spsiz, spsizr, spmax, wslotr, prefixing,
  fncact, fnspath, nprotos, g_proto, g_urpsiz, g_spsizf,
  g_spsiz, g_spsizr, g_spmax, g_wslotr, g_prefixing, g_fncact, g_fncnv,
  g_fnspath, g_fnrpath, xfrxla, g_xfrxla;

extern char *cmarg, *cmarg2;

#ifdef CK_ANSIC
/* prototypes for static functions - fdc 30 November 2022 */
static char * xdial( char * );
static int typegetline( int, int, char *, int );
static int callisld( char *, char * );
static int ddcvt( char *, FILE *, int );
static int dncvt(int, int, int, int );
static int renameone(char *,
  char *,int,int,int,int,int,int,int,int,int,int,int);
static int typeline( char *, int, int, FILE * );
static int xxundef( char *, int, int );
#endif  /* CK_ANSIC */

#ifndef NOMSEND                         /* Multiple SEND */
extern char *msfiles[];
#endif /* NOMSEND */
extern char fspec[];                    /* Most recent filespec */
extern int fspeclen;

#ifdef CK_TMPDIR
extern int f_tmpdir;                    /* Directory changed temporarily */
extern char savdir[];                   /* For saving current directory */
#endif /* CK_TMPDIR */

extern struct keytab protos[];          /* File transfer protocols */
extern struct ck_p ptab[NPROTOS];
#endif /* NOXFER */

#ifdef DCMDBUF                          /* Declarations from cmd package */
extern char *cmdbuf, *atmbuf;           /* Command buffers */
#else
extern char cmdbuf[], atmbuf[];         /* Command buffers */
#endif /* DCMDBUF */

extern int nopush;

#ifdef TYPEINTERPRET
extern int type_intrp;                  /* TYPE /INTERPRET */
#endif  /* TYPEINTERPRET */

#ifndef NOSPL
int askflag = 0;                        /* ASK-class command active */
int echostars = 0;                      /* ASKQ should echo asterisks */
extern char **a_ptr[];
extern int a_dim[];
extern int a_link[];
extern char **m_xarg[];
extern int n_xarg[];
extern struct mtab *mactab;
extern int nmac;
extern long ck_alarm;
extern char alrm_date[], alrm_time[];
extern int x_ifnum;
#endif /* NOSPL */

extern int inserver;                    /* I am IKSD */
extern int backgrd;                     /* Kermit executing in background */
extern char psave[];                    /* For saving & restoring prompt */
extern char *tp;                        /* Temporary buffer */

int readblock = 4096;                   /* READ buffer size */
CHAR * readbuf = NULL;                  /* Pointer to read buffer */
int readsize = 0;                       /* Number of chars actually read */
int getcmd = 0;                         /* GET-class command was given */

char chgsourcedir[CKMAXPATH+1] = { 0,0 }; /* Source directory for CHANGE */
char chgdestdir[CKMAXPATH+1] = { 0,0 }; /* Destination directory for CHANGE */
char chgbackupdir[CKMAXPATH+1] = { 0,0 }; /* Backup directory for CHANGE */

extern int zchkod, zchkid;

/*  C K U U S 6 --  "User Interface" for Unix Kermit (Part 6)  */

struct keytab deltab[] = {              /* DELETE Command Options */
    { "/all",           DEL_ALL,  CM_INV },
    { "/after",         DEL_AFT,  CM_ARG },
    { "/ask",           DEL_ASK,  0 },
    { "/before",        DEL_BEF,  CM_ARG },
    { "/directories",   DEL_DIR,  0 },
    { "/dotfiles",      DEL_DOT,  0 },
    { "/except",        DEL_EXC,  CM_ARG },
    { "/heading",       DEL_HDG,  0 },
    { "/l",             DEL_LIS,  CM_INV|CM_ABR },
    { "/larger-than",   DEL_LAR,  CM_ARG },
    { "/list",          DEL_LIS,  0 },
    { "/log",           DEL_LIS,  CM_INV },
    { "/noask",         DEL_NAS,  0 },
    { "/nodotfiles",    DEL_NOD,  0 },
    { "/noheading",     DEL_NOH,  0 },
    { "/nol",           DEL_NOL,  CM_INV|CM_ABR },
    { "/nolist",        DEL_NOL,  0 },
    { "/nolog",         DEL_NOL,  CM_INV },
    { "/nopage",        DEL_NOP,  0 },
    { "/not-after",     DEL_NAF,  CM_ARG },
    { "/not-before",    DEL_NBF,  CM_ARG },
    { "/not-since",     DEL_NAF,  CM_INV|CM_ARG },
    { "/page",          DEL_PAG,  0 },
    { "/quiet",         DEL_QUI,  CM_INV },
    { "/recursive",     DEL_REC,  0 },
    { "/simulate",      DEL_SIM,  0 },
    { "/since",         DEL_AFT,  CM_ARG|CM_INV },
    { "/smaller-than",  DEL_SMA,  CM_ARG },
    { "/summary",       DEL_SUM,  0 },
    { "/tree",          DEL_ALL,  0 },
    { "/type",          DEL_TYP,  CM_ARG },
    { "/verbose",       DEL_VRB,  CM_INV }
};
int ndeltab = sizeof(deltab)/sizeof(struct keytab);

/* /QUIET-/VERBOSE (/LIST-/NOLIST) (/LOG-/NOLOG) table */

struct keytab qvswtab[] = {
    { "/l",           DEL_LIS,  CM_INV|CM_ABR },
    { "/list",        DEL_LIS,  0 },
    { "/log",         DEL_LIS,  CM_INV },
    { "/nol",         DEL_NOL,  CM_INV|CM_ABR },
    { "/nolist",      DEL_NOL,  0 },
    { "/nolog",       DEL_NOL,  CM_INV },
    { "/quiet",       DEL_QUI,  CM_INV },
    { "/verbose",     DEL_VRB,  CM_INV }
};
int nqvswtab = sizeof(qvswtab)/sizeof(struct keytab);

static struct keytab renamsw[] = {
    { "/collision",   REN_OVW,  CM_ARG },
#ifndef NOUNICODE
    { "/convert",     REN_XLA,  CM_ARG },
#endif  /* NOUNICODE */
    { "/fixspaces",   REN_SPA,  CM_ARG },
    { "/l",           DEL_LIS,  CM_INV|CM_ABR },
    { "/list",        DEL_LIS,  0      },
    { "/log",         DEL_LIS,  CM_INV },
    { "/lower",       REN_LOW,  CM_ARG },
    { "/nol",         DEL_NOL,  CM_INV|CM_ABR },
    { "/nolist",      DEL_NOL,  0      },
    { "/nolog",       DEL_NOL,  CM_INV },
    { "/quiet",       DEL_QUI,  CM_INV },
    { "/replace",     REN_RPL,  CM_ARG },
    { "/simulate",    DEL_SIM,  0      },
    { "/upper",       REN_UPP,  CM_ARG },
    { "/verbose",     DEL_VRB,  CM_INV }
};
static int nrenamsw = sizeof(renamsw)/sizeof(struct keytab);

static struct keytab renamset[] = {
    { "collision",    REN_OVW,  0 },
    { "list",         DEL_LIS,  0 }
};
static int nrenamset = sizeof(renamset)/sizeof(struct keytab);

/* Args for RENAME /LOWER: and /UPPER: */

static struct keytab r_upper[] = {
    { "all",   1, 0 },
    { "lower", 0, 0 }
};

static struct keytab r_lower[] = {
    { "all",   1, 0 },
    { "upper", 0, 0 }
};

/* Args for RENAME /COLLISION... */

#define RENX_FAIL 0
#define RENX_OVWR 1
#define RENX_SKIP 2

static struct keytab r_collision[] = {
    { "fail",      RENX_FAIL, 0 },
    { "overwrite", RENX_OVWR, 0 },
    { "proceed",   RENX_SKIP, CM_INV },
    { "skip",      RENX_SKIP, 0 }
};
static int nr_collision = sizeof(r_collision)/sizeof(struct keytab);
/*
  This started out being a clone of the DELETE command parser, but
  now it has some unique switches of its own with numeric IDs instead
  of DEL_xxx.  Census:
    999 swap-bytes
    998 append
    997 fromb64
    996 tob64
    995 preserve
    994 overwrite
    993 toscreen
    992 interpret
*/
struct keytab copytab[] = {
    { "/append",      998,      0 },
#ifndef NOSPL
    { "/fromb64",     997,      0 },
#endif /* NOSPL */
#ifdef COPYINTERPRET
    { "/interpret",   992,      0 },    /* fdc 20 Sep 2022 */
#endif  /* COPYINTERPRET */
    { "/l",           DEL_LIS,  CM_INV|CM_ABR },
    { "/list",        DEL_LIS,  0 },
    { "/log",         DEL_LIS,  CM_INV },
    { "/nol",         DEL_NOL,  CM_INV|CM_ABR },
    { "/nolist",      DEL_NOL,  0 },
    { "/nolog",       DEL_NOL,  CM_INV },
    { "/overwrite",   994,      CM_ARG },
#ifndef NOXFER
    { "/preserve",    995,      0 },
#endif  /* NOXFER */
    { "/quiet",       DEL_QUI,  CM_INV },
    { "/swap-bytes",  999,      0 },
#ifndef NOSPL
    { "/tob64",       996,      0 },
#endif /* NOSPL */
    { "/toscreen",    993,      0 },
    { "/verbose",     DEL_VRB,  CM_INV }
};
int ncopytab = sizeof(copytab)/sizeof(struct keytab);

#define OVW_ALWAYS 0
#define OVW_NEVER  1
#define OVW_OLDER  2
#define OVW_NEWER  3

static struct keytab ovwtab[] = {
    { "always", OVW_ALWAYS, 0 },
    { "never",  OVW_NEVER, 0 },
    { "newer",  OVW_NEWER, 0 },
    { "older",  OVW_OLDER, 0 }
};
static int novwtab = 4;

#ifndef NOXFER
static struct keytab gettab[] = {       /* GET options */
    { "/as-name",         SND_ASN, CM_ARG },
    { "/binary",          SND_BIN, 0 },
#ifdef CALIBRATE
    { "/calibrate",       SND_CAL, CM_INV },
#endif /* CALIBRATE */
#ifdef PIPESEND
    { "/co",              SND_CMD, CM_INV|CM_ABR|CM_PSH },
    { "/command",         SND_CMD, CM_PSH },
#endif /* PIPESEND */
    { "/confirm",         SND_CFM, CM_ARG },
    { "/delete",          SND_DEL, 0 },
    { "/except",          SND_EXC, CM_ARG },
    { "/filenames",       SND_NAM, CM_ARG },
#ifdef PIPESEND
    { "/filter",          SND_FLT, CM_ARG|CM_PSH },
#endif /* PIPESEND */
#ifdef VMS
    { "/image",           SND_IMG, 0 },
    { "/labeled",         SND_LBL, 0 },
#else
    { "/image",           SND_BIN, CM_INV },
#endif /* VMS */
#ifdef CK_TMPDIR
    { "/move-to",         SND_MOV, CM_ARG },
#endif /* CK_TMPDIR */
    { "/pathnames",       SND_PTH, CM_ARG },
    { "/pipes",           SND_PIP, CM_ARG|CM_PSH },
    { "/quiet",           SND_SHH, 0 },
#ifdef CK_RESEND
    { "/recover",         SND_RES, 0 },
#endif /* CK_RESEND */
    { "/recursive",       SND_REC, 0 },
    { "/rename-to",       SND_REN, CM_ARG },
#ifdef COMMENT
    { "/smaller-than",    SND_SMA, CM_ARG },
#endif /* COMMENT */
    { "/subdirectories",  SND_REC, CM_INV },
    { "/text",            SND_TXT, 0 },
    { "/transparent",     SND_XPA, 0 }
};
#define NGETTAB sizeof(gettab)/sizeof(struct keytab)
static int ngettab = NGETTAB;

static struct keytab rcvtab[] = {       /* RECEIVE options */
    { "/as-name",         SND_ASN, CM_ARG },
    { "/binary",          SND_BIN, 0 },
#ifdef CALIBRATE
    { "/calibrate",       SND_CAL, CM_INV },
#endif /* CALIBRATE */
#ifdef PIPESEND
    { "/co",              SND_CMD, CM_INV|CM_ABR|CM_PSH },
    { "/command",         SND_CMD, CM_PSH },
#endif /* PIPESEND */
    { "/confirm",         SND_CFM, CM_ARG },
    { "/except",          SND_EXC, CM_ARG },
    { "/filenames",       SND_NAM, CM_ARG },
#ifdef PIPESEND
    { "/filter",          SND_FLT, CM_ARG|CM_PSH },
#endif /* PIPESEND */
#ifdef VMS
    { "/image",           SND_IMG, 0 },
    { "/labeled",         SND_LBL, 0 },
#else
    { "/image",           SND_BIN, CM_INV },
#endif /* VMS */
#ifdef CK_TMPDIR
    { "/move-to",         SND_MOV, CM_ARG },
#endif /* CK_TMPDIR */
    { "/pathnames",       SND_PTH, CM_ARG },
    { "/pipes",           SND_PIP, CM_ARG|CM_PSH },
#ifdef CK_XYZ
    { "/protocol",        SND_PRO, CM_ARG },
#else
    { "/protocol",        SND_PRO, CM_ARG|CM_INV },
#endif /* CK_XYZ */
    { "/quiet",           SND_SHH, 0 },
    { "/recursive",       SND_REC, 0 },
    { "/rename-to",       SND_REN, CM_ARG },
    { "/text",            SND_TXT, 0 },
    { "/transparent",     SND_XPA, 0 }
};
#define NRCVTAB sizeof(rcvtab)/sizeof(struct keytab)
static int nrcvtab = NRCVTAB;
#endif /* NOXFER */

/* WAIT table */

#define WAIT_FIL 997
#define WAIT_MDM 998

struct keytab waittab[] = {
    { "cd",            BM_DCD,   CM_INV }, /* (Carrier Detect) */
    { "cts",           BM_CTS,   CM_INV }, /* (Clear To Send)  */
    { "dsr",           BM_DSR,   CM_INV }, /* (Data Set Ready) */
    { "file",          WAIT_FIL, 0 },      /* New category selector keywords */
    { "modem-signals", WAIT_MDM, 0 },      /* ... */
    { "ri",            BM_RNG,   CM_INV }  /* (Ring Indicator) */
};
int nwaittab = (sizeof(waittab) / sizeof(struct keytab));

/* Modem signal table */

struct keytab mstab[] = {
    { "cd",    BM_DCD, 0 },             /* Carrier Detect */
    { "cts",   BM_CTS, 0 },             /* Clear To Send  */
    { "dsr",   BM_DSR, 0 },             /* Data Set Ready */
    { "ri",    BM_RNG, 0 }              /* Ring Indicator */
};
int nms = (sizeof(mstab) / sizeof(struct keytab));

#define WF_MOD 1
#define WF_DEL 2
#define WF_CRE 3

struct keytab wfswi[] = {               /* WAIT FILE switches */
    { "creation",     WF_CRE, 0 },      /* Wait for file to be created */
    { "deletion",     WF_DEL, 0 },      /* Wait for file to be deleted */
    { "modification", WF_MOD, 0 }       /* Wait for file to be modified */
};
int nwfswi = (sizeof(wfswi) / sizeof(struct keytab));

#ifndef NOSPL
struct keytab asgtab[] = {              /* Assignment operators for "." */
    { "::=", 2, 0 },                    /* ASSIGN and EVALUATE */
    { ":=",  1, 0 },                    /* ASSIGN */
    { "=",   0, 0 }                     /* DEFINE */
};
int nasgtab = (sizeof(asgtab) / sizeof(struct keytab));

struct keytab opntab[] = {
#ifndef NOPUSH
    { "!read",  OPN_PI_R, CM_INV },
    { "!write", OPN_PI_W, CM_INV },
#endif /* NOPUSH */
    { "append", OPN_FI_A, 0 },
    { "host",   OPN_NET,  0 },
#ifdef OS2
    { "line",   OPN_SER,  CM_INV },
    { "port",   OPN_SER,  0 },
#else
    { "line",   OPN_SER,  0 },
    { "port",   OPN_SER,  CM_INV },
#endif /* OS2 */
    { "read",   OPN_FI_R, 0 },
    { "write",  OPN_FI_W, 0 }
};
int nopn = (sizeof(opntab) / sizeof(struct keytab));

/* IF conditions */

#define  XXIFCO 0       /* IF COUNT */
#define  XXIFER 1       /* IF ERRORLEVEL */
#define  XXIFEX 2       /* IF EXIST */
#define  XXIFFA 3       /* IF FAILURE */
#define  XXIFSU 4       /* IF SUCCESS */
#define  XXIFNO 5       /* IF NOT */
#define  XXIFDE 6       /* IF DEFINED */
#define  XXIFEQ 7       /* IF EQUAL (strings) */
#define  XXIFAE 8       /* IF = (numbers) */
#define  XXIFLT 9       /* IF < (numbers) */
#define  XXIFGT 10      /* IF > (numbers) */
#define  XXIFLL 11      /* IF Lexically Less Than (strings) */
#define  XXIFLG 12      /* IF Lexically Greater Than (strings) */
#define  XXIFEO 13      /* IF EOF (READ file) */
#define  XXIFBG 14      /* IF BACKGROUND */
#define  XXIFNU 15      /* IF NUMERIC */
#define  XXIFFG 16      /* IF FOREGROUND */
#define  XXIFDI 17      /* IF DIRECTORY */
#define  XXIFNE 18      /* IF NEWER */
#define  XXIFRO 19      /* IF REMOTE-ONLY */
#define  XXIFAL 20      /* IF ALARM */
#define  XXIFSD 21      /* IF STARTED-FROM-DIALER */
#define  XXIFTR 22      /* IF TRUE */
#define  XXIFNT 23      /* IF FALSE */
#define  XXIFTM 24      /* IF TERMINAL-MACRO */
#define  XXIFEM 25      /* IF EMULATION */
#define  XXIFOP 26      /* IF OPEN */
#define  XXIFLE 27      /* IF <= */
#define  XXIFGE 28      /* IF >= */
#define  XXIFIP 29      /* IF INPATH */
#define  XXIFTA 30      /* IF TAPI */
#define  XXIFMA 31      /* IF MATCH */
#define  XXIFFL 32      /* IF FLAG */
#define  XXIFAB 33      /* IF ABSOLUTE */
#define  XXIFAV 34      /* IF AVAILABLE */
#define  XXIFAT 35      /* IF ASKTIMEOUT */
#define  XXIFRD 36      /* IF READABLE */
#define  XXIFWR 37      /* IF WRITEABLE */
#define  XXIFAN 38      /* IF ... AND ... */
#define  XXIFOR 39      /* IF ... OR ... */
#define  XXIFLP 40      /* IF left parenthesis */
#define  XXIFRP 41      /* IF right parenthesis */
#define  XXIFNQ 42      /* IF != (== "NOT =") */
#define  XXIFQU 43      /* IF QUIET */
#define  XXIFCK 44      /* IF C-KERMIT */
#define  XXIFK9 45      /* IF K-95 */
#define  XXIFMS 46      /* IF MS-KERMIT */
#define  XXIFWI 47      /* IF WILD */
#define  XXIFLO 48      /* IF LOCAL */
#define  XXIFCM 49      /* IF COMMAND */
#define  XXIFFP 50      /* IF FLOAT */
#define  XXIFIK 51      /* IF IKS */
#define  XXIFKB 52      /* IF KBHIT */
#define  XXIFKG 53      /* IF KERBANG */
#define  XXIFVE 54      /* IF VERSION */
#define  XXIFDC 55      /* IF DECLARED */
#define  XXIFGU 56      /* IF GUI */
#define  XXIFLN 57      /* IF LINK */
#define  XXIFDB 58      /* IF DEBUG */
#define  XXIFFU 59      /* IF FUNCTION */
#define  XXIFNN 60      /* IF NEQ (lexically not equal) */
#define  XXIFLLE 61     /* IF LLE (lexically less than or equal) */
#define  XXIFLGE 62     /* IF LLE (lexically less than or equal) */
#define  XXIFTXT 63     /* IF TEXT (file) */
#define  XXIFBIN 64     /* IF BINARY (file) */

struct keytab iftab[] = {               /* IF commands */
    { "!",          XXIFNO, 0 },
    { "!=",         XXIFNQ, 0 },
    { "&&",         XXIFAN, 0 },
    { "(",          XXIFLP, 0 },
    { ")",          XXIFRP, 0 },
    { "<",          XXIFLT, 0 },
    { "<=",         XXIFLE, 0 },
    { "=",          XXIFAE, 0 },
    { "==",         XXIFAE, CM_INV },
    { ">",          XXIFGT, 0 },
    { ">=",         XXIFGE, 0 },
    { "absolute",   XXIFAB, 0 },
    { "alarm",      XXIFAL, 0 },
    { "and",        XXIFAN, 0 },
    { "asktimeout", XXIFAT, 0 },
    { "available",  XXIFAV, 0 },
    { "background", XXIFBG, 0 },
    { "binary",     XXIFBIN,0 },
    { "c-kermit",   XXIFCK, 0 },
    { "command",    XXIFCM, 0 },
    { "count",      XXIFCO, 0 },
    { "dcl",        XXIFDC, CM_INV },
    { "debug",      XXIFDB, 0 },
    { "declared",   XXIFDC, 0 },
    { "defined",    XXIFDE, 0 },
#ifdef CK_TMPDIR
    { "directory",  XXIFDI, 0 },
#endif /* CK_TMPDIR */
    { "emulation",  XXIFEM, 0 },
#ifdef COMMENT
    { "eof",        XXIFEO, 0 },
#endif /* COMMENT */
    { "equal",      XXIFEQ, 0 },
    { "error",      XXIFFA, CM_INV },
    { "exist",      XXIFEX, 0 },
    { "failure",    XXIFFA, 0 },
    { "false",      XXIFNT, 0 },
    { "flag",       XXIFFL, 0 },
#ifdef CKFLOAT
    { "float",      XXIFFP, 0 },
#endif /* CKFLOAT */
    { "foreground", XXIFFG, 0 },
    { "function",   XXIFFU, 0 },
#ifdef OS2
    { "gui",        XXIFGU, 0 },
#else
    { "gui",        XXIFGU, CM_INV },
#endif /* OS2 */
#ifdef IKSD
    { "iksd",       XXIFIK, 0 },
#else
    { "iksd",       XXIFIK, CM_INV },
#endif /* IKSD */
    { "integer",    XXIFNU, CM_INV },
    { "k-95",       XXIFK9, CM_INV },
    { "kbhit",      XXIFKB, 0 },
#ifdef UNIX
    { "kerbang",    XXIFKG, 0 },
#else
    { "kerbang",    XXIFKG, CM_INV },
#endif /* UNIX */
    { "lge",        XXIFLGE,0 },
    { "lgt",        XXIFLG, 0 },
#ifdef UNIX
    { "link",       XXIFLN, 0 },
#endif /* UNIX */
    { "lle",        XXIFLLE,0 },
    { "llt",        XXIFLL, 0 },
    { "local",      XXIFLO, 0 },
    { "match",      XXIFMA, 0 },
    { "ms-kermit",  XXIFMS, CM_INV },
    { "neq",        XXIFNN, 0 },
#ifdef ZFCDAT
    { "newer",      XXIFNE, 0 },
#endif /* ZFCDAT */
    { "not",        XXIFNO, 0 },
    { "numeric",    XXIFNU, 0 },
/*  { "ok",         XXIFSU, CM_INV }, */
    { "open",       XXIFOP, 0 },
    { "or",         XXIFOR, 0 },
    { "quiet",      XXIFQU, 0 },
    { "readable",   XXIFRD, 0 },
    { "remote-only",XXIFRO, 0 },
    { "started-from-dialer",XXIFSD, CM_INV },
    { "success",    XXIFSU, 0 },
    { "tapi",       XXIFTA, 0 },
#ifdef OS2
    { "terminal-macro", XXIFTM, 0 },
#else
    { "terminal-macro", XXIFTM, CM_INV },
#endif /* OS2 */
    { "text",       XXIFTXT,0 },
    { "true",       XXIFTR, 0 },
    { "version",    XXIFVE, 0 },
    { "wild",       XXIFWI, 0 },
    { "windows",    XXIFK9, 0 },
    { "writeable",  XXIFWR, 0 },
    { "||",         XXIFOR, 0 },
    { "", 0, 0 }
};
int nif = (sizeof(iftab) / sizeof(struct keytab)) - 1;

struct keytab iotab[] = {               /* Keywords for IF OPEN */
    { "!read-file",      ZRFILE, CM_INV },
    { "!write-file",     ZWFILE, CM_INV },
    { "append-file",     ZWFILE, CM_INV },
    { "connection",      8888,   0 },
#ifdef CKLOGDIAL
    { "cx-log",          7777,   0 },
#endif /* CKLOGDIAL */
    { "debug-log",       ZDFILE, 0 },
    { "error",           9999,   0 },
    { "packet-log",      ZPFILE, 0 },
    { "read-file",       ZRFILE, 0 },
    { "screen",          ZSTDIO, 0 },
    { "session-log",     ZSFILE, 0 },
    { "transaction-log", ZTFILE, 0 },
    { "write-file",      ZWFILE, 0 }
};
int niot = (sizeof(iotab) / sizeof(struct keytab));
#endif /* NOSPL */

/* Variables and prototypes */

_PROTOTYP(static int doymdir,(int));
_PROTOTYP(static int renameone,(char *,char *,
                                int,int,int,int,int,int,int,int,int,int,int));

#ifdef NETCONN
extern int nnetdir;                     /* How many network directories */
#endif /* NETCONN */
#ifdef CK_SECURITY
_PROTOTYP(int ck_krb4_is_installed,(void));
_PROTOTYP(int ck_krb5_is_installed,(void));
_PROTOTYP(int ck_ntlm_is_installed,(void));
_PROTOTYP(int ck_srp_is_installed,(void));
_PROTOTYP(int ck_ssleay_is_installed,(void));
_PROTOTYP(int ck_ssh_is_installed,(void));
_PROTOTYP(int ck_crypt_is_installed,(void));
#else
#define ck_krb4_is_installed() (0)
#define ck_krb5_is_installed() (0)
#define ck_ntlm_is_installed() (0)
#define ck_srp_is_installed() (0)
#define ck_ssleay_is_installed() (0)
#define ck_ssh_is_installed() (0)
#define ck_crypt_is_installed() (0)
#endif /* CK_SECURITY */

#define AV_KRB4   1
#define AV_KRB5   2
#define AV_NTLM   3
#define AV_SRP    4
#define AV_SSL    5
#define AV_CRYPTO 6
#define AV_SSH    7

struct keytab availtab[] = {             /* Available authentication types */
    { "crypto",     AV_CRYPTO, CM_INV }, /* and encryption */
    { "encryption", AV_CRYPTO, 0 },
    { "k4",         AV_KRB4,   CM_INV },
    { "k5",         AV_KRB5,   CM_INV },
    { "kerberos4",  AV_KRB4,   0 },
    { "kerberos5",  AV_KRB5,   0 },
    { "krb4",       AV_KRB4,   CM_INV },
    { "krb5",       AV_KRB5,   CM_INV },
    { "ntlm",       AV_NTLM,   0 },
    { "srp",        AV_SRP,    0 },
    { "ssh",        AV_SSH,    0 },
    { "ssl",        AV_SSL,    0 },
    { "tls",        AV_SSL,    0 },
    { "",           0,         0 }
};
int availtabn = sizeof(availtab)/sizeof(struct keytab)-1;

#ifndef NODIAL
_PROTOTYP(static int ddcvt, (char *, FILE *, int) );
#ifdef COMMENT                          /* New prototype above */
_PROTOTYP(static int dncvt, (int, int, int, int) );
#endif  /* COMMENT */
_PROTOTYP(char * getdname, (void) );

static int partial  = 0;                /* For partial dial */
static char *dscopy = NULL;
int dialtype = -1;

char *dialnum = (char *)0;              /* Remember DIAL number for REDIAL */
int dirline = 0;                        /* Dial directory line number */
extern char * dialdir[];                /* Dial directory file names */
extern int dialdpy;                     /* DIAL DISPLAY on/off */
extern int ndialdir;                    /* How many dial directories */
extern int ntollfree;                   /* Toll-free call info */
extern int ndialpxx;                    /* List of PBX exchanges */
extern char *dialtfc[];
char * matchpxx = NULL;                 /* PBX exchange that matched */
extern int nlocalac;                    /* Local area-code list */
extern char * diallcac[];
extern int tttapi;
#ifdef CK_TAPI
extern int tapiconv;                    /* TAPI Conversions */
extern int tapipass;                    /* TAPI Passthrough */
#endif /* CK_TAPI */
extern int dialatmo;
extern char * dialnpr, * dialsfx;
extern char * dialixp, * dialixs, * dialmac;
extern char * dialldp, * diallds, * dialtfp;
extern char * dialpxi, * dialpxo, * diallac;
extern char * diallcp, * diallcs, * diallcc;
extern char * dialpxx[];

extern int dialcnf;                     /* DIAL CONFIRMATION */
int dialfld = 0;                        /* DIAL FORCE-LONG-DISTANCE */
int dialsrt = 1;                        /* DIAL SORT ON */
int dialrstr = 6;                       /* DIAL RESTRICTION */
int dialtest = 0;                       /* DIAL TEST */
int dialcount = 0;                      /* \v(dialcount) */

extern int dialsta;                     /* Dial status */
int dialrtr = -1,                       /* Dial retries */
    dialint = 10;                       /* Dial retry interval */
extern long dialcapas;                  /* Modem capabilities */
extern int dialcvt;                     /* DIAL CONVERT-DIRECTORY */
#endif /* NODIAL */

#ifndef NOSPL
int ifc,                                /* IF case */
    not = 0,                            /* Flag for IF NOT */
    ifargs = 0;                         /* Count of IF condition words */
extern int vareval;
#ifdef DCMDBUF
extern int
 *ifcmd,  *count,  *iftest, *intime,
    *inpcas, *takerr, *merror, *xquiet, *xvarev;
#else
extern int ifcmd[];                     /* Last command was IF */
extern int iftest[];                    /* Last IF was true */
extern int count[];                     /* For IF COUNT, one for each cmdlvl */
extern int intime[];                    /* Ditto for other stackables... */
extern int inpcas[];
extern int takerr[];
extern int merror[];
extern int xquiet[];
extern int xvarev[];
#endif /* DCMDBUF */
#else
extern int takerr[];
#endif /* NOSPL */

#ifdef DCMDBUF
extern char *line;                      /* Character buffer for anything */
extern char *tmpbuf;
#else
extern char line[], tmpbuf[];
#endif /* DCMDBUF */
extern char *lp;                        /* Pointer to line buffer */

int cwdf = 0;                           /* CWD has been done */

/* Flags for ENABLE/DISABLE */
extern int en_cwd, en_cpy, en_del, en_dir, en_fin,
   en_get, en_hos, en_ren, en_sen, en_set, en_spa, en_typ, en_who, en_bye,
   en_asg, en_que, en_ret, en_mai, en_pri, en_mkd, en_rmd, en_xit, en_ena;
extern int en_ena_lock;

extern FILE *tfile[];                   /* File pointers for TAKE command */
extern char *tfnam[];                   /* Names of TAKE files */
extern int tfline[];                    /* TAKE-file line number */

extern int success;                     /* Command success/failure flag */
extern int cmdlvl;                      /* Current position in command stack */

#ifndef NOSPL
extern int maclvl;                      /* Macro to execute */
extern char *macx[];                    /* Index of current macro */
extern char *mrval[];                   /* Macro return value */
extern char *macp[];                    /* Pointer to macro */
extern int macargc[];                   /* ARGC from macro invocation */

#ifdef COMMENT
extern char *m_line[];
#endif /* COMMENT */

extern char *m_arg[MACLEVEL][NARGS];    /* Stack of macro arguments */
extern char *g_var[];                   /* Global variables %a, %b, etc */

#ifdef DCMDBUF
extern struct cmdptr *cmdstk;           /* The command stack itself */
#else
extern struct cmdptr cmdstk[];          /* The command stack itself */
#endif /* DCMDBUF */
#endif /* NOSPL */

#define xsystem(s) zsyscmd(s)

static int wx, wy, wz = 0;
static char *ws, *wp;

#ifdef OS2
_PROTOTYP( int os2settitle, (char *, int) );
#endif /* OS2 */

extern struct keytab yesno[], onoff[], fntab[];
extern int nyesno, nfntab;

#ifndef NOSPL

/* Do the ASK, ASKQ, GETOK, and READ commands */

int asktimedout = 0;

#define ASK_PUP 1
#define ASK_TMO 2
#define ASK_GUI 3
#define ASK_QUI 4
#define ASK_DEF 5
#define ASK_ECH 6

#define GETC_CHK 1
#define GETC_TMO 2
#define GETC_QUI 3

static struct keytab asktab[] = {
    {  "/default", ASK_DEF, CM_ARG },
    {  "/gui",     ASK_GUI,
#ifdef KUI
           0
#else /* KUI */
           CM_INV
#endif /* KUI */
    },
    { "/popup",    ASK_PUP,
#ifdef OS2
           0
#else /* OS2 */
           CM_INV
#endif /* OS2 */
    },
    { "/quiet",    ASK_QUI, 0 },
    { "/timeout",  ASK_TMO, CM_ARG },
    { "", 0, 0 }
};
static int nasktab = sizeof(asktab)/sizeof(struct keytab)-1;

static struct keytab askqtab[] = {
    { "/default",  ASK_DEF, CM_ARG },
    { "/echo",     ASK_ECH, CM_ARG },
    { "/gui",      ASK_GUI,
#ifdef KUI
           0
#else /* KUI */
           CM_INV
#endif /* KUI */
    },
    { "/noecho",   ASK_QUI, CM_INV },
    { "/popup",    ASK_PUP,
#ifdef OS2
           0
#else /* OS2 */
           CM_INV
#endif /* OS2 */
    },
    { "/quiet",    ASK_QUI, 0 },
    { "/timeout",  ASK_TMO, CM_ARG },
    { "", 0, 0 }
};
static int naskqtab = sizeof(askqtab)/sizeof(struct keytab)-1;

static struct keytab getctab[] = {
    { "/check",    GETC_CHK, 0 },
    { "/quiet",    GETC_QUI, 0 },
    { "/timeout",  GETC_TMO, CM_ARG },
    { "", 0, 0 }
};
static int ngetctab = sizeof(getctab)/sizeof(struct keytab)-1;

int
#ifdef CK_ANSIC
doask( int cx )
#else
doask(cx) int cx;
#endif /* CK_ANSIC */
{
    extern int asktimer, timelimit;
#ifdef CK_RECALL
    extern int on_recall;
#endif /* CK_RECALL */
    int echochar = 0;
    int popupflg = 0;
    int guiflg = 0;
    int nomsg = 0;
    int mytimer = 0;
    int peek = 0;
#ifdef CK_APC
    extern int apcactive, apcstatus;
#endif /* CK_APC */

    char dfbuf[1024];                   /* Buffer for default answer */
    char * dfanswer = NULL;             /* Pointer to it */

    char vnambuf[VNAML+1];              /* Buffer for variable names */
    char *vnp = NULL;                   /* Pointer to same */

    dfbuf[0] = NUL;
    vnambuf[0] = NUL;

#ifdef CK_APC
    if ( apcactive != APC_INACTIVE && (apcstatus & APC_NOINP) ) {
        return(success = 0);
    }
#endif /* CK_APC */

    mytimer = asktimer;                 /* Inherit global ASK timer */
    echostars = 0;                      /* For ASKQ */

    if (cx == XXASK || cx == XXASKQ) {
        struct FDB sw, fl;
        int getval;
        char c;
        if (cx == XXASKQ)               /* Don't log ASKQ response */
          debok = 0;
        cmfdbi(&sw,                     /* First FDB - command switches */
               _CMKEY,                  /* fcode */
               "Variable name or switch",
               "",                      /* default */
               "",                      /* addtl string data */
               ((cx == XXASK) ? nasktab : naskqtab), /* Table size */
               4,                       /* addtl numeric data 2: 4 = cmswi */
               xxstring,                /* Processing function */
               ((cx == XXASK) ? asktab : askqtab), /* Keyword table */
               &fl                      /* Pointer to next FDB */
               );
        cmfdbi(&fl,                     /* Anything that doesn't match */
               _CMFLD,                  /* fcode */
               "",                      /* hlpmsg */
               "",                      /* default */
               "",                      /* addtl string data */
               0,                       /* addtl numeric data 1 */
               0,                       /* addtl numeric data 2 */
               NULL,
               NULL,
               NULL
               );
        while (1) {                     /* Parse 0 or more switches */
            wx = cmfdb(&sw);             /* Parse something */
            if (wx < 0)
              return(wx);
            if (cmresult.fcode != _CMKEY) /* Break out if not a switch */
              break;
            c = (char)cmgbrk();
            if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
                printf("?This switch does not take an argument\n");
                return(-9);
            }
            if (!getval && (cmgkwflgs() & CM_ARG)) {
                printf("?This switch requires an argument\n");
                return(-9);
            }
            switch (cmresult.nresult) {
              case ASK_QUI:
                nomsg = 1;
                if (cx == XXASKQ)
                  echostars = 0;
                break;
              case ASK_PUP:
                popupflg = 1;
                break;
              case ASK_GUI:
                guiflg = 1;
                break;
              case ASK_TMO: {
                  if ((wy = cmnum("seconds","1",10,&wx,xxstring)) < 0)
                    return(wy);
                  if (wx < 0)
                    wx = 0;
                  mytimer = wx;
                  break;
              }
              case ASK_ECH: {
                  if ((wy = cmfld("Character to echo","*",&ws,xxstring)) < 0)
                    return(wy);
                  echochar = *ws;
                  break;
              }
              case ASK_DEF: {
                  if ((wy = cmfld("Text to supply if reply is empty",
                                 "",&ws,xxstring)) < 0)
                    return(wy);
                  ckstrncpy(dfbuf,ws,1024);
                  dfanswer = dfbuf;
                  break;
              }
              default: return(-2);
            }
        }
        /* Have variable name, make copy. */
        ckstrncpy(vnambuf,cmresult.sresult,VNAML);
        vnp = vnambuf;
        if (vnambuf[0] == CMDQ &&
            (vnambuf[1] == '%' || vnambuf[1] == '&'))
          vnp++;
        wy = 0;
        if (*vnp == '%' || *vnp == '&') {
            if ((wy = parsevar(vnp,&wx,&wz)) < 0)
              return(wy);
        }
    } else if (cx == XXGETC) {          /* GETC */
        struct FDB sw, fl;
        int getval;
        char c;
        cmfdbi(&sw,                     /* First FDB - command switches */
               _CMKEY,                  /* fcode */
               "Variable name or switch",
               "",                      /* default */
               "",                      /* addtl string data */
               ngetctab,                /* Table size */
               4,                       /* addtl numeric data 2: 4 = cmswi */
               xxstring,                /* Processing function */
               getctab,                 /* Keyword table */
               &fl                      /* Pointer to next FDB */
               );
        cmfdbi(&fl,                     /* Anything that doesn't match */
               _CMFLD,                  /* fcode */
               "",                      /* hlpmsg */
               "",                      /* default */
               "",                      /* addtl string data */
               0,                       /* addtl numeric data 1 */
               0,                       /* addtl numeric data 2 */
               NULL,
               NULL,
               NULL
               );
        while (1 && !peek) {            /* Parse 0 or more switches */
            wx = cmfdb(&sw);             /* Parse something */
            if (wx < 0)
              return(wx);
            if (cmresult.fcode != _CMKEY) /* Break out if not a switch */
              break;
            c = (char)cmgbrk();
            if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
                printf("?This switch does not take an argument\n");
                return(-9);
            }
            if (!getval && (cmgkwflgs() & CM_ARG)) {
                printf("?This switch requires an argument\n");
                return(-9);
            }
            switch (cmresult.nresult) {
              case GETC_CHK:            /* GETC /CHECK */
                peek = 1;
                break;
              case GETC_QUI:            /* GETC /QUIET */
                nomsg = 1;
                break;
              case GETC_TMO: {          /* GETC /TIMEOUT:sec */
                  if ((wy = cmnum("seconds","1",10,&wx,xxstring)) < 0)
                    return(wy);
                  if (wx < 0)
                    wx = 0;
                  mytimer = wx;
                  break;
              }
              default: return(-2);
            }
        }
        if (peek) {                     /* GETC /CHECK */
/*
  This was intended to mean "check how many characters are waiting to be
  read from standard input".  Conchk() was supposed to do that but it
  doesn't when stdin is redirected.  The best I can do is ask isatty(0)
  whether stdin is a terminal.  If not we'll assume it's redirected stdin.
  Btw, even if stdin really is a terminal conchk() returns 0, even if
  there is typeahead.  - fdc, 21 Apr 2017.
*/
            int itsatty = -1;
            if ((wy = cmcfm()) < 0)      /* Get confirmation */
              return(wy);
            itsatty = isatty(0);        /* Is stdin a tty? */
            debug(F101,"GETC peek","",peek);
            debug(F101,"GETC itsatty","",itsatty);
            return(success = (itsatty > 0) ? 0 : 1);
        }

        /* Regular GETC... Have variable name, make copy. */
        ckstrncpy(vnambuf,cmresult.sresult,VNAML);
        vnp = vnambuf;
        if (vnambuf[0] == CMDQ &&
            (vnambuf[1] == '%' || vnambuf[1] == '&'))
          vnp++;
        wy = 0;
        if (*vnp == '%' || *vnp == '&') {
            if ((wy = parsevar(vnp,&wx,&wz)) < 0)
              return(wy);
        }
    } else if (cx != XXGOK && cx != XXRDBL && !peek) { /* Get variable name */
        if ((wy = cmfld("Variable name","",&ws,NULL)) < 0) {
            if (wy == -3) {
                printf("?Variable name required\n");
                return(-9);
            } else return(wy);
        }
        ckstrncpy(vnambuf,ws,VNAML);     /* Make a copy. */
        vnp = vnambuf;
        if (vnambuf[0] == CMDQ &&
            (vnambuf[1] == '%' || vnambuf[1] == '&'))
          vnp++;
        wy = 0;
        if (*vnp == '%' || *vnp == '&') {
            if ((wy = parsevar(vnp,&wx,&wz)) < 0)
              return(wy);
        }
    }
    if (cx == XXREA || cx == XXRDBL) {  /* READ or READBLOCK command */
        if ((wy = cmcfm()) < 0)          /* Get confirmation */
          return(wy);
        if (chkfn(ZRFILE) < 1) {        /* File open? */
            printf("?Read file not open\n");
            return(success = 0);
        }
        if (!(ws = (char *)readbuf)) {           /* Where to read into. */
            printf("?Oops, no READ buffer!\n");
            return(success = 0);
        }
        wy = zsinl(ZRFILE, ws, readblock); /* Read a line. */
        debug(F111,"read zsinl",ws,wy);
        if (wy < 0) {                    /* On EOF or other error, */
            zclose(ZRFILE);             /* close the file, */
            delmac(vnp,0);              /* delete the variable, */
            return(success = 0);        /* and return failure. */
        } else {                        /* Read was OK. */
            readsize = (int) strlen(ws);
            success = (addmac(vnp,ws) < 0 ? 0 : 1); /* Define variable */
            debug(F111,"read addmac",vnp,success);
            return(success);            /* Return success. */
        }
    }

    /* ASK, ASKQ, GETOK */

    if (cx == XXGOK) {                  /* GETOK can take switches */
        struct FDB sw, fl;
        int getval;
        char c;
        cmfdbi(&sw,                     /* First FDB - command switches */
               _CMKEY,                  /* fcode */
               "Variable name or question prompt",
               "",                      /* default */
               "",                      /* addtl string data */
               nasktab,                 /* addtl numeric data 1: tbl size */
               4,                       /* addtl numeric data 2: 4 = cmswi */
               xxstring,                /* Processing function */
               asktab,                  /* Keyword table */
               &fl                      /* Pointer to next FDB */
               );
        cmfdbi(&fl,                     /* Anything that doesn't match */
               _CMTXT,                  /* fcode */
               "",                      /* hlpmsg */
               "",                      /* default */
               "",                      /* addtl string data */
               0,                       /* addtl numeric data 1 */
               0,                       /* addtl numeric data 2 */
               NULL,
               NULL,
               NULL
               );
        while (1) {                     /* Parse 0 or more switches */
            wx = cmfdb(&sw);             /* Parse something */
            if (wx < 0)
              return(wx);
            if (cmresult.fcode != _CMKEY) /* Break out if not a switch */
              break;
            c = (char)cmgbrk();
            if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
                printf("?This switch does not take an argument\n");
                return(-9);
            }
            if (!getval && (cmgkwflgs() & CM_ARG)) {
                printf("?This switch requires an argument\n");
                return(-9);
            }
            switch (cmresult.nresult) {
              case ASK_PUP:
                popupflg = 1;
                break;
              case ASK_GUI:
                guiflg = 1;
                break;
              case ASK_TMO: {
                  if ((wy = cmnum("seconds","1",10,&wx,xxstring)) < 0)
                    return(wy);
                  if (wx < 0)
                    wx = 0;
                  mytimer = wx;
                  break;
              }
              case ASK_DEF: {
                  if ((wy = cmfld("Text to supply if reply is empty",
                                 "",&ws,xxstring)) < 0)
                    return(wy);
                  ckstrncpy(dfbuf,ws,1024);
                  dfanswer = dfbuf;
                  break;
              }
              case ASK_QUI:
                nomsg = 1;
                break;
              default: return(-2);
            }
        }
        wp = cmresult.sresult;
    } else
      if ((wy = cmtxt(
"Prompt,\n\
 enclose in { braces } or \" quotes \" to preserve leading and trailing\n\
 spaces, precede question mark with backslash (\\).",
                   "",&wp,xxstring)) < 0)
        return(wy);

    if (!wp) wp = "";
#ifndef NOLOCAL
#ifdef OS2
    if (popupflg) {                     /* Popup requested */
        int len = -1;
        ckstrncpy(tmpbuf,brstrip(wp),TMPBUFSIZ);
        wp = tmpbuf;
        if (cx == XXASK || cx == XXASKQ) {
            if (cx == XXASK)
              len = popup_readtext(vmode,NULL,wp,line,LINBUFSIZ,mytimer);
            else
              len = popup_readpass(vmode,NULL,wp,line,LINBUFSIZ,mytimer);
            asktimedout = ( len < 0 && mytimer );
        } else if (cx == XXGOK) {
            printf("?Sorry, GETOK /POPUP not implemented yet\n");
            timelimit = 0;
            return(-9);
        }
        if (len >= 0) {
            wy = addmac(vnp,(char *)line); /* Add it to the macro table. */
        } else if ( asktimedout && dfanswer ) {
            wy = addmac(vnp,dfanswer);       /* Add it to the macro table. */
            asktimedout = 0;
            len = 0;
        }
        timelimit = 0;
        return(success = ((len >= 0) && (wy >= 0)) && !asktimedout);
    }
#ifdef KUI
    if (guiflg) {                       /* GUI requested */
        int rc, n;
        char * s1;
        s1 = tmpbuf;
        n = TMPBUFSIZ-1;
        zzstring(brstrip(wp),&s1,&n);
        wp = tmpbuf;
        if (cx == XXASK || cx == XXASKQ) {
            rc = gui_txt_dialog(NULL,wp,(cx == XXASK),
                                line,LINBUFSIZ,dfanswer,mytimer);
            asktimedout = (rc == -1 && mytimer);
            if (rc == 1) {
                wy = addmac(vnp,(char *)line); /* Add it to the macro table. */
            } else if ( asktimedout && dfanswer ) {
                wy = addmac(vnp,dfanswer); /* Add default to macro table. */
                asktimedout = 0;
                rc = 1;
            }
            timelimit = 0;
            return(success = (rc == 1 && (wy >= 0)) && !asktimedout);
        } else if (cx == XXGOK) {
            int x;
            x = lookup(yesno,dfanswer,nyesno,NULL);
            if (x != 1) x = 2;
            rc = uq_ok(NULL, wp, 3, NULL, x);
            return(success = (rc == 1));
        }
    }
#endif /* KUI */
#endif /* OS2 */
#endif /* NOLOCAL */

    concb((char)escape);                /* Enter CBREAK mode */
    cmsavp(psave,PROMPTL);              /* Save old prompt */
    cmsetp(brstrip(wp));                 /* Make new prompt */

reprompt:
    if (cx == XXASKQ) {                 /* For ASKQ, */
        cmini(0);                       /* no-echo mode. */
        if (echochar)
          echostars = echochar;
    } else {                            /* For others, regular echoing. */
        cmini(ckxech);
        echostars = 0;
    }
    askflag = 1;
    wx = -1;                             /* This means to reparse. */
    cmflgs = 0;
    if (pflag)
      prompt(xxstring);                 /* Issue prompt. */

    asktimedout = 0;                    /* Handle timed responses. */
    timelimit = mytimer;
reparse:
    cmres();
    if (cx == XXGOK) {                  /* GETOK */
#ifdef CK_RECALL
        on_recall = 0;
#endif /* CK_RECALL */
        askflag = 0;
        /* GETOK uses keyword table */
        wx = cmkey(yesno,nyesno,"",dfanswer,xxstring);
        if (wx < 0) {                    /* Parse error */
            if (wx == -10) {
                char * ds;
                ds = dfanswer ? dfanswer : "No";
                if (!nomsg)
                  printf("?Timed out, assuming \"%s\"",ds);
                printf("\n");
                asktimedout = 1;
                wx = lookup(yesno,ds,nyesno,NULL);
                if (wx != 1) wx = 0;
                goto gokdone;
            } else if (wx == -3) {       /* No answer? */
                printf("Please respond Yes or No\n"); /* Make them answer */
                cmini(ckxech);
                goto reprompt;
            } else if (wx == -1) {
                goto reparse;
            } else if (wx == -4) {      /* End of input: no answer */
                printf("\n");
                wx = 0;
                goto gokdone;
            } else
              goto reprompt;
        }
        if ((wy = cmcfm()) == -4) {     /* End of input after the answer */
            goto gokdone;
        } else if (wy < 0)              /* Get confirmation */
          goto reparse;
  gokdone:
        askflag = 0;
        cmsetp(psave);                  /* Restore prompt */
#ifdef VMS
        if (cmdlvl > 0)                 /* In VMS and not at top level, */
          conres();                     /*  restore console again. */
#endif /* VMS */
        timelimit = 0;
        return(wx);                      /* Return success or failure */
    } else if (cx == XXGETC             /* GETC */
#ifdef OS2
               || cx == XXGETK          /* or GETKEYCODE */
#endif /* OS2 */
               ) {                      /* GETC */
        char tmp[16];
        conbin((char)escape);           /* Put keyboard in raw mode */
#ifndef NOSETKEY
#ifdef OS2
        if (cx == XXGETK) {             /* GETKEYCODE */
            extern int os2gks;
            int t;
            t = os2gks;                 /* Turn off kverb recognition */
            os2gks = 0;
            wx = congks(timelimit);      /* Read a key event, blocking */
            os2gks = t;                 /* Put back kverb recognition */
        } else                          /* GETC */
#endif /* OS2 */
#endif /* NOSETKEY */
        {
            wx = coninc(timelimit);      /* Read one character */
            debug(F101,"GETC coninc","",wx);
        }
        concb((char)escape);            /* Put keyboard back in cbreak mode */
        if (wx > -1) {
            if (xcmdsrc == 0)
              printf("\r\n");
#ifdef OS2
            if (cx == XXGETK) {         /* GETKEYCODE */
                sprintf(tmp,"%d",wx);    /* SAFE */
            } else {
#endif /* OS2 */
                tmp[0] = (char) (wx & 0xff);
                tmp[1] = NUL;
#ifdef OS2
            }
#endif /* OS2 */
            wy = addmac(vnp,tmp);        /* Add it to the macro table. */
            debug(F111,"getc/getk addmac",vnp,wy);
        } else wy = -1;
        cmsetp(psave);                  /* Restore old prompt. */
        if (wx < -1) {
            asktimedout = 1;
            if (!quiet && !nomsg)
              printf("?Timed out");
            printf("\n");
        }
        timelimit = 0;
        return(success = ((wy < 0 ? 0 : 1) && (asktimedout == 0)));
    } else {                            /* ASK or ASKQ */
#ifdef CK_RECALL
        on_recall = 0;                  /* Don't put response in recall buf */
#endif /* CK_RECALL */
        askflag = 1;                    /* ASK[Q] always goes to terminal */
        wy = cmdgquo();                  /* Get current quoting */
        cmdsquo(0);                     /* Turn off quoting */
        while (wx == -1) {               /* Prompt till they answer */
            wx = cmtxt("Please respond.",dfanswer,&ws,NULL);
            debug(F111,"ASK cmtxt",ws,wx);
            cmres();
        }
        cmdsquo(wy);                     /* Restore previous quoting */
        if (cx == XXASKQ)               /* ASKQ must echo CRLF here */
          printf("\r\n");
        if (wx == -10 && dfanswer) {     /* Don't fail on timeout if */
            ws = dfanswer;               /* a default was specified */
            asktimedout = 0;            /* and don't fail */
            wx = 0;
        }
        if (wx < 0) {                    /* If cmtxt parse error, */
            cmsetp(psave);              /* restore original prompt */
#ifdef VMS
            if (cmdlvl > 0)             /* In VMS and not at top level, */
              conres();                 /*  restore console again. */
#endif /* VMS */
            if (wx == -10) {             /* Timed out with no response */
                if (!nomsg)
                  printf("?Timed out");
                printf("\n");
                asktimedout = 1;
                if (dfanswer)           /* Supply default answer if any */
                  ws = dfanswer;
                success = wx = 0;        /* (was "x = -9;") */
            }
            timelimit = 0;
            return(wx);                  /* and return cmtxt's error code. */
        }
        if (!ws || *ws == NUL) {          /* If user typed a bare CR, */
            cmsetp(psave);              /* Restore old prompt, */
            delmac(vnp,0);              /* delete variable if it exists, */
#ifdef VMS
            if (cmdlvl > 0)             /* In VMS and not at top level, */
              conres();                 /*  restore console again. */
#endif /* VMS */
            timelimit = 0;
            return(success = 1);        /* and return. */
        }
        wy = addmac(vnp,ws);              /* Add it to the macro table. */
        debug(F111,"ask addmac",vnp,wy);
        cmsetp(psave);                  /* Restore old prompt. */
#ifdef VMS
        if (cmdlvl > 0)                 /* In VMS and not at top level, */
          conres();                     /*  restore console again. */
#endif /* VMS */
        timelimit = 0;
        return(success = (wy < 0 ? 0 : 1) && (asktimedout == 0));
    }
}
#endif /* NOSPL */

#ifndef NOSPL
int
#ifdef CK_ANSIC
doincr( int cx )                        /* INCREMENT, DECREMENT */
#else
doincr(cx) int cx;
#endif /* CK_ANSIC */
{
    char vnambuf[VNAML+1];              /* Buffer for variable names */
    int eval = 0;
    CK_OFF_T x;
    eval = (cx == XX_DECR || cx == XX_INCR);

    if ((wy = cmfld("Variable name","",&ws, eval ? xxstring : NULL)) < 0) {
        if (wy == -3) {
            printf("?Variable name required\n");
            return(-9);
        } else return(wy);
    }
    ckstrncpy(vnambuf,ws,VNAML);
    if ((wy = cmnumw("by amount","1",10,&x,xxstring)) < 0)
      return(wy);
    if ((wy = cmcfm()) < 0)
      return(wy);

    wz = (cx == XX_INCR || cx == XXINC) ? 1 : 0; /* Increment or decrement? */

    if (incvar(vnambuf,x,wz) < 0) {
        printf("?Variable %s not defined or not numeric\n",vnambuf);
        return(success = 0);
    }
    return(success = 1);
}

/* Used by doundef() */
static int
#ifdef CK_ANSIC
xxundef( char * s, int verbose, int simulate )
#else
xxundef(s,verbose,simulate) char * s; int verbose, simulate;
#endif /* CK_ANSIC */
{
    int rc = 0;
    if (!s) return(0);
    if (*s == CMDQ && *(s+1) == '%') {
        char c = *(s+2), * p = NULL;
        if (c >= '0' && c <= '9') {
            if (maclvl < 0)
              p = g_var[(unsigned char)c];
            else
              p = m_arg[maclvl][c - '0'];
        } else {
            if (isupper(c)) c += ('a'-'A');
            if (c >= 'a' && c <= 'z')
              p = g_var[(unsigned char)c];
        }
        if (!p) return(-1);
    }
    if (verbose)
      printf(" %s ",s);
    if (simulate) {
        printf("(SELECTED)\n");
    } else if ((wx = delmac(s,1)) > -1) { /* Full name required */
        rc = 1;
        if (verbose) printf("(OK)\n");
    } else if (verbose)
      printf("(FAILED)\n");
    return(rc);
}

/* Do the (_)DEFINE, (_)ASSIGN, and UNDEFINE commands */

#define UND_MAT 1
#define UND_VRB 2
#define UND_EXC 3
#define UND_SIM 3

static struct keytab undefswi[] = {
    { "/list",     UND_VRB, 0 },
#ifdef COMMENT
    { "/except",   UND_EXC, CM_ARG },
#endif /* COMMENT */
    { "/matching", UND_MAT, 0 },
    { "/simulate", UND_SIM, 0 },
    { "/verbose",  UND_VRB, CM_INV }
};
static int nundefswi = sizeof(undefswi) / sizeof(struct keytab);

#define UNDEFMAX 64
static char ** undeflist = NULL;
int
#ifdef CK_ANSIC
doundef( int cx )                       /* UNDEF, _UNDEF */
#else
doundef(cx) int cx;
#endif /* CK_ANSIC */
{
    int i, j, n, rc = 0, arraymsg = 0;
    int domatch = 0, verbose = 0, errors = 0, simulate = 0, flag = 0;
    char *vnp, vnbuf[4];
#ifdef COMMENT
    char *except = NULL;
#endif /* COMMENT */
    struct FDB sw, fl;
    int getval;
    char c;

    if (!undeflist) {                   /* Allocate list if necessary */
        undeflist = (char **)malloc(UNDEFMAX * sizeof(char *));
        if (!undeflist) {
            printf("?Memory allocation failure\n");
            return(-9);
        }
        for (i = 0; i < UNDEFMAX; i++)
          undeflist[i] = NULL;
    }
    cmfdbi(&sw,                         /* First FDB - command switches */
           _CMKEY,                      /* fcode */
           "Variable name or switch",
           "",                          /* default */
           "",                          /* addtl string data */
           nundefswi,                   /* addtl numeric data 1: tbl size */
           4,                           /* addtl numeric data 2: 4 = cmswi */
           xxstring,                    /* Processing function */
           undefswi,                    /* Keyword table */
           &fl                          /* Pointer to next FDB */
           );
    cmfdbi(&fl,                         /* Anything that doesn't match */
           _CMFLD,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           (cx == XXUNDEF) ? NULL : xxstring,
           NULL,
           NULL
           );
    while (1) {                         /* Parse 0 or more switches */
        wx = cmfdb(&sw);                 /* Parse something */
        if (wx < 0)
          return(wx);
        if (cmresult.fcode != _CMKEY)   /* Break out if not a switch */
          break;
        c = (char)cmgbrk();
        if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
            printf("?This switch does not take an argument\n");
            return(-9);
        }
        switch (cmresult.nresult) {
          case UND_MAT: domatch  = 1; break;
          case UND_SIM: simulate = 1; /* Fall through */
          case UND_VRB: verbose  = 1; break;

#ifdef COMMENT
          case UND_EXC:
            if (!getval) break;
            if ((wx = cmfld("Pattern","",&ws,xxstring)) < 0) {
                if (wx == -3) {
                    printf("?Pattern required\n");
                    wx = -9;
                }
                goto xgetx;
            }
            makestr(&except,cmresult.sresult);
            break;
#endif /* COMMENT */

          default:
            return(-2);
        }
    }
    n = 0;
    makestr(&(undeflist[n++]),cmresult.sresult);
    for (i = 1; i < UNDEFMAX; i++) {
        wx = cmfld("Macro or variable name","",&ws,
                  ((cx == XXUNDEF) ? NULL : xxstring)
                  );
        if (wx == -3) {
            if ((wy = cmcfm()) < 0)
              return(wy);
            break;
        } else if (wy < 0) {
            return(wy);
        }
        makestr(&(undeflist[n++]),ws);
    }
    /* Now we have a list of n variables or patterns to undefine */

    for (i = 0; i < n; i++) {
        flag = 0;
        if (!(vnp = undeflist[i]))
          continue;
        if (vnp[0] == CMDQ && (vnp[1] == '%' || vnp[1] == '&')) {
            flag++;
            vnp++;
        }
        if (!domatch) {                 /* Pattern match not requested */
            if (flag) {
                if ((wy = parsevar(vnp,&wx,&wz)) < 0) {
                    vnp--;
                    if (verbose) printf(" %s...error\n",vnp);
                    continue;
                }
                vnp--;
            }
            wx = xxundef(vnp,verbose,simulate);
            if (wx > -1) {
                if (!wx && !simulate) errors++;
                rc += wx;
            }
            continue;
        }
        /* Pattern match requested */

        if (!flag) {                    /* It's a macro */
            for (j = 0; j < nmac; j++) {
                if (ckmatch(vnp,mactab[j].kwd,0,1)) {
                    wx = xxundef(mactab[j].kwd,verbose,simulate);
                    if (wx > -1) {
                        rc += wx;
                        if (!wx) errors++;
                    }
                    if (!simulate)
                      j--;              /* Because mactab shifted up */
                }
            }
        } else if (vnp[0] == '%') {     /* It's a \%x variable */
            vnbuf[0] = CMDQ;
            vnbuf[1] = '%';
            vnbuf[3] = NUL;
            for (j = '0'; j <= 'z'; j++) { /* 0..9 a..z */
                vnbuf[2] = (char)j;
                if (ckmatch(vnp,&vnbuf[1],0,1)) {
                    wx = xxundef(vnbuf,verbose,simulate);
                    if (wx > -1) {
                        if (!wx) errors++;
                        rc += wx;
                    }
                }
                if (j == '9') j = (int)'a' - 1; /* 9 -> a */
            }
        } else if (vnp[0] == '&') {
            if (!arraymsg && !quiet) {
                printf("?UNDEFINE /MATCH can't be used with arrays.\n");
                printf("(Type HELP ARRAY to see other methods.)\n");
            }
            arraymsg++;
            errors++;
        }
    }
    if (verbose)
      printf("undefined: %d, errors: %d\n",rc,errors);

    for (i = 0; i < UNDEFMAX; i++) {    /* Check them all */
        if (undeflist[i]) {             /* in case we were interrupted */
            free(undeflist[i]);         /* previously... */
            undeflist[i] = NULL;
        }
    }
    return(success = (errors == 0) ? 1 : 0);
}

int
#ifdef CK_ANSIC
dodef( int cx )
#else
dodef(cx) int cx;
#endif /* CK_ANSIC */
{
    extern int xxdot;
    extern char ppvnambuf[];
    int doeval = 0;
    char vnambuf[VNAML+1];              /* Buffer for variable names */
    char *vnp;                          /* Pointer to same */
    int k, mydot;
    mydot = xxdot;                      /* Copy */
    xxdot = 0;                          /* and reset */
/*
  In case we got here from a command that begins like ".\%a", cmkey() has
  already evaluated \%a, but we don't want that, so we retrieve the variable
  name from a special pre-evaluation buffer in the command module, and we
  undo the "unget word" that would be done because of the token, because if
  the variable was defined, it will unget its value rather than its name.
*/
    ws = NULL;

    if (mydot && ppvnambuf[0] == '.' && ppvnambuf[1]) {
        ws = ppvnambuf+1;
        unungw();
    }
    if (!ws) {
        if (cx == XXDFX || cx == XXASX)
          /* Evaluate variable name */
          wy = cmfld("Macro or variable name","",&ws,xxstring);
        else
          /* Don't evaluate the variable name */
          wy = cmfld("Macro or variable name","",&ws,NULL);
        if (wy < 0) {
            if (wy == -3) {
                printf("?Variable name required\n");
                return(-9);
            } else return(wy);
        }
    }
    k = (int)strlen(ws);
    if (k > VNAML) {
        printf("?Name too long: \"%s\"\n",ws);
        return(-9);
    }
    ckstrncpy(vnambuf,ws,VNAML);
    vnambuf[VNAML] = NUL;
    vnp = vnambuf;
    if (vnambuf[0] == CMDQ && (vnambuf[1] == '%' || vnambuf[1] == '&')) vnp++;
    if (*vnp == '%' || *vnp == '&') {
        if ((wy = parsevar(vnp,&wx,&wz)) < 0) return(wy);
#ifdef COMMENT
        if (cx == XXUNDEF) {            /* Undefine */
            if ((wy = cmtxt("Text to be ignored","",&ws,NULL)) < 0) return(wy);
            delmac(vnp,0);
            return(success = 1);
        }
#endif /* COMMENT */
        debug(F101,"dodef parsevar x","",wx);
        if (mydot) {
            if ((doeval = cmkey(asgtab,nasgtab,"operator","=",NULL)) < 0)
              return(doeval);
            if (doeval > 0)             /* Type of assignment */
              cx = XXASS;
        }
        if (wy == 1) {                   /* Simple variable */
            if ((wy = cmtxt("Definition of variable","",&ws,NULL)) < 0)
              return(wy);
            ws = brstrip(ws);
            debug(F110,"xxdef var name",vnp,0);
            debug(F110,"xxdef var def",ws,0);
        } else if (wy == 2) {            /* Array element */
            if ((wy = arraynam(vnp,&wx,&wz)) < 0) return(wy);
            if (wx == 96) {
                printf("?Argument vector array is read-only\n");
                return(-9);
            }
            if (chkarray(wx,wz) < 0) return(-2);
            if ((wy = cmtxt("Definition of array element","",&ws,NULL)) < 0)
              return(wy);
            debug(F110,"xxdef array ref",vnp,0);
            debug(F110,"xxdef array def",ws,0);
        }
    } else {                            /* Macro */
#ifdef COMMENT
        if (cx == XXUNDEF) {            /* Undefine */
            if ((wy = cmtxt("Text to be ignored","",&ws,NULL)) < 0) return(wy);
            delmac(vnp,0);
            return(success = 1);
        }
#endif /* COMMENT */
        if (mydot) {
            if ((doeval = cmkey(asgtab,nasgtab,"operator","=",NULL)) < 0)
              return(doeval);
            if (doeval > 0)
              cx = XXASS;
        }
        if ((wy = cmtxt("Definition of macro","",&ws,NULL)) < 0) return(wy);
#ifdef DEBUG
        if (deblog) {
            debug(F110,"xxdef macro name",vnp,0);
            debug(F010,"xxdef macro def",ws,0);
        }
#endif /* DEBUG */
        ws = brstrip(ws);
    }
    if (*ws == NUL) {                    /* No arg given, undefine */
        delmac(vnp,1);                  /* silently... */
        return(success = 1);            /* even if it doesn't exist... */
    }
    /* Defining a new macro or variable */

    if (cx == XXASS || cx == XXASX) {   /* ASSIGN rather than DEFINE? */
        int t;
        t = LINBUFSIZ-1;
        lp = line;                      /* If so, expand its value now */
        zzstring(ws,&lp,&t);            /* Cut at t characters if longer */
        ws = line;
    }
    if (doeval == 2) {                  /* Arithmetic evaluation wanted too? */
        ckstrncpy(line,evala(ws),LINBUFSIZ);
        line[LINBUFSIZ] = NUL;
    }
    /* debug(F111,"calling addmac",s,(int)strlen(s)); */

    wy = addmac(vnp,ws);                  /* Add it to the appropriate table */
    if (wy < 0) {
        printf("?%s failed\n",(cx == XXASS || cx == XXASX) ?
               "ASSIGN" : "DEFINE");
        return(success = 0);
    } else if (cx == XXASX || cx == XXDFX) /* For _ASG or _DEF, */
      return(1);                           /* don't change success variable */
    else
      return(success = 1);
}
#endif /* NOSPL */


#ifndef NODIAL
/*
   L U D I A L  --  Lookup up dialing directory entry.

   Call with string to look up and file descriptor of open dialing directory
   file.  On success, returns number of matches found, with numbers stored
   in an array accessible via getdnum().
*/
static char *dn_p[MAXDNUMS + 1];        /* Dial Number pointers */
static char *dn_p2[MAXDNUMS + 1];       /* Converted dial number pointers */
static int dn_x[MAXDNUMS + 1];          /* Type of call */
static int dncount = 0;
char * d_name = NULL;                   /* Dial name pointer */

char *                                  /* Get dial directory entry name */
#ifdef CK_ANSIC
getdname( void )
#else
getdname()
#endif /* CK_ANSIC */
{
    return(d_name ? d_name : "");
}

char *
#ifdef CK_ANSIC
getdnum( int n )                /* Get dial number n from directory */
#else
getdnum(n) int n;
#endif /* CK_ANSIC */
{
    if (n < 0 || n > dncount || n > MAXDNUMS)
      return("");
    else
      return(dn_p[n]);
}

char *                  /* Check area code for spurious leading digit */
#ifdef CK_ANSIC
chk_ac( int i, char buf[] )
#else
chk_ac(i,buf) int i; char buf[];
#endif /* CK_ANSIC */
{
    char *p;
    if (!buf)
      return("");
    p = (char *) buf;                   /* Country we are calling: */
    if (i ==  44 ||                     /* UK */
        i ==  49 ||                     /* Germany */
        i ==  39 ||                     /* Italy */
        i ==  31 ||                     /* Netherlands */
        i == 351 ||                     /* Portugal */
        i ==  55 ||                     /* Brazil */
        i == 972 ||                     /* Israel */
        i ==  41 ||                     /* Switzerland */
        i ==  43 ||                     /* Austria */
        i ==  42 ||                     /* Czech Republic */
        i ==  36 ||                     /* Hungary */
        i ==  30 ||                     /* Greece */
        i == 352 ||                     /* Luxembourg */
        i ==  48 ||                     /* Poland */
        i ==  27 ||                     /* South Africa */
        i ==  33 ||                     /* France (as of 1997) */
        i ==  358                       /* Finland (ditto) */
        ) {
        if (buf[0] == '0')
          p++;
    }
    return(p);
}

/* Call Is Long Distance -- Expand this to cover 10-digit local dialing etc */
/*
   src  = area code of caller
   dest = area code of callee
   Returns:
     0 if call is local
     1 if call is long distance
     2 if call is local but area code must be dialed anyway
*/
static int
#ifdef CK_ANSIC
callisld( char * src, char * dest )
#else
callisld(src, dest) char * src, * dest;
#endif /* CK_ANSIC */
{
    int i;
    if (dialfld)                        /* Force long distance? */
      return(1);
    if (!strcmp(src,dest)) {            /* Area codes are the same */
        for (i = 0; i < nlocalac; i++)  /* Is AC in the lc-area-codes list? */
          if (!strcmp(src,diallcac[i]))
            return(2);                  /* Yes so must be dialed */
        return(0);                      /* No so don't dial it. */
    }
    for (i = 0; i < nlocalac; i++)      /* ACs not the same so look in list */
      if (!strcmp(dest,diallcac[i]))    /* Match */
        return(2);                      /* So local call with area code */
    return(1);                          /* Not local so long-distance */
}

char pdsfx[64] = { NUL, NUL };

#ifndef NOSPL
static char *
#ifdef CK_ANSIC
xdial( char *s )                      /* Run dial string thru macro */
#else
xdial(s) char *s;
#endif /* CK_ANSIC */
{
    int x, m;
    char * s2;
    s2 = NULL;
    makestr(&s2,s);                     /* Copy the argument */
    if (!dialmac)                       /* Dial macro name given? */
      return(NULL);
    if ((x = mxlook(mactab,dialmac,nmac)) < 0) /* Is the macro defined? */
      return(NULL);
    m = maclvl;
    x = dodo(x,s2,0);                   /* Set up the macro */
    if (s2) free(s2);
    if (x > 0) {
        while (maclvl > m)              /* Execute the parser */
          parser(1);
        return(mrval[maclvl+1]);        /* Return the result */
    }
    return(NULL);
}
#endif /* NOSPL */

static int
#ifdef CK_ANSIC
dncvt(int k, int cx, int prefix, int suffix) /* Dial Number Convert */
#else
dncvt(k,cx, prefix, suffix) int k, cx, prefix, suffix;
#endif /* CK_ANSIC */
{
    int i, j, n, what9;                  /* cx is top-level command index */
    char *ss;                           /* prefix - add prefixes? */
    char *p, *p2, *pxo;                 /* suffix - add suffixes? */
    char *lac;
    char *npr;
    char *sfx;
    /* char *psfx; */
    char ccbuf[128];
    int cc;
    char acbuf[24];
    char *acptr;
    char outbuf[256];
/*
  First pass for strict (punctuation-based) interpretation.
  If it fails, we try the looser (length-based) one.
*/
    dialtype = -1;
    what9 = 0;                           /* Type of call */
    ws = dn_p[k];                        /* Number to be converted. */
    debug(F111,"dncvt",ws,k);
    if (dn_p2[k]) {
        free(dn_p2[k]);
        dn_p2[k] = NULL;
    }
    if (!ws) {
        printf("Error - No phone number to convert\n");
        return(-1);
    }
    if ((int)strlen(ws) > 200) {
        ckstrncpy(outbuf,ws,40);
        printf("?Too long: \"%s...\"\n",outbuf);
        return(-1);
    }
    npr = (prefix && dialnpr) ? dialnpr : "";
    sfx = (suffix && dialsfx) ? dialsfx : "";
    /* if (partial) psfx = dialsfx ? dialsfx : ""; */
    pxo = (prefix && dialpxo) ? dialpxo : "";
    lac = diallac ? diallac : "";       /* Local area code */

    outbuf[0] = NUL;                    /* Initialize conversion buffer */
    ss = ws;                             /* Remember original string */

    if (*ws != '+') {                    /* Literal number */
        dn_x[k] = DN_UNK;               /* Sort key is "unknown". */
        ckmakmsg(outbuf,256,            /* Sandwich it between */
                 pxo,npr,ws,sfx          /* DIAL PREFIX and SUFFIX */
                );
#ifdef CK_TAPI
        if (tttapi &&                   /* TAPI does its own conversions */
            !tapipass &&                /* if not in passthru mode */
            tapiconv == CK_AUTO ||      /* and TAPI conversions are AUTO */
            tapiconv == CK_ON           /* OR if TAPI conversions are ON */
            ) {
            char * p = NULL;
            dialtype = -2;
            if (!cktapiConvertPhoneNumber(dn_p[k], &p))
              return(-1);
            makestr(&dn_p2[k], p);
            if (p) free(p);
            return(0);
        } else
#endif /* CK_TAPI */
          makestr(&dn_p2[k], outbuf);   /* Not TAPI */
        dialtype = what9;
        return(0);                      /* Done. */
    }
    i = 0;                              /* Portable number */
    ws++;                                /* Tiptoe past the plus sign */
    ccbuf[0] = NUL;                     /* Do country code first */

    if (!diallcc) {                     /* Do we know our own? */
        if (cx != XXLOOK)
          printf("Error - prior SET DIAL COUNTRY-CODE command required\n");
        return(-1);
    }

    /* Parse the number */

    while (1) {                         /* Get the country code */
        while (*ws == HT || *ws == SP)
          ws++;
        if (!*ws)                        /* Not in standard format */
          break;
        if (*ws == '(') {                /* Beginning of area code  */
            ws++;                        /* Skip past parenthesis   */
            ccbuf[i] = NUL;             /* End of country code */
            if (!*ws) {                  /* Check for end of string */
                printf("Error - phone number ends prematurely: \"%s\"\n",ss);
                return(-1);
            }
            break;
        } else {                        /* Collect country code */
            if (isdigit(*ws))
              ccbuf[i++] = *ws;          /* copy this character */
            ws++;
            if (!*ws || i >= (int)sizeof(ccbuf) - 1) /* Leave room for NUL */
              break;
        }
    }
    ccbuf[i] = NUL;
    cc = atoi(ccbuf);                   /* Numeric version of country code */

    i = 0;                              /* Now get area code */
    acbuf[0] = NUL;                     /* Initialize area-code buffer */
    acptr = acbuf;                      /* and pointer. */
    while (1) {
        while (*ws == HT || *ws == SP)    /* Ignore whitespace */
          ws++;
        if (!*ws)                        /* String finished */
          break;
        if (*ws == ')') {                /* End of area code  */
            ws++;                        /* Skip past parenthesis   */
            acbuf[i] = NUL;             /* Terminate area-code buffer */
            break;
        } else {                        /* Part of area code */
            if (isdigit(*ws))            /* If it's a digit, */
              acbuf[i++] = *ws;          /* copy this character */
            ws++;                        /* Point to next */
            if (!*ws || i >= (int)sizeof(acbuf) - 1) /* Leave room for NUL */
              break;
        }
    }
    acbuf[i] = NUL;

/*
   Here we strip any leading 0 for countries that we know have
   0 as a long-distance prefix and do not have any area codes that
   start with 0 (formerly also ditto for "9" in Finland...)
*/
    i = atoi(ccbuf);
    acptr = chk_ac(i,acbuf);

    while (*ws == HT || *ws == SP)        /* Skip whitespace */
      ws++;

/* printf("S=[%s], ACPTR=[%s]\n",s,acptr); */

    if (*ws && *acptr) {                 /* Area code was delimited */

        while (*ws == '-' || *ws == '.') /* Skip past punctuation */
          ws++;
        if (!*ws) ws--;                   /* But not to end of string */

        if (strcmp(diallcc,ccbuf)) {    /* Out of country? */
            if (!dialixp) {             /* Need intl-prefix */
                if (cx != XXLOOK)
                  printf("Error - No international dialing prefix defined\n");
                return(-1);
            }
            what9 = dn_x[k] = DN_INTL;
            p  = (prefix && dialixp) ? dialixp : ""; /* Intl-prefix */
            p2 = (suffix && dialixs) ? dialixs : ""; /* Intl-suffix */

            /* Form the final phone number */
#ifdef COMMENT
            sprintf(pdsfx,"%s%s",p2,sfx); /* UNSAFE */
            sprintf(outbuf,
                    "%s%s%s%s%s%s%s%s",
                    pxo,npr,p,ccbuf,acptr,ws,p2,sfx
                    );
#else
            ckmakmsg(pdsfx,64,p2,sfx,NULL,NULL);
            ckmakxmsg(outbuf,256,pxo,npr,p,ccbuf,acptr,ws,p2,sfx,
                      NULL,NULL,NULL,NULL);
#endif /* COMMENT */

        } else if ((wx = callisld(lac,acptr)) >= 1) { /* In-country LD */
            if (!diallac && cx != XXLOOK) { /* Don't know my own area code */
                if (cc == 1)
                  printf("WARNING - Prior SET DIAL AREA-CODE needed\n");
            }
            if (wx == 2) {               /* Local call with area code */
                what9 = dn_x[k] = DN_LOCAL;      /* Local-call */
                p  = (prefix && diallcp) ? diallcp : ""; /* local-prefix */
                p2 = (suffix && diallcs) ? diallcs : ""; /* local-suffix */
            } else {
                what9 = dn_x[k] = DN_LONG;       /* Long-distance */
                for (i = 0; i < ntollfree; i++) { /* But toll-free too? */
                    if (!strcmp(acptr,dialtfc[i])) {
                        what9 = dn_x[k] = DN_FREE;
                        break;
                    }
                }
                if (what9 == DN_FREE) {  /* Toll-free call */
                    p = (prefix && dialtfp) ? dialtfp :
                        ((prefix && dialldp) ? dialldp : "");
                    p2 = "";            /* no suffix */
                } else {                        /* normal long distance */
                    p  = (prefix && dialldp) ? dialldp : ""; /* ld-prefix */
                    p2 = (suffix && diallds) ? diallds : ""; /* ld-suffix */
                }
            }
            /* Form the number to be dialed */
#ifdef COMMENT
            sprintf(outbuf,"%s%s%s%s%s%s%s",
                    pxo,npr,p,acptr,ws,p2,sfx
                    );
            sprintf(pdsfx,"%s%s",p2,sfx);
#else
            ckmakxmsg(outbuf,256,
                      pxo,npr,p,acptr,ws,p2,sfx,
                      NULL,NULL,NULL,NULL,NULL);
            ckmakmsg(pdsfx,64,p2,sfx,NULL,NULL);
#endif /* COMMENT */
        } else {                        /* Same country, same area code */
            what9 = dn_x[k] = DN_LOCAL;  /* So it's a local call. */
            if (!prefix || !(dialpxo || ndialpxx)) { /* Not dialing from PBX */
                p  = (prefix && diallcp) ? diallcp : ""; /* local-prefix */
                p2 = (suffix && diallcs) ? diallcs : ""; /* local-suffix */
#ifdef COMMENT
                if (wx == 2)
                  sprintf(outbuf,"%s%s%s%s%s%s",npr,p,acptr,ws,p2,sfx);
                else
                  sprintf(outbuf,"%s%s%s%s%s",npr,p,ws,p2,sfx);
                sprintf(pdsfx,"%s%s",p2,sfx);
#else
                if (wx == 2)
                  ckmakxmsg(outbuf,256,
                            npr,p,acptr,ws,p2,sfx,
                            NULL,NULL,NULL,NULL,NULL,NULL);
                else
                  ckmakxmsg(outbuf,256,
                            npr,p,ws,p2,sfx,
                            NULL,NULL,NULL,NULL,NULL,NULL,NULL);
                ckmakmsg(pdsfx,64,p2,sfx,NULL,NULL);
#endif /* COMMENT */

            } else {                    /* Dialing from a PBX and not TAPI */
                if (ndialpxx) {         /* Is it internal? */
#ifdef COMMENT
                    i = (int) strlen(dialpxx);
                    j = (int) strlen(ws);
                    wx = -1;
                    if (j > i)
                      wx = ckstrcmp(dialpxx,ws,i,0);
#else
                    int kx;
                    wx = -1;
                    j = (int) strlen(ws);
                    for (kx = 0; kx < ndialpxx; kx++) {
                        i = (int) strlen(dialpxx[kx]);
                        if (j > i)
                          if (!(wx = ckstrcmp(dialpxx[kx],ws,i,0)))
                            break;
                    }
#endif /* COMMENT */
                    if (!wx) {
                        char * icp, buf[33];
                        makestr(&matchpxx,dialpxx[kx]);
                        debug(F111,"dncvt matchpxx",matchpxx,kx);
                        what9 = dn_x[k] = DN_INTERN;   /* Internal call. */
                        ws += i;
                        /* Internal-call prefix */
                        icp = dialpxi;
#ifndef NOSPL
                        if (icp) {
                            if (*icp == '\\') {
                                char c, *bp;
                                int n9;
                                c = *(icp+1);
                                if (isupper(c)) c = (char)tolower(c);
                                if (c == 'v' || c == 'f') {
                                    n9 = 32;
                                    bp = buf;
                                    zzstring(icp,&bp,&n9);
                                    icp = buf;
                                }
                            }
                        }
#endif /* NOSPL */
                        p = (prefix && icp) ? icp : "";
#ifdef COMMENT
                        sprintf(outbuf,"%s%s%s%s",npr,p,ws,sfx);
#else
                        ckmakmsg(outbuf,256,npr,p,ws,sfx);
#endif /* COMMENT */
                    } else {            /* External local call */
                        /* local-prefix */
                        p  = (prefix && diallcp) ? diallcp : "";
                        /* local-suffix */
                        p2 = (prefix && diallcs) ? diallcs : "";
#ifdef COMMENT
                        if (wx == 2)
                          sprintf(outbuf,"%s%s%s%s%s%s%s",
                                  dialpxo ? dialpxo : "",
                                  npr,p,acptr,ws,p2,sfx);
                        else
                          sprintf(outbuf,
                                  "%s%s%s%s%s%s",
                                  dialpxo ? dialpxo : "",
                                  npr,p,ws,p2,sfx
                                  );
#else
                        if (wx == 2)
                          ckmakxmsg(outbuf, 256,
                                   dialpxo ? dialpxo : "",
                                   npr,p,acptr,ws,p2,sfx,
                                   NULL,NULL,NULL,NULL,NULL);
                        else
                          ckmakxmsg(outbuf, 256,
                                    dialpxo ? dialpxo : "",
                                    npr,p,ws,p2,sfx,
                                    NULL,NULL,NULL,NULL,NULL,NULL);
#endif /* COMMENT */
                    }
                }
            }
        }

    } else {                            /* Area code was not delimited */

        char xbuf[256];                 /* Comparison based only on length */
        char ybuf[256];
        int x, j9;

        ws = ss;

        for (i = 0; i < 255; i++) {
            if (!*ws) break;
            while (!isdigit(*ws)) {      /* Pay attention only to digits */
                ws++;
                if (!*ws) break;
            }
            xbuf[i] = *ws++;
        }
        xbuf[i] = NUL;

        x = 1;                          /* Assume LD */
        n = 0;
        if (!dialfld) {                 /* If LD not forced */
            for (j9 = 0; j9 < nlocalac; j9++) { /* check local AC list? */
                ckmakmsg(ybuf,256,diallcc,diallcac[j9],NULL,NULL);
                n = (int) strlen(ybuf);
                if (n > 0 && !ckstrcmp(xbuf,ybuf,n,0)) {
                    x = 2;
                    break;
                }
            }
            if (x == 1) {               /* Or exact match with local CC+AC? */
                ckmakmsg(ybuf,256,diallcc,lac,NULL,NULL);
                n = (int) strlen(ybuf);
                if (n > 0 && !ckstrcmp(xbuf,ybuf,n,0))
                  x = 0;
            }
        }
        if (x == 0 || x == 2) {         /* Local call */
            int xx = -1, kx = 0;         /* Begin 1 Dec 2001... */
            /* Account for PBX internal calls */
            if (ndialpxx) {
                j9 = (int) strlen(ybuf);
                for (kx = 0; kx < ndialpxx; kx++) {
                    i = (int) strlen(dialpxx[kx]);
                    if (j9 >= i)
                      if (!(xx = ckstrcmp(dialpxx[kx],&xbuf[j9],i,0)))
                        break;
                }
            }
            if (!xx) {
                char * icp, buf[33];
                makestr(&matchpxx,dialpxx[kx]);
                debug(F111,"dncvt matchpxx",matchpxx,kx);
                what9 = dn_x[k] = DN_INTERN; /* Internal call. */
                ws = xbuf + j9 + i;
                icp = dialpxi;          /* Internal-call prefix */
#ifndef NOSPL
                if (icp) {
                    if (*icp == '\\') {
                        char c, *bp;
                        int n9;
                        c = *(icp+1);
                        if (isupper(c)) c = (char)tolower(c);
                        if (c == 'v' || c == 'f') {
                            n9 = 32;
                            bp = buf;
                            zzstring(icp,&bp,&n9);
                            icp = buf;
                        }
                    }
                }
#endif /* NOSPL */
                p = (prefix && icp) ? icp : "";
                ckmakmsg(outbuf,256,npr,p,ws,sfx);
                /* End 1 Dec 2001... */

            } else {                    /* Not PBX internal */

                dn_x[k] = DN_LOCAL;
                p = (prefix && diallcp) ? diallcp : "";
                p2 = (suffix && diallcs) ? diallcs : "";
                ws = (char *) (xbuf + ((x == 0) ? n : (int)strlen(diallcc)));
                ckmakxmsg(outbuf,256,
                          pxo,npr,p,ws,p2,sfx,
                          NULL,NULL,NULL,NULL,NULL,NULL);
                ckmakmsg(pdsfx,64,p2,sfx,NULL,NULL);
            }
        } else {                        /* Not local */
            n = ckstrncpy(ybuf,diallcc,256);
            if (n > 0 && !ckstrcmp(xbuf,ybuf,n,0)) { /* Long distance */
                dn_x[k] = DN_LONG;
                p = (prefix && dialldp) ? dialldp : "";
                p2 = (suffix && diallds) ? diallds : "";
                ws = xbuf + n;
                while (*ws == '-' || *ws == '.')
                  ws++;
#ifdef COMMENT
                sprintf(outbuf,"%s%s%s%s%s%s",pxo,npr,p,ws,p2,sfx);
                sprintf(pdsfx,"%s%s",p2,sfx);
#else
                ckmakxmsg(outbuf,256,
                          pxo,npr,p,ws,p2,sfx,
                         NULL,NULL,NULL,NULL,NULL,NULL);
                ckmakmsg(pdsfx,64,p2,sfx,NULL,NULL);
#endif /* COMMENT */
            } else {
                dn_x[k] = DN_INTL;      /* International */
                if (!dialixp) {
                    if (cx != XXLOOK) {
                        printf(
                          "Error - No international dialing prefix defined\n"
                               );
                        return(-1);
                    }
                }
                p = (prefix && dialixp) ? dialixp : "";
                p2 = (suffix && dialixs) ? dialixs : "";
#ifdef COMMENT
                sprintf(outbuf,"%s%s%s%s%s%s",pxo,npr,p,xbuf,p2,sfx);
                sprintf(pdsfx,"%s%s",p2,sfx);
#else
                ckmakxmsg(outbuf,256,
                          pxo,npr,p,xbuf,p2,sfx,
                          NULL,NULL,NULL,NULL,NULL,NULL);
                ckmakmsg(pdsfx,64,p2,sfx,NULL,NULL);
#endif /* COMMENT */
            }
        }
    }
#ifdef CK_TAPI
    if (tttapi &&                       /* TAPI performs the conversions */
        !tapipass &&
        tapiconv == CK_AUTO ||
        tapiconv == CK_ON
        ) {
        p = NULL;
        dialtype = -2;
        if (!cktapiConvertPhoneNumber(dn_p[k],&p))
          return(-1);
        makestr(&dn_p2[k], p);
        if (p) free(p);
        return(0);
    } else {
#endif /* CK_TAPI */
        makestr(&dn_p2[k], outbuf);
#ifdef CK_TAPI
    }
#endif /* CK_TAPI */
    dialtype = what9;
    return(0);
}

static int
#ifdef CK_ANSIC
ddcvt( char * s, FILE * f, int n )      /* Dial Directory Convert */
#else
ddcvt(s, f, n) char * s; FILE * f; int n;
#endif /* CK_ANSIC */
{
    char linebuf[1024], *s2;            /* Buffers and pointers */
#ifdef VMS
    char * temp = NULL;
#endif /* VMS */
    char *info[8];                      /* Pointers to words from entry */
    FILE * f2 = NULL;
    int x, rc;
    rc = -1;

    debug(F110,"ddcvt file",s,0);

    if (!f)                             /* No file */
      return(-1);
    fclose(f);                          /* ddcvt() opens it again */
    f = NULL;
    if (!s || !*s)                      /* No filename */
      return(-1);
    znewn(s,&s2);                       /* s2 = address of static buffer */
    debug(F110,"ddcvt newname",s2,0);

#ifdef VMS
    /* In VMS, znewn() returns the same file name with a new version number */
    makestr(&temp,s);                   /* Swap - otherwise the new */
    s = s2;                             /* version has the older version */
    s2 = temp;                          /* number... */
    debug(F110,"ddcvt after swap s",s,0);
    debug(F110,"ddcvt after swap s2",s2,0);
    makestr(&(dialdir[n]),s);           /* New file gets new version number */
    debug(F110,"ddcvt after makestr s2",s2,0);
    debug(F111,"ddcvt dialdir[n]",dialdir[n],n);
#else
    if (zrename(s,s2) < 0) {            /* Not VMS - rename old file */
        perror(s2);                     /* to new (weird) name. */
        goto ddexit;
    }
#endif /* VMS */
    debug(F110,"ddcvt s2 (old)",s2,0);
    if ((f = fopen(s2,"r")) == NULL) {  /* Reopen old file with weird name */
        debug(F110,"ddcvt s2 open error",ck_errstr(),0);
        dirline = 0;                    /* (or in VMS, old version) */
        perror(s2);
        goto ddexit;
    }
    debug(F110,"ddcvt fopen(s2) OK",s2,0);

    debug(F110,"ddcvt s (new)",s,0);
    if ((f2 = fopen(s,"w")) == NULL) {  /* Create new file with old name */
        debug(F110,"ddcvt s open error",ck_errstr(),0);
        perror(s);                      /* (or in VMS, new version) */
        goto ddexit;
    }
    debug(F110,"ddcvt fopen(s) OK",s,0);

    printf("\nSaving old directory as %s.\nConverting %s...",s2,s);
    fprintf(f2,"; %s - Kermit dialing directory\n", s);
    fprintf(f2,"%-16s %-20s ; %5s %-6s ; %s\n",
               "; Name","Number","Speed","Parity","Comment"
               );

    while (1) {
        linebuf[0] = NUL;               /* Read a line */
        if (fgets(linebuf,1023,f) == NULL)
          break;
        debug(F110,"ddcvt linebuf",linebuf,0);
        if (!linebuf[0]) {              /* Empty line */
            fprintf(f2,"\n");
            continue;
        }
        x = (int) strlen(linebuf);      /* Strip line terminator, */
        while (x-- > 0) {               /* if any. */
            if (linebuf[x] <= SP)
              linebuf[x] = NUL;
            else
              break;
        }
        xwords(linebuf,5,info,1);       /* Parse it the old way */
        for (x = 1; x < 6; x++)
          if (!info[x]) info[x] = "";
        fprintf(f2,"%-16s %-20s ; %5s %-6s %s\n",
               info[1],info[2],info[3],info[4],info[5]
               );
    }
    printf(" OK\n\n");
    rc = 0;                             /* Success */
  ddexit:
    if (f) fclose(f);
    if (f2) fclose(f2);
#ifdef VMS
    if (temp) free(temp);
#endif /* VMS */
    return(rc);
}

int                                     /* s = name to look up   */
#ifdef CK_ANSIC                         /* cx = index of command */
ludial(char *s, int cx)                 /* (DIAL, LOOKUP, etc)   */
#else
ludial(s, cx) char *s; int cx;
#endif /* CK_ANSIC */
/* ludial */ {

    int dd, n1, n2, n3, j, t;        /* Workers */
    int olddir, newdir, oldentry, newentry;
    int pass = 0;
    int oldflg = 0;
    int ambiguous = 0;                  /* Flag for lookup was ambiguous */
    char *info[7];                      /* Pointers to words from entry */
    char *pp;                           /* Pointer to element of array */
    FILE * f;
    char *dline;                         /* File input buffer */

/* #define LUDEBUG */

#ifdef LUDEBUG
int zz = 1;
#endif /* LUDEBUG */

    if (!s || ndialdir < 1)             /* Validate arguments */
      return(-1);

    if ((n1 = (int) strlen(s)) < 1)     /* Length of string to look up */
      return(-1);

    if (!(dline = malloc(1024)))         /* Allocate input buffer */
      return(-1);

#ifdef LUDEBUG
if (zz) printf("LUDIAL 1 s[%s], n1=%d\n",s,n1);
#endif /* LUDEBUG */

    pass = 0;
  lu_again:
    f = NULL;                           /* Dial directory file descriptor */
    t = dncount = 0;                    /* Dial-number match count */
    dd = 0;                             /* Directory counter */
    olddir = 0;
    newdir = 0;
/*
  We need to recognize both old- and new-style directories.
  But we can't allow old-style and new-style entries in the same
  directory because there is no way to tell for sure the difference between
  an old-style entry like this:

    foo  5551212  9600

  and a new-style literal entry like this:

    foo  555 9600

  I.e. is the "9600" a speed, or part of the phone number?
*/
    while (1) {                         /* We make one pass */
        if (!f) {                       /* Directory not open */
            if (dd >= ndialdir)         /* No directories left? */
              break;                    /* Done. */
            debug(F111,"ludial dialdir[dd]",dialdir[dd],dd);
            if ((f = fopen(dialdir[dd],"r")) == NULL) { /* Open it */
                perror(dialdir[dd]);    /* Can't, print message saying why */
                dd++;                   /* Go on to next one, if any... */
                continue;
            }
            dirline = 0;                /* Directory file line number */
            if (dialdpy && !pass)
              printf("Opening: %s...\n",dialdir[dd]);
            dd++;
            if (!oldflg) olddir = 0;
            newdir = 0;
        }
        oldentry = 0;
        newentry = 0;
        dline[0] = NUL;
        if (getnct(dline,1023,f,1) < 0) { /* Read a line */
            if (f) {                    /* f can be clobbered! */
                fclose(f);              /* Close the file */
                f = NULL;               /* Indicate next one needs opening */
                oldflg = 0;
            }
            continue;
        }
        if (!dline[0])                   /* Empty line */
          continue;
#ifdef LUDEBUG
if (zz) printf("LUDIAL 2 s[%s]\n",s);
#endif /* LUDEBUG */

        /* Make a copy and parse it the old way */
        /* A copy is needed because xwords() pokes NULs into the string */

        if ((pp = malloc((int)strlen(dline) + 1))) {
            strcpy(pp,dline);            /* safe */
            xwords(pp,5,info,0);        /* Parse it the old way */

#ifdef LUDEBUG
if (zz) printf("LUDIAL 3 s[%s]\n",s);
#endif /* LUDEBUG */

            if (!info[1])
              continue;
            if (*info[1] == ';') {      /* If full-line comment, */
                newdir = 1;             /* (only new directories have them) */
                continue;               /* keep reading. */
            }
            if (!info[2])
              continue;
            if (*info[2] == '+')
              newentry = 1;
            if (info[4]) {
                if ((*info[4] == '=') ||
                    !ckstrcmp(info[4],"none", 4,0) ||
                    !ckstrcmp(info[4],"even", 4,0) ||
                    !ckstrcmp(info[4],"space",5,0) ||
                    !ckstrcmp(info[4],"mark", 4,0) ||
                    !ckstrcmp(info[4],"odd",  3,0)
                    )
                  oldentry = 1;
            }
        }
        if (pp) {
            free(pp);
            pp = NULL;
        }

        /* Check consistency */

        if ((oldentry || olddir) && (newentry || newdir)) {
            printf(
"\nERROR: You seem to have old- and new-format entries mixed in your\n");
            printf(
"dialing directory.  You'll have to edit it by hand to convert it to the\n");
#ifndef NOHELP
            printf("new format.  Type HELP DIAL for further information.\n\n");
#else
            printf("new format.\n\n");
#endif /* NOHELP */
            if (dline) {
                free(dline);
                dline = NULL;
            }
            if (f) fclose(f);
            return(-1);
        }
        if (!olddir && oldentry) {
            int convert = 0;
            olddir = 1;
            if (dialcvt == 2) {         /* 2 == ASK */
                sprintf(tmpbuf,
"WARNING: Old-style dialing directory detected:\n%s", dline);
                convert = uq_ok(tmpbuf,
                                "Shall I convert it for you? ",3,NULL,0);
            } else
              convert = dialcvt;
            if (convert) {
                debug(F111,"ludial calling ddcvt",dialdir[dd-1],dd);
                if (ddcvt(dialdir[dd-1],f,dd-1) < 0) {
                    debug(F111,"ludial ddcvt failed",dialdir[dd-1],dd);
                    oldflg = 1;
                    printf(
"  Sorry, can't convert.");
                    printf(
"  Will ignore speed and parity fields, continuing...\n\n");
                } else {
                    olddir = newdir = 0;
                    debug(F111,"ludial ddcvt ok",dialdir[dd-1],dd);
                }
                dd--;
                f = NULL;
                continue;
            } else {
                if (dialcvt == 2)
                  printf(
"  OK, will ignore speed and parity fields, continuing...\n\n");
                olddir = 1;
            }
        }

#ifdef LUDEBUG
if (zz) printf("LUDIAL XX s[%s], n1=%d\n",s,n1);
#endif /* LUDEBUG */

        /* Now parse again for real */

        if (oldentry)                   /* Parse it the old way */
          xwords(dline,5,info,0);
        else                            /* Parse it the new way */
          xwords(dline,2,info,1);

#ifdef LUDEBUG
if (zz) printf("LUDIAL YY s[%s], n1=%d\n",s,n1);
if (zz) printf("%s [%s]\n",info[1],info[2]);
#endif /* LUDEBUG */

        if (info[1]) {                  /* First word is entry name */
            if ((n3 = (int) strlen(info[1])) < 1) /* Its length */
              continue;                 /* If no first word, keep reading. */
            if (n3 < n1)                /* Search name is longer */
              continue;                 /* Can't possibly match */
            if (ambiguous && n3 != n1)
              continue;

#ifdef LUDEBUG
if (zz) printf("MATCHING: [%s] [%s], n1=%d\n",s,info[1],n1);
#endif /* LUDEBUG */

            if (ckstrcmp(s,info[1],n1,0)) /* Caseless string comparison */
              continue;

#ifdef LUDEBUG
if (zz) printf("MATCH OK: [%s] [%s], n1=%d\n",s,info[1],n1);
#endif /* LUDEBUG */

            if (!info[2])               /* No phone number given */
              continue;
            if ((n2 = (int) strlen(info[2])) < 1) /* Length of phone number */
              continue;                 /* Ignore empty phone numbers */

            /* Got one */

            if (!(pp = (char *)malloc(n2 + 1))) { /* Allocate storage for it */
                printf("?internal error - ludial malloc 1\n");
                if (dline) {
                    free(dline);
                    dline = NULL;
                }
                if (f) fclose(f);
                dncount = 0;
                return(-1);
            }
            strcpy(pp,info[2]);         /* safe */

            if (dncount > MAXDNUMS) {
                printf("Warning: %d matches found, %d max\n",
                       dncount,
                       MAXDNUMS
                       );
                dncount = MAXDNUMS;
                free(pp);               /* Not stored */
                break;
            }
            dn_p[dncount++] = pp;       /* Add pointer to array. */
            if (dncount == 1) {         /* First one... */
                if (d_name) free(d_name);
                if (!(d_name = (char *)malloc(n3 + 1))) { /* Save its name */
                    printf("?internal error - ludial malloc 2\n");
                    if (dline) {
                        free(dline);
                        dline = NULL;
                    }
                    if (f) fclose(f);
                    dncount = 0;
                    return(-1);
                }
                t = n3;                 /* And its length */
                strcpy(d_name,info[1]); /* safe */
            } else {                    /* Second or subsequent one */

#ifdef LUDEBUG
                if (zz)
                  printf("d_name=[%s],info[1]=%s,t=[%d]\n",d_name,info[1],t);
#endif /* LUDEBUG */

                if ((int) strlen(info[1]) == t) /* Lengths compare */
                  if (!ckstrcmp(d_name,info[1],t,0)) /* Caseless compare OK */
                    continue;

                /* Name given by user matches entries with different names */

                if (ambiguous)          /* Been here before */
                  break;

                ambiguous = 1;          /* Now an exact match is required */
                for (j = 0; j < dncount; j++) { /* Clean out previous list */
                    if (dn_p[j]) {
                        free(dn_p[j]);
                        dn_p[j] = NULL;
                    }
                }
                pass++;                 /* Second pass... */
                goto lu_again;          /* Do it all over again. */
            }
        }
    }
    if (dline) free(dline);
    if (dncount == 0 && ambiguous) {
        printf(" Lookup: \"%s\" - ambiguous%s\n",
               s,
               cx == XXLOOK ? "" : " - dialing skipped"
               );
        return(-2);
    }
    return(dncount);
}

char *
#ifdef CK_ANSIC
pncvt( char *s )                        /* Phone number conversion */
#else
pncvt(s) char *s;
#endif /* CK_ANSIC */
{
    char *p = NULL;                     /* (just a wrapper for dncvt() */
    char *q = NULL;
    static char pnbuf[128];
    makestr(&p,dn_p[0]);                /* Save these in case they are */
    makestr(&q,dn_p2[0]);               /* being used */
    makestr(&dn_p[0],s);                /* Copy the argument string to here */
    dncvt(0,XXLOOK,1,1);                /* Convert it */
    if (!dn_p2[0])                      /* Put result where can return it */
      pnbuf[0] = NUL;
    else
      ckstrncpy(pnbuf,dn_p2[0],127);
    makestr(&dn_p[0],p);                /* Restore these */
    makestr(&dn_p2[0],q);
    makestr(&p,NULL);                   /* Free these */
    makestr(&q,NULL);
    return((char *)pnbuf);
}

int
#ifdef CK_ANSIC
dodial( int cx )                        /* DIAL or REDIAL */
#else
dodial(cx) int cx;
#endif /* CK_ANSIC */
{
    int i = 0, x = 0;                   /* Workers */
    int sparity = -1;                   /* For saving global parity value */
    int previous = 0;
    int len = 0;
    int literal = 0;
    int flowsave;
    int lufound = 0;                    /* Did any lookup succeed? */
    int prefix = 1;
    int postfix = 1;
    int wasalpha = 0;
    int xredial = 0;
    int braces = 0;

    char *p = NULL, *s3 = NULL, * sav = NULL;
    int j = 0, t = 0, n = 0;
    int xretries, xlcc;

#ifdef COMMENT
    debug(F101,"dodial cx","",cx);
    debug(F111,"dodial diallcc",diallcc,diallcc);
#endif  /* COMMENT */

    xretries = dialrtr;                 /* If retries not set, */
    if (diallcc) {                      /* choose default based on */
        xlcc = atoi(diallcc);           /* local country code. */
        if (xretries < 0) {
            switch (xlcc) {
              case 1: xretries = 10; break; /* No restrictions in NANP */
                /* Add other country codes here */
                /* that are known to have no restrictions on redialing. */
              default: xretries = 1;
            }
        }
    }
    if (cx == XXPDIA) {                 /* Shortcut... */
        cx = XXDIAL;
        partial = 1;
        debug(F100,"PDIAL sets partial=1","",0);
        postfix = 0;                    /* Do not add postfix */
    } else {
        partial = 0;
        debug(F100,"DIAL sets partial=0","",0);
    }
    previous = dialsta;                 /* Status of previous call, if any */
    if (previous == DIA_PART) {
        prefix = 0;                     /* do not add prefix */
    }
    ws = NULL;                           /* Initialize user's dial string */
    if (cx == XXRED) {                  /* REDIAL or... */
        if ((wy = cmcfm()) < 0)
          return(wy);
    } else if (cx == XXANSW) {          /* ANSWER or ... */
        if ((wy = cmnum("timeout (seconds)","0",10,&x,xxstring)) < 0)
          return(wy);
        dialatmo = x;
        if ((wy = cmcfm()) < 0)
          return(wy);
    } else {                            /* DIAL or LOOKUP */
        if (ndialdir > 0)
          s3 = "Number to dial or entry from dial directory";
        else
          s3 = "Number to dial";
        if ((x = cmtxt(s3, dialnum ? dialnum : "",&ws,xxstring)) < 0)
          return(x);
        if (ws) {
            len = (int) strlen(ws);
            ckstrncpy(tmpbuf,ws,TMPBUFSIZ); /* Save literal copy */
#ifdef COMMENT
            if (len > 1) {              /* Strip outer braces if given */
                if (*ws == '{') {
                    if (ws[len-1] == '}') {
                        ws[len-1] = NUL;
                        ws++;
                        len -= 2;
                    }
                }
            }
#else
            ws = brstrip(ws);             /* Strip outer braces or quotes */
#endif /* COMMENT */
        }
    }

    if (cx != XXLOOK) {                 /* Not LOOKUP */
#ifdef IKSD
        if (inserver) {
            printf("Sorry, dialing is disabled.\r\n");
            return(success = 0);
        }
#endif /* IKSD */
#ifdef CK_TAPI
        if (tttapi && !tapipass) {
          ;                             /* Skip the modem test if TAPI */
        } else
#endif /* CK_TAPI */
        if (mdmtyp < 1 && !dialtest) {
            if (network
#ifdef TN_COMPORT
                 && !istncomport()
#endif /* TN_COMPORT */
                 )
              printf("Please SET HOST first, and then SET MODEM TYPE\n");
            else
              printf("Sorry, you must SET MODEM TYPE first\n");
            dialsta = DIA_NOMO;
            return(success = 0);
        }
        if (!local && !dialtest) {
            printf("Sorry, you must SET %s or SET HOST first\n",
#ifdef OS2
                   "PORT"
#else
                   "LINE"
#endif /* OS2 */
                   );
            dialsta = DIA_NOLI;
            return(success = 0);
        }
        if ((!network
#ifdef TN_COMPORT
              || istncomport()
#endif /* TN_COMPORT */
              ) && !dialtest &&
#ifdef CK_TAPI
             !tttapi &&
#endif /* CK_TAPI */
            (speed < 0L)
#ifdef UNIX
            && (strcmp(ttname,"/dev/null"))
#else
#ifdef OSK
            && (strcmp(ttname,"/nil"))
#endif /* OSK */
#endif /* UNIX */
            ) {
            printf("\nSorry, you must SET SPEED first\n");
            dialsta = DIA_NOSP;
            return(success = 0);
        }
    }
    if (cx != XXANSW) {
        for (j = 0; j < MAXDNUMS; j++) { /* Initialize dial-number list */
            if (!dialnum) {             /* First time dialing */
                dn_p[j] = NULL;         /* initialize all pointers. */
                dn_p2[j] = NULL;
            } else if (dn_p[j]) {       /* Not the first time, */
                free(dn_p[j]);          /* free previous, if any, */
                dn_p[j] = NULL;         /* then set to NULL. */
                if (dn_p2[j])
                  free(dn_p2[j]);
                dn_p2[j] = NULL;
            } else break;               /* Already NULL */
        }
        if (len == 0)
          ws = NULL;
        if (!ws)
          ws = dialnum;
        if (!ws) {
            if (cx == XXLOOK)
              printf("?Lookup what?\n");
            else
              printf("%s\n", (cx == XXRED) ?
                   "?No DIAL command given yet" :
                   "?You must specify a number to dial"
                   );
            return(-9);
        }

    /* Now we have the "raw" dial or lookup string and s is not NULL */

        makestr(&dscopy,ws);             /* Put it in a safe place */
        ws = dscopy;
        n = 0;

        debug(F111,"dodial",ws,ndialdir);

        wasalpha = 0;
        if (isalpha(*ws)) {
            wasalpha = 1;
            if (ndialdir > 0) {         /* Do we have a dialing directory? */
                n = ludial(ws,cx);       /* Look up what the user typed */
                if (n == 0)
                  printf(" Lookup: \"%s\" - not found%s\n",
                         ws,
                         cx == XXLOOK ? "" : " - dialing as given\n"
                         );
            }
            debug(F101,"dodial",ws,n);
            if (n < 0 && cx != XXLOOK) { /* Error out if they wanted to dial */
                if (n == -1)            /* -2 means ludial already gave msg */
                  printf(" Lookup: fatal error - dialing skipped\n");
                dialsta = DIA_DIR;
                return(-9);
            }
            if (n > 0)                  /* A successful lookup */
              lufound = 1;
        } else if (*ws == '=') {         /* If number starts with = sign */
            ws++;                        /* strip it */
            literal = 1;                /* remember this */
            while (*ws == SP) ws++;      /* and then also any leading spaces */
        } else if (tmpbuf[0] == '{' && tmpbuf[1] == '{') {
            makelist(tmpbuf,dn_p,MAXDNUMS);
            makestr(&dscopy,tmpbuf);
            ws = tmpbuf;
            for (n = 0; n < MAXDNUMS; n++) /* (have to count how many) */
              if (!dn_p[n]) break;
            braces = 1;
        }
        if (cx == XXLOOK && !wasalpha && !braces) {
            /* We've been told to lookup a number or a quoted name */
            char *p9;
            n = 0;
            p9 = literal ? ws : pncvt(dscopy);
            if (!p9) p9 = "";
            if (*p9) {
                printf("%s  => %s\n", dscopy, p9);
                return(success = 1);
            } else {
                printf("?Bad phone number\n");
                return(success = 0);
            }
        }
        /* Save DIAL or successful LOOKUP string for future DIAL or REDIAL */
        /* But don't save pieces of partial dial ... */

        debug(F101,"DIAL save dialnum partial","",partial);
        debug(F101,"DIAL save dialnum previous","",previous);
        if ((cx == XXDIAL && partial == 0 && previous != DIA_PART) ||
            (cx == XXLOOK && n > 0)) {
            makestr(&dialnum,dscopy);
            if (!quiet && dscopy && !dialnum)
              printf("WARNING - memory allocation failure: redial number\n");
        }
        if (n > 0) {
            if (!quiet && !backgrd && !braces /* && dialdpy */ ) {
                if (!strcmp(d_name,ws))
                  printf(" Lookup: \"%s\" - exact match\n",ws);
                else
                  printf(" Lookup: \"%s\" - uniquely matches \"%s\"\n",
                         ws,
                         d_name
                         );
            }
            if ((cx == XXLOOK) ||
                ((n > 1) && !quiet && !backgrd /* && dialdpy */ )) {
                printf(" %d telephone number%sfound for \"%s\"%s\n",
                       n,
                       (n == 1) ? " " : "s ",
                       ws,
                       (n > 0) ? ":" : "."
                       );
                s3 = getdname();
            }
            for (i = 0; i < n; i++) {   /* Convert */
                dn_x[i] = -1;
                if (dncvt(i,cx,prefix,postfix) < 0) {
                    if (cx != XXLOOK) {
                        dialsta = DIA_DIR;
                        return(-9);
                    }
                }
            }
            if (dialsrt && n > 1) {     /* Sort into optimal order */
                for (i = 0; i < n-1; i++) {
                    for (j = i+1; j < n; j++) {
                        if (dn_x[j] < dn_x[i]) {
                            t = dn_x[j];
                            dn_x[j] = dn_x[i];
                            dn_x[i] = t;
                            p = dn_p[j];
                            dn_p[j] = dn_p[i];
                            dn_p[i] = p;
                            p = dn_p2[j];
                            dn_p2[j] = dn_p2[i];
                            dn_p2[i] = p;
                        }
                    }
                }
            }
            if ((cx == XXLOOK) ||
                ((n > 1) && !quiet && !backgrd /* && dialdpy */ )) {
                int nn = n;
                if (cx != XXLOOK)
                  if (n > 12) nn = 12;
                for (i = 0; i < nn; i++) {
                    printf("%3d. %-12s  %-20s =>  %-20s  (%d)\n",i+1,
                           s3, dn_p[i],
                           dn_p2[i] ? dn_p2[i] : "(processing failed)",
                           dn_x[i]
                           );
                }
                if (cx != XXLOOK && n != nn)
                  printf("And %d more...\n", n - nn);
            }
        } else if (n == 0) {            /* Not found in directory */
            makestr(&(dn_p[0]),literal ? ws : dscopy);
            makestr(&d_name,literal ? ws : dscopy);
            dncount = 1;
            n = 1;
            if (dncvt(0,cx,prefix,postfix) < 0) { /* In case they typed a */
                dialsta = DIA_DIR;      /* portable-format number ... */
                return(-9);
            }
        }

#ifndef NONET
#ifdef NETCONN
        /* It's not good that the networks directory depends on NOT-NODIAL.. */
        if (cx == XXLOOK && dscopy) {   /* Networks here too... */
            extern char *nh_p[], *nh_p2[], *n_name;
            extern char *nh_px[4][MAXDNUMS+1];
            n = -1;
            if (nnetdir > 0) {          /* Do we have a network directory? */
                dirline = 0;
                n = lunet(dscopy);      /* Look up what the user typed */
            }
            if (n > -1) {
                int k;
                if (n > 0)              /* A successful lookup */
                  lufound = 1;
                if (cx == XXLOOK && n == 0)
                  printf(" Lookup: \"%s\" - not found\n",dscopy);
                else
                  printf("%s %d network entr%s found for \"%s\"%s\n",
                         cx == XXLOOK ? " Lookup:" : "",
                         n,
                         (n == 1) ? "y" : "ies",
                         dscopy,
                         (n > 0) ? ":" : "."
                         );

                for (i = 0; i < n; i++) {

                    printf("%3d. %-12s => %-9s %s",
                           i+1,n_name,nh_p2[i],nh_p[i]);
                    for (k = 0; k < 4; k++) {
                        if (nh_px[k][i]) {
                            printf(" %s",nh_px[k][i]);
                        } else
                          break;
                    }
                    printf("\n");
                }
            }
        }
#endif /* NETCONN */
#endif /* NONET */
        if (cx == XXLOOK)
          return(success = lufound);
    } /* cx != XXANSW */

#ifdef VMS
    conres();                   /* So Ctrl-C/Y will work */
#endif /* VMS */
/*
  Some modems do not react well to parity.  Also, if we are dialing through a
  TCP/IP TELNET modem server, parity can be fatally misinterpreted as TELNET
  negotiations.

  This should work even if the user interrupts the DIAL command, because the
  DIAL module has its own interrupt handler.  BUT... if, for some reason, a
  dialing device actually *requires* parity (e.g. CCITT V.25bis says that even
  parity should be used), this might prevent successful dialing.  For that
  reason, we don't do this for V.25bis modems.
*/
    sparity = parity;                   /* Save current parity */
    if ((dialcapas & CKD_V25) == 0)     /* If not V.25bis...  */
      parity = 0;                       /* Set parity to NONE */

    flowsave = flow;
/*
  These modems use some kind of screwy flow control while in command mode,
  and do not present CTS as they should.  So if RTS/CTS is set (or even if
  it isn't) disable flow control during dialing.
*/
#ifndef MINIDIAL
    if (mdmtyp == n_ATT1910 || mdmtyp == n_ATT1900) {
        flow = FLO_NONE;                /* This is not enough */
#ifdef CK_TTSETFLOW
        ttsetflow(FLO_NONE);            /* Really turn it off */
#endif /* CK_TTSETFLOW */
    }
#endif /* MINIDIAL */
    if (!network
#ifdef TN_COMPORT
        || istncomport()
#endif /* TN_COMPORT */
         ) {
        int x9;
        if ((x9 = ttgmdm()) > -1) {
            if (!x9 && msgflg) {
                printf(
"WARNING - No modem signals detected.  Is your modem turned on?  If not,\n\
use Ctrl-C to interrupt dialing, turn on your modem, then %s.\n",
                       cx == XXANSW ?
                       "ANSWER again" :
                       "REDIAL"
                       );
            }
            if (flow == FLO_RTSC) {
                if (!(x9 & BM_CTS)) {
                    if (msgflg)
                      printf(
"WARNING - SET FLOW RTS/CTS is in effect but modem's CTS signal is off.\n\
Disabling flow control temporarily %s...\n",
                             cx == XXANSW ?
                             "while waiting for call" :
                             "during dialing"
                             );
                    flow = FLO_NONE;
                }
            }
        }
    }
    if (cx == XXANSW) {                 /* ANSWER */
        success = ckdial("",0,0,1,0);
        goto dialfin;
    }

/* Edit 192 adds the ability to dial repeatedly. */

    i = 0;
    dialcount = 0;
    do {
        if (i > 0) printf("\nDial attempt %d of %d...\n", i+1, xretries);
        dialcount = i+1;
        success = 0;
        /* And the ability to dial alternate numbers. */
        /* Loop to dial each in a list of numbers for the same name... */
        for (j = 0; j < n && !success; j++) { /* until one answers. */
            ws = dn_p2[j];               /* Next number in list */
            if (dn_x[j] >= dialrstr) {  /* Dial restriction */
                printf("Restricted: %s, skipping...\n",dn_p[j]);
                continue;
            }
            xredial = (i == 0 && j == 0) ? 0 : 1;
            if (!ws) ws = dn_p[j];

#ifndef NOSPL
            sav = ws;
            p = xdial(ws);               /* Apply DIAL macro now */
            if (p) if (*p) ws = p;
#endif /* NOSPL */

            /* Dial confirmation */
            /* NOTE: the uq_xxx() calls allow for a GUI dialog */

            if (i == 0 && dialcnf) {
                char msgbuf[128];
                ckmakmsg(msgbuf,128,"Dialing ",ws,NULL,NULL);
                x = uq_ok(msgbuf,"Is this number correct? ",3,NULL,0);
                if (!x) {

#ifndef COMMENT
                    x = uq_txt(         /* Allow GUI dialog */
#ifdef OS2
" Please enter the correct number,\r\n or press Enter to skip.",
#else
" Please enter the correct number,\r\n or press Return to skip.",
#endif /* OS2 */
                              "Corrected phone number: ",
                               1,
                               NULL,
                               atmbuf,
                               ATMBL,
                               ws,
                               DEFAULT_UQ_TIMEOUT
                               );
                    if (x && atmbuf[0]) { /* They gave a new one */
                        ws = atmbuf;
                        makestr(&(dn_p2[j]), ws);
                    }

#else  /* COMMENT */

#ifdef CK_RECALL
                    extern int on_recall;
#endif /* CK_RECALL */
                    cmsavp(psave,PROMPTL);
                    cmsetp(
#ifdef OS2
" Please enter the correct number,\r\n or press Enter to skip: "
#else
" Please enter the correct number,\r\n or press Return to skip: "
#endif /* OS2 */
                           );
                    cmini(ckxech);
                    x = -1;
                    if (pflag) prompt(NULL);
#ifdef CK_RECALL
                    on_recall = 0;
#endif /* CK_RECALL */
                    wy = cmdgquo();
                    cmdsquo(0);
                    while (x < 0) {
                        x = cmtxt("Corrected phone number","",&ws,NULL);
                        cmres();
                    }
                    if ((int) strlen(ws) < 1) {
                        cmsetp(psave);
                        continue;
                    }
                    makestr(&(dn_p2[j]), ws);
                    cmdsquo(wy);
                    cmsetp(psave);
#endif /* COMMENT */
                }
            }
            if (dialtest) {             /* Just testing */
                if (i + j == 0)
                  printf("\nTESTING...\n");
#ifndef NOSPL
                if (dialmac)
                  printf(" Number: \"%s\" => \"%s\"\n",sav,ws);
                else
                  printf(" Number: \"%s\"\n",ws);
#endif /* NOSPL */
                dialsta = DIA_BUSY;
                success = 0;
            } else {
                what |= W_DIALING;
                success = ckdial(ws,i,j,partial ? 3 : 0, xredial); /* Dial */
                what &= ~(W_DIALING);
                if (!success) {
                    if (dialsta < 8 ||  /* Break out if unrecoverable error */
                        dialsta  == DIA_INTR ||
                        dialsta  == DIA_ERR  ||
                        previous == DIA_PART
                        )
                      break;
                }
            }
        }
        if (success)                    /* Succeeded, leave the outer loop */
          break;
        if (dialsta < 8 ||              /* Break out if unrecoverable error */
            dialsta == DIA_INTR ||      /* Interrupted */
            dialsta == DIA_NODT ||      /* No dialtone */
            dialsta == DIA_NOAC ||      /* Access forbidden */
            dialsta == DIA_BLCK ||      /* Blacklisted */
            dialsta == DIA_DIR  ||      /* Dialing directory error */
            dialsta == DIA_ERR  ||      /* Modem command error */
            previous == DIA_PART)
          break;
        if (++i >= xretries)            /* Break out if too many tries */
          break;
        if (!backgrd && !quiet) {
            if (dialint > 5)
              printf(
"\nWill redial in %d second%s- press any key to redial immediately.\n",
                     dialint,
                     dialint == 1 ? " " : "s "
                     );
            printf("Ctrl-C to cancel...\n");
        }
        x = dialint;                    /* Redial interval */
        while (x-- > 0) {
            if ((wy = conchk()) > 0) {   /* Did they type something? */
                while (wy--) coninc(0);  /* Yes, absorb it */
                break;                  /* And wake up */
            }
            sleep(1);                   /* No interrupt, sleep a sec */
        }
    } while (!success);

  dialfin:

    if (cx != XXLOOK) {
        if (!success) {
            bleep((short) BP_FAIL);
        } else if (!quiet) {
            bleep((short) BP_NOTE);
        }
#ifdef OS2
        setint();                       /* Fix OS/2 interrupts */
#endif /* OS2 */
        if (sparity > -1)
          parity = sparity;             /* Restore parity if we saved it */
        flow = flowsave;
#ifdef OS2
        ttres();                        /* Restore DIAL device */
#endif /* OS2 */
#ifdef VMS
        concb((char)escape);            /* Restore console */
#endif /* VMS */
#ifdef OS2
        {                               /* Set session title */
            char * p, name[72];         /* in window list. */
            char * q;
            if (cx == XXANSW) {
                q = "Incoming call";
            } else {
                if (d_name)
                  q = d_name;
                else if (dialnum)
                  q = dialnum;
                else if (ttname[0])
                  q = ttname;
                else q = "";
            }
            p = name;
            if (success) {
                strncpy(name,q,48);
                while (*p) {            /* Uppercase it for emphasis. */
                    if (islower(*p))
                      *p = toupper(*p);
                    p++;
                }
            } else
              name[0] = NUL ;
            os2settitle((char *) name, TRUE);
        }
#endif /* OS2 */
    }
    if (cx != XXLOOK) {
        if (success) {
            if (reliable == SET_AUTO) { /* It's not a reliable connection. */
                reliable = SET_OFF;
                debug(F101,"dodial reliable","",reliable);
            }
        } else {
#ifndef NOHINTS
            extern int hints;
            if (hints && !quiet && dialsta != 9) { /* 9 == User interrupted */
                extern int dialmhu, dialhng, dialdpy;
                extern char * dialmsg[];
                printf("\n*************************\n");
                printf("DIAL-class command failed.\n");
                printf("Modem type:  %s\n", gmdmtyp());
                printf("Device:      %s\n", ttname);
                printf("Speed:       %ld\n", speed);
                printf("Dial status: %d",dialsta);
                if (dialsta < 35 && dialmsg[dialsta])
                  printf(" [%s]",dialmsg[dialsta]);
                printf("\n");
                if (dialsta == DIA_TIMO ||
                    dialsta == DIA_NRDY ||
                   (dialsta > 13 && dialsta != DIA_BUSY && dialsta != DIA_NOAN)
                    ) {
                    switch (dialsta) {
                      case DIA_TIMO:
                        printf(
" . SET DIAL TIMEOUT to a greater value and try again.\n"
                               );
                        break;
                      case DIA_NRSP:
                      case DIA_NRDY:
                      case DIA_NOIN:
                        printf(
" . Is the modem turned on?\n"
                               );
                        printf(
" . Are you using the right communication port?\n"
                               );
                        break;
                      case DIA_NODT:
                        printf(
" . Is the modem connected to the telephone line?\n"
                               );
                    }
                    if (mdmtyp == n_GENERIC) {
                        printf(
" . Please choose a specific modem type with SET MODEM TYPE and try again.\n"
                               );
                        printf(
"    SET MODEM TYPE ? to see the list of known modem types.\n"
                               );
                    } else {
                        printf(
" . Are you sure you have chosen the appropriate modem type?\n"
                               );
                    }
                    if (speed > 19200L) {
                        printf(
" . Maybe the interface speed (%ld) is too fast:\n", speed
                               );
                        printf(
"    SET SPEED to a lower speed and try again.\n"
                               );
                        printf(
"    SET SPEED ? to see the list of valid speeds.\n"
                               );
                    }
                    if (dialhng) {
                        if (dialmhu)
                          printf(
" . SET MODEM HANGUP-METHOD RS232 and try again.\n"
                                 );
                        else
                          printf(
" . SET MODEM HANGUP-METHOD MODEM-COMMAND and try again.\n"
                                 );
                        printf(
" . If that doesn't work, try again with SET DIAL HANGUP OFF.\n"
                               );
                    } else {
                        printf(
" . Give a HANGUP or SET DIAL HANGUP ON command and try again.\n"
                               );
                    }
                    if (!dialdpy)
                      printf(
" . Use SET DIAL DISPLAY ON to watch the dialog between Kermit and modem.\n"
                             );
                }
#ifndef NOSHOW
                printf(
" . SHOW COMMUNICATIONS, SHOW MODEM, SHOW DIAL to see current settings.\n"
                       );
#endif /* NOSHOW */

#ifndef NOHELP
                printf(
" . HELP SET MODEM, HELP SET DIAL, and HELP DIAL for more information.\n"
                       );
#endif /* NOHELP */
                printf("(Use SET HINTS OFF to suppress future hints.)\n");
                printf("*************************\n\n");
            }
#endif /* NOHINTS */
        }
    }
    return(success);
}
#endif /* NODIAL */

/*  D O T Y P E  --  Type (display) a file with various options...  */

#ifdef BIGBUFOK
#define TYPBUFL 16384
#else
#define TYPBUFL 256
#endif /* BIGBUFOK */

int typ_lines = 0;                      /* \v(ty_ln) */
int typ_mtchs = 0;                      /* \v(ty_lm) */
static int typ_int = 0;                 /* Flag if TYPE interrupted */

#ifdef UNICODE
extern int fcharset, fileorder, byteorder, ucsorder;
#define TYPXBUFL TYPBUFL+TYPBUFL+TYPBUFL+4
static char * mp = NULL;
static char * mbuf = NULL;
static long xn = 0L;

static int
#ifdef CK_ANSIC
storechar(char c)
#else
storechar(c) char c;
#endif /* CK_ANSIC */
{
    if (!mp) return(-1);
    if (++xn > TYPXBUFL)
      return(-1);
    debug(F111,"storechar xn",ckitoa((int)c),xn);
    *mp++ = c;
    return(0);
}
#endif /* UNICODE */

static FILE * ofp = NULL;               /* For /OUTPUT: file */

static int
#ifdef CK_ANSIC
typeline( char * buf, int len, int outcs, FILE * tlofp )
#else
typeline(buf,len,outcs,tlofp) char * buf; int len, outcs; FILE * tlofp;
#endif /* CK_ANSIC */
{
    register int i;

    debug(F011,"typeline buf",buf,len);
    /* debug(F101,"typeline outcs","",outcs); */

#ifdef OS2
#ifndef NOLOCAL
#ifdef UNICODE
    /* In K95 only, the buffer is guaranteed to be in UCS-2 if outcs >= 0. */
    /* Len is its length in bytes.  There is no line terminator. */
    /* outcs is the file character-set number (FC_xxx) of the target set */
    /* that was requested by the user. */
    if (!inserver && !k95stdout) {
        extern int wherex[], wherey[];
        extern unsigned char colorcmd;

        VscrnWrtUCS2StrAtt( VCMD, (unsigned short *)buf, len/2,
                           wherey[VCMD], wherex[VCMD], &colorcmd);
        printf("\r\n");
        return(0);
    }
#endif /* UNICODE */
#endif /* NOLOCAL */
#endif /* OS2 */

/* In Unix, VMS, etc, the line has already been converted to the desired  */
/* character-set, if one was given.  OR... on all platforms, including in */
/* K95, we don't know the character set.  In either case we dump the line */
/* byte by byte in case it contains NULs (printf() would truncate). */

#ifdef COMMENT
    for (i = 0; i < len; i++)
      putchar(buf[i]);
#else
    for (i = 0; i < len; i++) {
        if (tlofp == stdout) {
            putchar(buf[i]);
        } else {
            putc(buf[i],tlofp);
        }
    }
#endif /* COMMENT */

#ifdef IKSD
    if (inserver) {
#ifdef UNICODE
        if (outcs == FC_UCS2) {
            if (tlofp == stdout) {
                putchar(NUL);
            } else {
                putc(NUL,tlofp);
            }
        }
#endif /* UNICODE */
        if (tlofp == stdout) {
            putchar('\r');
        } else {
            putc('\r',tlofp);
        }
    }
#endif /* IKSD */
#ifdef UNICODE
    if (outcs == FC_UCS2) {
        if (tlofp == stdout) {
            putchar(NUL);
        } else {
            putc(NUL,tlofp);
        }
    }
#endif /* UNICODE */
    if (tlofp == stdout) {
        putchar('\n');
    } else {
        putc('\n',tlofp);
    }
    fflush(stdout);
    return(0);
}

static int                              /* Get translated line */
#ifdef CK_ANSIC
typegetline(int incs, int outcs, char * buf, int n )
#else
typegetline(incs, outcs, buf, n) int incs, outcs, n; char * buf;
#endif /* CK_ANSIC */
{
    int x = 0, c0, c1, len = 0, tgcount = 0, eof = 0, xlate = 0;
#ifdef UNICODE
    int xxn = -1;
    int yyn = -9;
    xn = 0L;

#ifdef DEBUG
    if (deblog && typ_lines == 0) {
        debug(F101,"typegetline incs","",incs);
        debug(F101,"typegetline outcs","",outcs);
        debug(F101,"typegetline feol","",feol);
        debug(F101,"typegetline byteorder","",byteorder);
        debug(F101,"typegetline ucsorder ","",ucsorder);
        debug(F111,"typegetline fileorder","1",fileorder);
    }
#endif /* DEBUG */

    if (incs < 0)                       /* Shouldn't happen */
      return(-2);

    if (outcs == -1)                    /* Can happen */
      outcs = incs;

    if (incs != outcs || incs == FC_UCS2) { /* See if we should translate */
        xlate = 1;
        if (!mbuf) {                    /* Allocate buffer if not allocated */
            mbuf = (char *)malloc(TYPXBUFL+1); /* yet */
            if (!mbuf) {
                printf("WARNING: Translation buffer allocation failure.\n");
                printf("Translation will be skipped...\n");
                xlate = 0;
            }
        }
    }
    if (xlate) {                        /* Translating... */
        mp = mbuf;                      /* Reset working buffer pointer */
/*
  Here we call xgnbyte() in a loop, having it return UCS-2 bytes.  In K95, we
  use UCS-2 directly.  Elsewhere, we feed the UCS-2 bytes into xpnbyte() to
  convert them to the desired target character set.  But since we are using
  UCS-2, we have several sources for confusion: (1) xgnbyte() might return in
  LE or BE byte order, with no explicit indication of what the order is; but
  (2) xpnbyte() wants BE; but (3) Windows wants LE.
*/
        while (1) {
            if (typ_int)                /* Quit if interrupted */
              return(0);
            c0 = xgnbyte(FC_UCS2,incs,NULL); /* Convert to UCS-2 */
            debug(F000,"typegetline c0","",c0);
            if (c0 < 0) {               /* EOF */
                eof++;
                break;
            }
            c1 = xgnbyte(FC_UCS2,incs,NULL); /* Convert to UCS-2 */
            debug(F000,"typegetline c1","",c1);
            if (c1 < 0) {               /* EOF */
                eof++;
                break;
            }
#ifdef DEBUG
            if (deblog && typ_lines == 0) {
                if (tgcount == 0) /* Check fileorder after BOM */
                  debug(F111,"typegetline fileorder","2",fileorder);
            }
#endif /* DEBUG */

#ifdef COMMENT
/* Now we have the two UCS-2 bytes.  Which order are they in? */

            if (fileorder > 0) {        /* Little Endian */
                int t;                  /* So swap them */
                debug(F100,"typegetline swapping","",0);
                t = c1;
                c1 = c0;
                c0 = t;
            }
#endif /* COMMENT */
            if (c0 == 0 && c1 == 0x0D)  /* Now see if we have EOL */
              yyn = (int)xn;

            if (c0 == 0 && c1 == 0x0A)  /* Now see if we have EOL */
              xxn = (int)xn;

            tgcount++;                    /* Count byte */

/* Give the two bytes to xpnbyte() in BE order */

            if ((x = xpnbyte(c0,TC_UCS2,outcs,storechar)) < 0) return(-1);
            if ((x = xpnbyte(c1,TC_UCS2,outcs,storechar)) < 0) return(-1);

            if (xxn > -1) {             /* Have end of line? */
                xn = xxn;
                if (yyn == xxn - 2)     /* Adjust for CRLF */
                  xn = yyn;
                break;                  /* And break out of loop. */
            }
        }
        mbuf[xn] = NUL;
        if (xn > n)                     /* Can truncate here... */
          xn = n;
        memcpy(buf,mbuf,xn);
        debug(F011,"typegetline xlate",buf,xn);
        return((eof && (xn == 0)) ? -1 : (int)xn);
    }
#endif /* UNICODE */
#ifdef COMMENT
    /* We can't use this because, stupidly, zsinl() doesn't return a length. */
    /* It could be changed but then we'd have to change all ck?fio.c modules */
    x = zsinl(ZIFILE,buf,n);
#else
    /* So instead, we copy zsinl() to here... */
    /* But note: This does not necessarily handle UCS-2 alignment properly;  */
    /* that's what the code in the first section of this routine is for. */
    /* But it does tolerate files that contain NULs. */
    {
        int a;
        char *s;

        s = buf;
        a = -1;                         /* Current character, none yet. */
        debug(F101,"typegetline zsinl simulation","",n);
        while (n--) {                   /* Up to given length */
#ifdef COMMENT
            int old = 0;
            if (feol)                   /* Previous character */
              old = a;
#endif /* COMMENT */
            if (zchin(ZIFILE,&a) < 0) { /* Read a character from the file */
                debug(F101,"typegetline zchin fail","",tgcount);
                if (tgcount == 0)
                  x = -1;               /* EOF or other error */
                break;
            } else
              tgcount++;
            if (feol) {                 /* Single-character line terminator */
                if (a == feol)
                  break;
            } else {                    /* CRLF line terminator */
#ifdef COMMENT
/* Debug log shows that in Windows, <CR><LF> is returned as <LF>. */
/* Apparently we're not reading the file in binary mode. */

                if (a == '\015')        /* CR, get next character */
                  continue;
                if (old == '\015') {    /* Previous character was CR */
                    if (a == '\012') {  /* This one is LF, so we have a line */
                        break;
                    } else {            /* Not LF, deposit CR */
                        *s++ = '\015';
                        n--;
                        len++;
                    }
                }
#else
                if (a == LF) {
                    if (s[len] == CK_CR) { /* This probably won't happen */
                        s[len] = NUL;
                        s--;
                        len--;
                    }
                    break;
                }
#endif /* COMMENT */
            }
            *s = (char)a;               /* Deposit character */
            s++;
            len++;
        }
        *s = '\0';                      /* Terminate the string */
    }
#endif /* COMMENT */

#ifdef TYPEINTERPRET
#ifndef NT                              /* (or should this be OS2?) */
  dointerpret:
    if ( type_intrp )  {                /* TYPE /INTERPRET (2022-08-22 fdc) */
        int zzrc = 0;                   /* Returncode for zzstring */
        int tmplen = TMPBUFSIZ;
        char * newbuf = tmpbuf;         /* New string to create */
        zzrc = zzstring(buf, &newbuf, &tmplen); /* Interpret the string */
        len = ckstrncpy(buf, tmpbuf, TYPBUFL);  /* Replace original string */
    }
#endif  /* NT */
#endif  /* TYPEINTERPRET */
    return(x < 0 ? -1 : len);
}

#ifndef MAC
SIGTYP
#ifdef CK_ANSIC
tytrap(int foo)                         /* TYPE interrupt trap */
#else
tytrap(foo) int foo;
#endif /* CK_ANSIC */
/* tytrap */ {
#ifdef __EMX__
    signal(SIGINT, SIG_ACK);
#endif
    debug(F100,"type tytrap SIGINT","",0);
    typ_int = 1;                        /* (Need arg for ANSI C) */
    SIGRETURN;
}
#endif /* MAC */

_PROTOTYP(char * cvtstring,(char*,int,int));

int
#ifdef CK_ANSIC
dotype( char * file, int paging, int first, int head, char * pat,
        int width, char * prefix, int incs, int outcs, char * outfile, int z )
#else
dotype(file, paging, first, head, pat, width, prefix, incs, outcs, outfile, z)
    char * file, * pat, * prefix; int paging, first, head, width, incs, outcs;
    char * outfile; int z;
#endif /* CK_ANSIC */
{
    extern CK_OFF_T ffc;
    char buf[TYPBUFL+2];
    char * s = NULL;
    int rc = 1, lines = 0, ucs2 = 0;
    char ** tail = NULL;
    int * tlen = NULL;
    int tailing = 0, counting = 0;
    int x, n, i, j, k = 0;
    int number = 0, save, len, pfxlen = 0, evalpfx = 1;
#ifdef UNICODE
    int ucsbom_sav;
    extern int ucsbom;
#endif /* UNICODE */
#ifdef NT
#ifdef KUI
    int gui = 0;
#endif /* KUI */
#endif /* NT */

#ifndef MAC
    ck_sig_t oldsig = SIG_ERR;          /* Set only if SIGINT trap installed */
#endif /* MAC */

#ifdef KUI
    if (outfile == (char *)1) {
        gui = 1;
        outfile = "";
    }
#endif /* KUI */

    if (!file) file = "";
    if (!*file) return(-2);

    if (ofp != stdout) {                /* In case of previous interruption */
        if (ofp) fclose(ofp);
        ofp = stdout;
    }
    if (!outfile) outfile = "";
    if (outfile[0]) {
        ofp = fopen(outfile,"w");       /* Open output file */
        if (!ofp) {
            printf("?Can't open output file %s: %s\n",outfile,ck_errstr());
            ofp = stdout;
            return(-9);
        }
    }
    number = z;
    if (number && prefix) prefix = NULL;

#ifdef UNICODE
    ucsbom_sav = ucsbom;                /* We are not creating a file */
    ucsbom = 0;                         /* Do not use BOM bytes */
#endif /* UNICODE */

    typ_int = 0;

    save = binary;                      /* Save file type */

    debug(F101,"dotype incs","",incs);
    debug(F101,"dotype outcs","",outcs);

#ifdef UNICODE
    debug(F111,"dotype fileorder","A",fileorder);
#ifdef OS2
    if (!inserver && !k95stdout)
      outcs = FC_UCS2;
#endif /* OS2 */

    if (outcs == FC_UCS2)               /* Output is UCS-2? */
      ucs2 = 1;
    if (fileorder < 0)
      fileorder = ucsorder;
    debug(F111,"dotype fileorder","B",fileorder);
#endif /* UNICODE */

#ifdef CK_TTGWSIZ
#ifdef OS2
    ttgcwsz();
#else /* OS2 */
    /* Check whether window size changed */
    if (ttgwsiz() > 0) {
        if (tt_rows > 0 && tt_cols > 0) {
            cmd_rows = tt_rows;
            cmd_cols = tt_cols;
            debug(F101,"dotype cmd_rows","",cmd_rows);
            debug(F101,"dotype cmd_cols","",cmd_cols);
        }
    }
#endif /* OS2 */
#endif /* CK_TTGWSIZ */

    if (prefix)
      pfxlen = (int)strlen(prefix);

    if (paging < 0) {                   /* Count only, don't print */
        counting = 1;
        prefix = NULL;
        width = 0;
        paging = 0;
    }
    if (ucs2)                           /* Crude... */
      width *= 2;

#ifdef OS2
    if (*file) {
        ckstrncpy(buf, file, TYPBUFL);  /* Change / to \. */
        wp = buf;
        while (*wp) {
            if (*wp == '/') *wp = '\\';
            wp++;
        }
        file = buf;
    } else {
        rc = 0;
        goto xdotype;
    }
#endif /* OS2 */

    if (zchki(file) == -2) {            /* It's a directory */
        debug(F111,"dotype zchki failure",file,-2);
        if (xcmdsrc == 0) {
            printf("?Not a regular file: \"%s\"\n",file);
            rc = -9;
        } else
          rc = 0;
        goto xdotype;
    }
/*  printf("%s: %d\n","DOTYPE tlevel BEFORE open:",tlevel); */
    if (!zopeni(ZIFILE, file)) {        /* Not a directory, open it */
        debug(F111,"dotype zopeni failure",file,0);
        if (xcmdsrc == 0) {
            printf("?Can't open file: \"%s\"\n",file);
            rc = -9;
        } else
          rc = 0;
        goto xdotype;
    }
/*  printf("%s: %d\n","DOTYPE tlevel AFTER open:",tlevel); */

#ifndef AMIGA
#ifndef MAC
    errno = 0;
    oldsig = signal(SIGINT, tytrap);    /* Save current interrupt trap. */
    /* debug(F111,"type SIGINT trap set",ckitoa(errno),oldsig); */
#endif /* MAC */
#endif /* AMIGA */

    if (paging > -1)                    /* More-prompting */
      xaskmore = paging;

    binary = 0;

    if (head < 0) {                     /* "tail" was requested */
        tailing = 1;                    /* Set flag */
        head = 0 - head;                /* Get absolute number of lines */
        if (!counting) {
            tail = (char **) malloc(head * sizeof(char *)); /* Allocate list */
            if (!tail) {
                printf("?Memory allocation failure\n");
                goto xdotype;

            }
            tlen = (int *) malloc(head * sizeof(int));
            if (!tlen) {
                printf("?Memory allocation failure\n");
                goto xdotype;

            }
            for (i = 0; i < head; i++) { /* Initialize each pointer in list. */
                tail[i] = NULL;
                tlen[i] = 0;
            }
        }
    }
    typ_lines = 0;
    typ_mtchs = 0;

#ifdef UNICODE
    if (outcs > -1 && (incs != outcs || incs == FC_UCS2)) { /* Translating? */
        ffc = (CK_OFF_T)0;
        initxlate(incs,outcs);          /* Set up translation functions */
    } else
#endif /* UNICODE */
      outcs = -1;                       /* Means we don't know the charset */

    debug(F101,"dotype ffc","",ffc);
    debug(F101,"dotype outcs 2","",outcs);
#ifdef UNICODE
    debug(F111,"dotype fileorder","C",fileorder);
#endif /* UNICODE */

    /* Allow the buffer to contain NULs */

    for (n = first;
         (len = typegetline(incs,outcs,buf,TYPBUFL)) > -1;
         lines++
         ) {
        debug(F111,"dotype line",buf,len);

#ifdef TYPEINTERPRET                    /* 2022-08-31 fdc */
#ifdef NT                               /* Or should this be OS2? */
        if (type_intrp) {               /* TYPE /INTERPRET? */
            int zzrc = 0, tmplen = 0;   /* Return code for zzstring */
            char * cvtbuf;              /* Pointer to conversion buffer */
            char * newbuf = malloc(TYPBUFL+3); /* Buffer for zzstring result */
            char * resultbuf;
/*
  The line has been returned to us as UCS-2 but we need to feed it to
  zzstring() to interpret all the backslash escapes, but zzstring doesn't
  understand UCS-2.  So we have to convert it from UCS2 (outcs) back to incs;
  feed it to zzstring(), and then convert it back to UCS2 (outcs).
*/
            cvtbuf = cvtstring(buf,outcs,incs); /* UCS2->original cset */
            debug(F110,"dotype interpret cvtbuf",cvtbuf,0);
            zzstring(cvtbuf, &newbuf, &tmplen);  /* Evaluate it */
            resultbuf = cvtstring(newbuf,incs,outcs); /* Back to UCS2 */
            ckstrncpy(buf, resultbuf, TYPBUFL+3);
            debug(F110,"dotype interpret zzstring result buf",buf,0);
            free(newbuf);
        }
#endif /* NT */
#endif /* TYPEINTERPRET */

#ifndef MAC                             /*  */
        if (typ_int) {                  /* Interrupted? */
            typ_int = 0;
            debug(F101,"type interrupted line","",lines);
            printf("^C...\n");          /* Print message */
            if (ofp != stdout) {        /* Close any output file */
                if (ofp) fclose(ofp);
                ofp = stdout;
            }
            goto xxdotype;
        }
#endif /* MAC */
        typ_lines++;                    /* For \v(ty_ln) */
        if (pat)                        /* Matching? */
          if (!ckmatch(pat,buf,1,1+4))  /* Line matches pattern? */
            continue;                   /* No, skip it */
        typ_mtchs++;

        if (head > 0 && !tailing && lines == head) /* Handle /HEAD:n */
          break;

        buf[TYPBUFL+1] = NUL;           /* Just in case... */
        if (prefix) {                   /* Add specified prefix to each line */
            char pbuf[64];
            char * pp;
            pp = prefix;
#ifndef NOSPL
            if (evalpfx) {              /* Prefix is a variable? */
                int n9 = 63;             /* Maybe - evaluate it and see */
                char * p = pbuf;
                zzstring(prefix,&p,&n9); /* If there is no change */
                if (!strcmp(prefix,pbuf)) { /* it's not a variable */
                    evalpfx = 0;        /* So don't do this again. */
                } else {                /* It was a variable */
                    pp = pbuf;          /* So substitute its value */
                    pfxlen = 63 - n9;    /* and get its new length */
                }
            }
#endif /* NOSPL */
            if (len + pfxlen + 2 < TYPBUFL) {
                /* Shift right to make room for prefix */
                memcpy((char *)line+pfxlen,(char *)buf,len);
                lset((char *)line,pp,pfxlen,SP);
                debug(F110,"dotype prefix",line,pfxlen);
                len += pfxlen;
                memcpy((char *)buf,(char *)line,len);
            }
        } else if (number) {            /* Line numbers */
            int x9;
            sprintf(line,"%4d. ",typ_lines);
            x9 = (int)strlen(line);
            len += x9;
            if (len < LINBUFSIZ) {
                memcpy((char *)&line[x9],(char *)buf,len);
                memcpy((char *)buf,(char *)line,len);
            }
        }
        if (width > 0 && width <= TYPBUFL) { /* Truncate at given width. */
            char * obuf = line;         /* But to do that first we must */
            int oi,bk,tw;               /* expand tabs; assume every 8 cols. */
            line[0] = NUL;
            for (oi = 0, bk = 0; oi < width; bk++) { /* Character loop... */
                if (!buf[bk])           /* No more chars in this line, done. */
                  break;
                if (buf[bk] != '\t') {  /* If it's not a tab */
                    if (oi >= LINBUFSIZ) /* Check for overflow */
                      break;
                    obuf[oi++] = buf[bk]; /* and then deposit it. */
                    obuf[oi] = NUL;     /* Keep it null-terminated */
                    continue;
                }
                tw = 8 - (oi % 8);      /* It's a tab, expand it. */
                if (tw == 0) tw = 8;
                for (j = 0; j < tw && oi < LINBUFSIZ; j++) {
#ifdef UNICODE
                    if (ucs2 && !ucsorder)
                      obuf[oi++] = NUL;
#endif /* UNICODE */
                    obuf[oi++] = ' ';
#ifdef UNICODE
                    if (ucs2 && ucsorder)
                      obuf[oi++] = NUL;
#endif /* UNICODE */
                }
                obuf[oi] = NUL;
            }
            obuf[width] = NUL;          /* Now truncate at given width. */
            len = (oi > width) ? width : oi; /* Spare us another strlen() */
#ifdef COMMENT
            /* This doesn't work for UCS-2 because it contains NULs */
            ckstrncpy(buf,obuf,TYPBUFL); /* and copy it back (again?) */
#else
            memcpy((char *)buf,(char *)obuf,len); /* Copy it back */
            buf[len] = NUL;
#endif /* COMMENT */
        }
        if (tailing) {                  /* If /TAIL:n... */
            k = lines % head;           /* save this line in circular buffer */
            if (!counting) {
                if (tail[k]) free(tail[k]);
                tail[k] = malloc(len+2);
                if (!tail[k]) {
                    printf("?Memory allocation failure\n");
                    goto xdotype;
                }
                memcpy(tail[k],buf,len);
                tlen[k] = len;
                continue;
            }
        }
        if (counting)                   /* If only counting */
          continue;                     /* we're done with this line */

        if (paging) {                   /* Displaying this line... */
            int u;
            u = len;                    /* Length in BYTES */
            if (ucs2)                   /* If outputting in UCS-2 */
              u /= 2;                   /* convert length to CHARACTERS */
            x = (u / cmd_cols) + 1;     /* Crudely allow for wrap */
            if (cmd_rows > 0 && cmd_cols > 0)
              n += x;                   /* This assumes terminal will wrap */
        }
#ifdef KUI
#ifndef NORICHEDIT
        if ( gui ) {
            int i;
            unsigned short * uch = (unsigned short *)buf;
            for ( i=0; i<len/2; i++)
                gui_text_popup_append(uch[i]);
                        gui_text_popup_append(CK_CR);
                        gui_text_popup_append(LF);
        }
        else
#endif /* NORICHEDIT */
#endif /* KUI */
        typeline(buf,len,outcs,ofp);    /* Print line, length based */
#ifdef CK_TTGWSIZ
        debug(F101,"dotype n","",n);
        if (paging > 0 && ofp == stdout) { /* Pause at end of screen */
            if (cmd_rows > 0 && cmd_cols > 0) {
                if (n > cmd_rows - 3) {
                    if (!askmore()) {
                      goto xdotype;
                    } else {
                      n = 0;
                    }
                }
            }
        }
#endif /* CK_TTGWSIZ */
    }

  xdotype:
    if (counting) {
        fprintf(ofp,
                "%s: %d line%s\n",file,typ_lines,typ_lines == 1 ? "" : "s");
        if (pat)
          fprintf(ofp,
                  "%s: %d match%s\n",pat,typ_mtchs,typ_mtchs == 1 ? "" : "es");
        goto xxdotype;
    }
    if (tailing && tail) {              /* Typing tail of file? */
        if (lines < head) {             /* Yes, show the lines we saved */
            k = 0;                      /* Show all lines */
        } else {                        /* More lines than tail number */
            lines = k;                  /* Last line to show */
            k++;                        /* First line to show */
            if (k >= head)
              k = 0;
        }
        n = first;                      /* Output line counter */
        for (i = k ;; i++) {            /* Loop thru circular buffer */
#ifndef MAC
            if (typ_int) {              /* Interrupted? */
                printf("^C...\n");      /* Print message */
                goto xxdotype;
            }
#endif /* MAC */
            j = i % head;               /* Index of this line */
            s = tail[j];                /* Point to line to display */
            if (!s)                     /* (shouldn't happen...) */
              break;
            if (paging) {               /* Crudely allow for line wrap */
                x = tlen[j];
                if (ucs2) x /= 2;
                x = x / cmd_cols + 1;
                if (cmd_rows > 0 && cmd_cols > 0)
                  n += x;
            }
            typeline(s,tlen[j],outcs,ofp); /* Display this line */
            if (paging && ofp == stdout) { /* Pause at end of screen */
                if (cmd_rows > 0 && cmd_cols > 0) {
                    if (n > cmd_rows - 3) {
                        if (!askmore()) {
                            break;
                        } else {
                            n = 0;
                        }
                    }
                }
            }
            tail[j] = NULL;
            free(s);                    /* Free the line */
            if (i % head == lines)      /* When to stop */
              break;
        }
        free((char *)tail);             /* Free the list */
        tail = NULL;
        if (tlen) free((char *)tlen);
        tlen = NULL;
    }

/* Come here when finished or on SIGINT */

  xxdotype:
#ifndef AMIGA
#ifndef MAC
    if (oldsig != SIG_ERR)              /* Put old signal action back, */
      signal(SIGINT,oldsig);            /* if a trap was ever installed. */
#endif /* MAC */
#endif /* AMIGA */
    if (tailing && tail) {
        for (i = 0; i < head; i++) {    /* Free each line. */
            if (tail[i])
              free(tail[i]);
        }
        free((char *)tail);             /* Free list pointer */
        if (tlen)
          free((char *)tlen);
    }
    x = zclose(ZIFILE);                 /* Done, close the input file */
    if (ofp != stdout) {                /* Close any output file */
        if (ofp) fclose(ofp);
        ofp = stdout;
    }
    binary = save;                      /* Restore text/binary mode */
#ifdef UNICODE
    ucsbom = ucsbom_sav;                /* Restore BOM usage */
#endif /* UNICODE */

#ifdef KUI
#ifndef NORICHEDIT
    if ( gui )
        gui_text_popup_wait(-1);        /* Wait for user to close the dialog */
#endif /* NORICHEDIT */
#endif /* KUI */
    return(rc);
}

/* GREP command */

#define GREP_CASE  0                    /* /CASE */
#define GREP_COUN  1                    /* /COUNT */
#define GREP_DOTF  2                    /* /DOTFILES */
#define GREP_NAME  3                    /* /NAMEONLY */
#define GREP_NOBK  4                    /* /NOBACKUP */
#define GREP_NODO  5                    /* /NODOTFILES */
#define GREP_NOLI  6                    /* /NOLIST */
#define GREP_NOMA  7                    /* /INVERT = /NOMATCH */
#define GREP_NOPA  8                    /* /NOPAGE */
#define GREP_NUMS  9                    /* /LINENUMBERS */
#define GREP_PAGE 10                    /* /PAGE */
#define GREP_RECU 11                    /* /RECURSIVE */
#define GREP_TYPE 12                    /* /TYPE: */
#define GREP_OUTP 13                    /* /OUTPUTFILE: */
#define GREP_EXCP 14                    /* /EXCEPT: */
#define GREP_ARRA 15                    /* /ARRAY: */
#define GREP_DISP 16                    /* /DISPLAY: */
#define GREP_VERB 17                    /* /VERBATIM */
#define GREP_MACR 18                    /* /DEFINE */

static struct keytab greptab[] = {
    { "/array",        GREP_ARRA, CM_ARG },
    { "/count",        GREP_COUN, CM_ARG },
#ifndef NOSPL
    { "/define",       GREP_MACR, CM_ARG|CM_INV },
#endif /* NOSPL */
    { "/display",      GREP_DISP, CM_ARG },
    { "/dotfiles",     GREP_DOTF, 0 },
    { "/except",       GREP_EXCP, CM_ARG },
    { "/linenumbers",  GREP_NUMS, 0 },
#ifndef NOSPL
    { "/macro",        GREP_MACR, CM_ARG },
#endif /* NOSPL */
    { "/nameonly",     GREP_NAME, 0 },
    { "/nobackupfiles",GREP_NOBK, 0 },
    { "/nocase",       GREP_CASE, 0 },
    { "/nodotfiles",   GREP_NODO, 0 },
    { "/nolist",       GREP_NOLI, 0 },
    { "/nomatch",      GREP_NOMA, 0 },
    { "/nopage",       GREP_NOPA, 0 },
    { "/output",       GREP_OUTP, CM_ARG },
    { "/page",         GREP_PAGE, 0 },
    { "/quiet",        GREP_NOLI, CM_INV },
#ifdef RECURSIVE
    { "/recursive",    GREP_RECU, 0 },
#endif /* RECURSIVE */
    { "/show",         GREP_DISP, CM_ARG|CM_INV },
    { "/type",         GREP_TYPE, CM_ARG },
    { "/verbatim",     GREP_VERB, 0 },
    { "", 0, 0 }
};
static int ngreptab =  sizeof(greptab)/sizeof(struct keytab)-1;

#ifndef GREPARRAYSIZE
#define GREPARRAYSIZE 1000
#endif /* GREPARRAYSIZE */

static char * grep_except = NULL;
#ifndef NOSPL
/*
  Set the element list and dimension of array x and of every array
  linked to it.  x is not itself a link.
*/
static VOID
#ifdef CK_ANSIC
grepsetdim(int x, char ** p, int dim)
#else
grepsetdim(x,p,dim) int x; char ** p; int dim;
#endif /* CK_ANSIC */
{
    int i;
    a_ptr[x] = p;
    a_dim[x] = dim;
    for (i = 0; i < (int) 'z' - ARRAYBASE; i++) {
        if (i != x && a_link[i] == x) {
            a_ptr[i] = p;
            a_dim[i] = dim;
        }
    }
}

/*
  Make element slot of array n exist, doubling the array as needed.
  n may be a link.  Returns the element list, or NULL if memory runs
  out.
*/
static char **
#ifdef CK_ANSIC
grepslot(int n, int slot)
#else
grepslot(n,slot) int n, slot;
#endif /* CK_ANSIC */
{
    int x, i, dim;
    char ** p;

    x = (a_link[n] > -1) ? a_link[n] : n;
    if (slot <= a_dim[x])
      return(a_ptr[x]);
    dim = (a_dim[x] > 0) ? a_dim[x] : 1;
    while (dim < slot) {
        if (dim > 0x3fffffff)
          return(NULL);
        dim *= 2;
    }
    p = (char **)realloc((char *)a_ptr[x], (dim + 1) * sizeof(char *));
    if (!p)
      return(NULL);
    for (i = a_dim[x] + 1; i <= dim; i++)
      p[i] = NULL;
    grepsetdim(x,p,dim);
    return(p);
}
#endif /* NOSPL */

int
dogrep() {
    int match, x, y, fc, getval, mc = 0, gcount = 0, bigcount = 0;
    int fline = 0, sline = 0, wild = 0, len = 0;
    int xmode = -1, scan = 0, dispmode = 0, verbatim = 0;
    char c, name[CKMAXPATH+1], outfile[CKMAXPATH+1], *p, *s, *cv = NULL;
    FILE * fp = NULL;                /* File pointer for result file */

#ifndef NOSPL
    char array = NUL;
    char ** ap = NULL;
    char * arrayname = "";              /* Name of array */
    int arraynum = -1;                  /* Numeric identifier of array */
    int arrayslot = 1;                  /* Array element number */
    char macroname[CKMAXPATH+1];        /* Macro name buffer */
    char macrodef[CKMAXPATH+1];         /* Macro definition buffer */
#endif /* NOSPL */

    char *rp1 = "";                     /* Result Part 1 (filename) */
    char *rp2 = "";                     /* Result Part 2 (line number) */
    char *rp3 = "";                     /* Result Part 3 (a matching line */
/*
  gr_noli produces no result listings, arrays, or macros;
  if simply sets the SUCCESS or FAILURE code of the GREP command.
*/
    int                                 /* Switch values and defaults */
      gr_coun = 0,                      /* Just count the matches */
      gr_name = 0,                      /* Show filename only */
      gr_nobk = 0,                      /* Skip backup files (*.~n~) */
      gr_case = 1,                      /* Honor or ignore alphabetic case */
      gr_noma = 0,                      /* Only show lines that DON'T match */
      gr_nums = 0,                      /* Show line numbers */
      gr_excp = 0,                      /* Files to skip */
      gr_noli = 0,                      /* Don't list results */
      gr_page = xaskmore;               /* Pause for each screenful */
#ifndef NOSPL
    int gr_macr = 0;                    /* Initialize GREP macro flag */
#endif /* NOSPL */

    struct FDB sw, fl;

#ifndef NOSPL
    macroname[0] = NUL;                 /* Initialize macro name buffer */
    macrodef[0] = NUL;                  /* Initialize macro def buffer */
#endif /* NOSPL */

    g_matchdot = matchdot;              /* Save global matchdot setting */
    outfile[0] = NUL;
    makestr(&grep_except,NULL);

    if (ofp != stdout) {                /* In case of previous interruption */
        if (ofp) fclose(ofp);
        ofp = stdout;
    }
    cmfdbi(&sw,                         /* First FDB - command switches */
           _CMKEY,                      /* fcode */
           "String or pattern to search for, or switch",
           "",                          /* default */
           "",                          /* addtl string data */
           ngreptab,                    /* addtl numeric data 1: tbl size */
           4,                           /* addtl numeric data 2: 4 = cmswi */
           xxstring,                    /* Processing function */
           greptab,                     /* Keyword table */
           &fl                          /* Pointer to next FDB */
           );
    cmfdbi(&fl,                         /* Anything that doesn't match */
           _CMFLD,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           xxstring,                    /* processing function */
           NULL,
           NULL
           );
    while (1) {                         /* Parse 0 or more switches */
        x = cmfdb(&sw);                 /* Parse something */
        if (x < 0)
          return(x);
        if (cmresult.fcode != _CMKEY) {   /* Break out if not a switch */
            break;
        }
        c = (char)cmgbrk();
        if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
            printf("?This switch does not take an argument\n");
            return(-9);
        }
        if ((cmresult.nresult != GREP_COUN) && !getval &&
            (cmgkwflgs() & CM_ARG)) {
            printf("?This switch requires an argument\n");
            return(-9);
        }
        switch (cmresult.nresult) {
          case GREP_COUN: {
              gr_coun++;
              if (getval) {
                  if ((x = cmfld("Variable for result","",&s,NULL)) < 0)
                    return(x);
                  makestr(&cv,s);
              }
              break;
          }
          case GREP_CASE: gr_case=0; break;
          case GREP_NAME: gr_name++; gr_noli=0; break;
          case GREP_NOBK: gr_nobk++; break;
          case GREP_NOLI: gr_noli++; gr_name=0; gr_nums=0; break;
          case GREP_NOMA: gr_noma++; break;
          case GREP_NOPA: gr_page=0; break;
          case GREP_NUMS: gr_nums++; gr_noli=0; break;
          case GREP_PAGE: gr_page++; gr_noli=0; break;
          case GREP_NODO:
            matchdot = 0;
            break;
          case GREP_DOTF:
            matchdot = 1;
            break;

#ifndef NOSPL
          case GREP_ARRA: {
              char * s2;
            if (c != ':' && c != '=') {
                printf("?Array name required\n");
                return(-9);
            }
            if ((x = cmfld("Array name (a single letter will do)",
                           "",
                           &s,
                           NULL
                           )) < 0) {
                if (x == -3) {
                    printf("?Array name required\n");
                    return(-9);
                } else
                  return(x);
            }
            if (!*s) {
                printf("?Array name required\n");
                return(-9);
            }
            s2 = s;
            if (*s == CMDQ) s++;
            if (*s == '&') s++;
            if (!isalpha(*s)) {
                printf("?Bad array name - \"%s\"\n",s2);
                return(-9);
            }
            array = *s++;

            if (isupper(array)) array = (char)tolower(array);
            if (*s && (*s != '[' || *(s+1) != ']')) {
                printf("?Bad array name - \"%s\"\n",s2);
                return(-9);
            }
            arrayname = s2;
            debug(F110,"GREP arrayname",arrayname,0);
            break;
          }
#endif  /* NOSPL */

#ifdef RECURSIVE
          case GREP_RECU:
            recursive = 1;
            break;
#endif /* RECURSIVE */
#ifndef NOSPL
          case GREP_MACR: {             /* Results become macro definition */
              gr_macr = 1;
              if ((x = cmfld("macro name","",&s,xxstring)) < 0)
                return(x);
              ckstrncpy(macroname,s,CKMAXPATH); /* Macro name */
              break;
          }
#endif /* NOSPL */
          case GREP_TYPE: {
              extern struct keytab txtbin[];
              if ((x = cmkey(txtbin,3,"","",xxstring)) < 0)
                return(x);
              if (x == 2) {             /* ALL */
                  xmode = -1;
              } else {                  /* TEXT or BINARY only */
                  xmode = x;
                  scan = 1;
              }
              break;
          }
          case GREP_OUTP:               /* Send output to file */
            if ((x = cmofi("File for GREP'd lines","",&s,xxstring)) < 0)
              return(x);
            ckstrncpy(outfile,s,CKMAXPATH);
            break;
          case GREP_EXCP:               /* Exception pattern */
            if (getval) {
                if ((x = cmfld("Exception pattern",
                               "",
                               &s,
                               xxstring
                               )) < 0)
                  return(x);
                gr_excp++;
                makestr(&grep_except,s);
            }
            break;
          case GREP_DISP:               /* Display options */
            if (getval) {
                if ((y = cmnum("number: max lines to show",
                               "0",10,&x,xxstring)) < 0)
                  return(y);
                dispmode = x;           /* Number of lines to display */
            }
            break;
          case GREP_VERB:               /* VERBATIM */
            cmfdbi(&fl,                 /* Don't call zzstring */
                   _CMFLD,              /* fcode */
                   "",                  /* hlpmsg */
                   "",                  /* default */
                   "",                  /* addtl string data */
                   0,                   /* addtl numeric data 1 */
                   0,                   /* addtl numeric data 2 */
                   NULL,                /* processing function */
                   NULL,
                   NULL
                   );
            verbatim = 1;
            break;
        }
    }
    if (outfile[0]) {
        ofp = fopen(outfile,"w");       /* Open output file */
        if (!ofp) {
            printf("?Can't open output file %s: %s\n",outfile,ck_errstr());
            ofp = stdout;
            return(-9);
        }
        gr_page = 0;
    }
    s = cmresult.sresult;
    s = brstrip(s);                     /* Strip braces from pattern */
    if (!*s) {
        printf("?Pattern required\n");
        return(-9);
    }
    ckstrncpy(tmpbuf,s,TMPBUFSIZ);      /* Save pattern */
    if ((x = cmifi("File(s) to search","",&s,&wild,xxstring)) < 0) {
        if (x == -3) {
            printf("?File specification required\n");
            x = -9;
        }
        return(x);
    }
    s = brstrip(s);                     /* Strip braces from filename */
#ifndef ZXREWIND
    ckstrncpy(line,s,LINBUFSIZ);
#endif /* ZXREWIND */
    if ((y = cmcfm()) < 0)
      return(y);

    if (gr_page > -1)
      xaskmore = gr_page;               /* Paging... */

    p = tmpbuf;                         /* Point to pattern */
#ifdef COMMENT
/* Now this is done in ckmatch */
    if (*p == '^') {                    /* '^' anchors pattern to beginning */
        p++;
    } else if (*p != '*') {             /* Otherwise prepend implied '*' */
        tmpbuf[0] = '*';
        p = tmpbuf;
    }
    x = strlen(p);                      /* Get length of result */
    if (x > 0 && x < TMPBUFSIZ) {       /* '$' at end anchors pattern to end */
        if (p[x-1] == '$') {
            p[x-1] = NUL;
        } else if (p[x-1] != '*') {
            p[x] = '*';
            p[x+1] = NUL;
        }
    }
#endif /* COMMENT */
    debug(F111,"GREP pat",p,x);

#ifdef ZXREWIND
    fc = zxrewind();                    /* Rewind the file list */
    debug(F101,"GREP ZXREWIND fc (number of files to grep)",NULL,fc);
#else
    {
        int flags = ZX_FILONLY;         /* Expand file list */
        if (matchdot)  flags |= ZX_MATCHDOT;
        if (recursive) flags |= ZX_RECURSE;
        fc = nzxpand(line,flags);       /* Number of files that match */
        debug(F110,"GREP fc (number of files to grep)",fc,0);
    }
#endif /* ZXREWIND */

#ifndef NOSPL
    if (array) {
        int n = GREPARRAYSIZE;          /* Size for "grep /array" array */
        if ((arraynum = dclarray(array,n)) < 0) {
            printf("?Array declaration failure\n");
            mc = 0;                     /* Number of lines that match target */
            goto xgrep;
        }
        ap = a_ptr[arraynum];           /* Pointer to list of elements */
        if (ap) {                       /* Set element 0 to dimension */
            makestr(&(ap[0]),"0");      /* which so far is zero */
        } else {
            printf("?Array initialization failure\n");
            goto xgrep;
        }
        if (fc < 1) {                   /* No files matched, done. */
            mc = 0;                     /* Match count */
            debug(F110,"GREP /array no files match",p,0);
            goto xgrep;
        }
        debug(F101,"GREP /array setup ok size","",n);
    }
#endif /* NOSPL */

#ifdef UNIX
    sh_sort(mtchs,NULL,fc,0,0,filecase);
#endif /* UNIX */

    debug(F101,"GREP cmd_rows","",cmd_rows);
    debug(F101,"GREP cmd_cols","",cmd_cols);
    debug(F101,"GREP gr_nums","",gr_nums);
    debug(F101,"GREP gr_nobk","",gr_nobk);
    debug(F101,"GREP gr_noma","",gr_noma);
#ifndef NOSPL
    debug(F101,"GREP gr_macr","",gr_macr);
#endif /* NOSPL */
    debug(F101,"GREP gr_name","",gr_name);
    debug(F101,"GREP gr_coun","",gr_coun);
    debug(F101,"GREP gr_noli","",gr_noli);
    debug(F101,"GREP wild","",wild);

    while (1) {                         /* Loop for each file */
        znext(name);                    /* Get next file */
        if (!name[0])                   /* No more, done */
          break;
        if (gr_nobk)                    /* Skipping backup files? */
          if (ckmatch("*.~[1-9]*~",name,1,1)) /* Backup file? */
            continue;                   /* Yes, skip */
        if (scan) {                     /* /TYPE: given? */
            switch (scanfile(name,&y,nscanfile)) { /* Yes, scan the file */
              case FT_BIN:
                if (xmode != 1)
                  continue;
                break;
              case FT_TEXT:
              case FT_7BIT:
              case FT_8BIT:
#ifdef UNICODE
              case FT_UTF8:
              case FT_UCS2:
#endif /* UNICODE */
                if (xmode != 0)
                  continue;
            }
        }
        fp = fopen(name,"r");           /* Open */
        if (!fp)                        /* Can't */
          continue;                     /* Skip */
        debug(F110,"GREP file open ok",name,0);
        gcount = 0;                      /* Match count, this file */
        fline = 0;                      /* Line count, this file */
        while (1) {                     /* Loop for each line */
            if (fgets(line,LINBUFSIZ,fp) == NULL) { /* Get next line */
                fclose(fp);
                fp = NULL;
                debug(F100,"GREP EOF","",0);
                break;
            }
            fline++;                    /* Count this line (line # in file) */
            line[LINBUFSIZ] = NUL;      /* Make sure it's terminated */
            debug(F111,"GREP line and number",line,fline);
            len = (int)strlen(line);    /* Get length */
            debug(F111,"GREP line length","",len);
            while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r'))
              line[--len] = NUL;        /* Chop off terminators */
            if (verbatim) {             /* Match literally */
                match = ckindex(p,line,0,0,gr_case);
            } else {
                match = ckmatch(p,line,gr_case,1+4); /* Match pattern */
                if (match && gr_excp) {
                    if (ckmatch(grep_except,line,gr_case,1+4))
                      match = 0;
                }
            }
            if (gr_noma)                /* Invert match sense if requested */
              match = !match;
            if (match) {                /* Have a matching line */
                mc++;                   /* Total match count */
                gcount++;                /* Match count this file */
                debug(F101,"GREP match count this file","",gcount);
#ifndef NOSPL
                if (gr_macr) {          /* Adding grep lines to macro def */
                    int len9 = 0;        /* WHAT IS LEN FOR? */
                    debug(F100,"GREP adding line to macro","",0);
                    len9 = ckstrncat(macrodef,line,CKMAXPATH);
                    (VOID)ckstrncat(macrodef,"\n",CKMAXPATH);
                    continue;
                }
#endif /* NOSPL */
                /*
                  gr_name means just print the name of each file
                  that contains at least one match.
                */
                if (gr_name && gcount > 0) { /* Show name only */
#ifndef NOSPL
                    if (array) {
                        if (!(ap = grepslot(arraynum,arrayslot))) {
                            mc = 0;
                            goto xgrep;
                        }
                        makestr(&(ap[arrayslot++]),name);
                    } else {
#endif  /* NOSPL */
                        fprintf(ofp,"%s\n",name);
                        x++;
#ifndef NOSPL
                    }
#endif  /* NOSPL */
                    fclose(fp);         /* Only need one per file */
                    fp = NULL;
                    break;
                }
                if (gr_coun || gr_noli) /* Not listing each line */
                  continue;             /* so don't print anything now. */

                if (wild) {             /* If searching multiple files */
                    rp1 = name;         /* set pointer to filename */
                    len += (int)strlen(name) + 1;
                }
                if (gr_nums) {          /* If line numbers wanted */
                    rp2 = ckitoa(fline); /* set pointer to line number */
                }
                rp3 = line;
                if (cmd_rows > 0 && cmd_cols > 0)
                  sline += (len / cmd_cols) + 1;
#ifndef NOSPL
                if (array) {
                    char * tmpstr;
                    int tmplen;
                    if (!rp1) rp1 = "";
                    if (!rp2) rp2 = "";
                    debug(F100,"GREP adding line to array","",0);
                    debug(F110,"GREP rp1",rp1,0); /* filename */
                    debug(F110,"GREP rp2",rp2,0); /* line number in file */
                    debug(F110,"GREP rp3",rp3,0); /* the matching line */
                    /* name:lineno:line and its NUL */
                    tmplen = (int)strlen(rp1)
                        + (int)strlen(rp2)  + (int)strlen(rp3) + 3;
                    if (!(ap = grepslot(arraynum,arrayslot)) ||
                        !(tmpstr = (char *)malloc(tmplen))) {
                        printf("?Memory allocation failure\n");
                        mc = 0;
                        goto xgrep;
                    }
                    if (*rp1 && *rp2) {         /* name:lineno:line */
                        ckmakxmsg(tmpstr,tmplen,rp1,":",rp2,":",rp3,
                                 NULL,NULL,NULL,NULL,NULL,NULL,NULL);
                    } else if (*rp1) {          /* name:line */
                        ckmakmsg(tmpstr,tmplen,rp1,":",rp3,NULL);
                    } else if (*rp2) {          /* lineno:line */
                        ckmakmsg(tmpstr,tmplen,rp2,":",rp3,NULL);
                    } else {                    /* line only */
                        ckstrncpy(tmpstr,rp3,tmplen);
                    }
                    debug(F110,"GREP tmpstr",tmpstr,0);
                    if (ap[arrayslot])
                      free(ap[arrayslot]);
                    ap[arrayslot++] = tmpstr;
                } else {
#endif  /* NOSPL */
                    debug(F100,"GREP printing line","",0);
                    if (wild) {
                        if ((int)strlen(rp2))
                          fprintf(ofp,"%s%s%s%s%s\n", rp1,":",rp2,":",rp3);
                        else
                          fprintf(ofp,"%s%s%s\n", rp1,":",rp3);
                    } else {
                        if ((int)strlen(rp2))
                          fprintf(ofp,"%s%s%s\n", rp2,":",rp3);
                        else
                          fprintf(ofp,"%s\n",rp3);
                    }
                    if (sline > cmd_rows - 3) {
                        if (!askmore()) { goto xgrep; } else { sline = 0; }
                    }
#ifndef NOSPL
                }
#endif  /* NOSPL */
                debug(F100,"GREP X5","",0);
                debug(F101,"GREP X5 mc","",mc);
                debug(F101,"GREP X5 dispmode","",dispmode);
                if ((dispmode > 0) && (mc >= dispmode)) {
                    goto xgrep;
                }
            }
        }
        x = 0;
        if (gr_coun) {                  /* Show match count only */
            fprintf(ofp,"%s:%d\n",name,gcount);
            x++;
        }
        if (x > 0) {
            if (++sline > cmd_rows - 3) {
                if (!askmore()) { goto xgrep; } else { sline = 0; }
            }
        }
        bigcount += gcount;              /* Overall count */
    }
  xgrep:
#ifndef NOSPL
    if (gr_macr) {                      /* If /macro assign matches to macro */
        if (*macrodef) addmac(macroname,macrodef);
    }
/*
  ...resize array resize...
  The array was declared has having GREPARRAYSIZE elements.  This code
  resizes it to the actual number of matches found.
  - fdc, 19 March 2023
*/
    if (array && ap) {
        int i;                          /* For loop variable */
        int high = arrayslot - 1;       /* Number of results */
        int real = (a_link[arraynum] > -1) ? a_link[arraynum] : arraynum;
        ap = a_ptr[real];
        for (i = arrayslot; i <= a_dim[real]; i++)
          makestr(&(ap[i]),NULL);       /* Free unused elements */
        grepsetdim(real,ap,high);       /* Adjust dimension */
        makestr(&(ap[0]),ckitoa(high));
    }
    if (gr_coun && cv) {                /* /COUNT:blah */
        addmac(cv,ckitoa(bigcount));    /* set the variable */
        makestr(&cv,NULL);              /* free this */
    }
#endif /* NOSPL */
    if (fp) fclose(fp);                 /* close input file if still open */
    if (ofp != stdout) {                /* Close any output file */
        if (ofp) fclose(ofp);
        ofp = stdout;
    }
    return(success = mc ? 1 : 0);
}

/* Platform-independent DIRECTORY command */

static char ** dirlist = NULL;
static int ndirlist = 0;

/* This is part of a hack to allow multiple file specifications */
static VOID
freedirlist() {
    if (dirlist) {
        int i;
        for (i = 0; i < ndirlist; i++) {
            if (dirlist[i])
              free(dirlist[i]);
        }
        free((char *)dirlist);
        dirlist = NULL;
    }
    ndirlist = 0;
}

static struct keytab dirswtab[] = {     /* DIRECTORY command switches */
    { "/after",       DIR_AFT, CM_ARG },
    { "/all",         DIR_ALL, 0 },
#ifndef NOSPL
    { "/array",       DIR_ARR, CM_ARG },
#endif /* NOSPL */
    { "/ascending",   DIR_ASC, 0 },
    { "/backup",      DIR_BUP, 0 },
    { "/before",      DIR_BEF, CM_ARG },
    { "/brief",       DIR_BRF, 0 },
    { "/count",       DIR_COU, CM_ARG },
    { "/descending",  DIR_DSC, CM_INV },
    { "/directories", DIR_DIR, 0 },
    { "/dotfiles",    DIR_DOT, 0 },
    { "/englishdate", DIR_DAT, 0 },
    { "/except",      DIR_EXC, CM_ARG },
    { "/files",       DIR_FIL, 0 },
#ifdef CKSYMLINK
    { "/followlinks", DIR_LNK, 0 },
#endif /* CKSYMLINK */
    { "/heading",     DIR_HDG, 0 },
    { "/isodate",     DIR_ISO, 0 },
    { "/larger-than", DIR_LAR, CM_ARG },
    { "/message",     DIR_MSG, CM_ARG },
    { "/nobackupfiles",DIR_NOB, 0 },
    { "/nodotfiles",  DIR_NOD, 0 },
#ifdef CKSYMLINK
    { "/nofollowlinks",DIR_NLK, 0 },
#endif /* CKSYMLINK */
    { "/noheading",   DIR_NOH, 0 },
#ifdef CKSYMLINK
    { "/nolinks",     DIR_NOL, 0 },
#endif /* CKSYMLINK */
    { "/nomessage",   DIR_NOM, 0 },
#ifdef CK_TTGWSIZ
    { "/nopage",      DIR_NOP, 0 },
#endif /* CK_TTGWSIZ */
#ifdef RECURSIVE
    { "/norecursive", DIR_NOR, 0 },
#else
#ifdef VMS
    { "/norecursive", DIR_NOR, 0 },
#else
#ifdef datageneral
    { "/norecursive", DIR_NOR, 0 },
#endif /* datageneral */
#endif /* VMS */
#endif /* RECURSIVE */
    { "/nosort",      DIR_NOS, 0 },
    { "/not-after",   DIR_NAF, CM_ARG },
    { "/not-before",  DIR_NBF, CM_ARG },
    { "/not-since",   DIR_NAF, CM_INV|CM_ARG },
    { "/noxfermode",  DIR_NOT, 0 },
    { "/output",      DIR_OUT, CM_ARG },
#ifdef CK_TTGWSIZ
    { "/page",        DIR_PAG, 0 },
#endif /* CK_TTGWSIZ */
#ifdef RECURSIVE
    { "/recursive",   DIR_REC, 0 },
#else
#ifdef VMS
    { "/recursive",   DIR_REC, 0 },
#else
#ifdef datageneral
    { "/recursive",   DIR_REC, 0 },
#endif /* datageneral */
#endif /* VMS */
#endif /* RECURSIVE */
    { "/reverse",     DIR_DSC, 0 },
    { "/since",       DIR_AFT, CM_ARG|CM_INV },
    { "/smaller-than",DIR_SMA, CM_ARG },
    { "/sort",        DIR_SRT, CM_ARG },
    { "/summary",     DIR_SUM, 0 },
    { "/top",         DIR_TOP, CM_ARG },
    { "/type",        DIR_BIN, CM_ARG },
    { "/xfermode",    DIR_TYP, 0 },
    { "/verbose",     DIR_VRB, 0 },
    { "",0,0 }
};
static int ndirswtab = (sizeof(dirswtab) / sizeof(struct keytab)) - 1;

static struct keytab dirsort[] = {      /* DIRECTORY /SORT: options */
    { "date",         DIRS_DT, 0 },
    { "name",         DIRS_NM, 0 },
    { "size",         DIRS_SZ, 0 }
};
static int ndirsort = (sizeof(dirsort) / sizeof(struct keytab));

static struct keytab touchswtab[] = {   /* TOUCH command switches */
    { "/after",       DIR_AFT, CM_ARG },
    { "/all",         DIR_ALL, 0 },
    { "/backup",      DIR_BUP, 0 },
    { "/before",      DIR_BEF, CM_ARG },
    { "/count",       DIR_COU, CM_ARG },
    { "/directories", DIR_DIR, 0 },
    { "/dotfiles",    DIR_DOT, 0 },
    { "/except",      DIR_EXC, CM_ARG },
    { "/files",       DIR_FIL, 0 },
#ifdef CKSYMLINK
    { "/followlinks", DIR_LNK, 0 },
#endif /* CKSYMLINK */
    { "/larger-than", DIR_LAR, CM_ARG },
    { "/list",        DIR_VRB, 0 },
    { "/modtime",     DIR_MOD, CM_ARG },
    { "/nobackupfiles",DIR_NOB, 0 },
    { "/nodotfiles",  DIR_NOD, 0 },
#ifdef CKSYMLINK
    { "/nofollowlinks",DIR_NLK, 0 },
#endif /* CKSYMLINK */
#ifdef CKSYMLINK
    { "/nolinks",     DIR_NOL, 0 },
#endif /* CKSYMLINK */
#ifdef CK_TTGWSIZ
#endif /* CK_TTGWSIZ */
#ifdef RECURSIVE
    { "/norecursive", DIR_NOR, 0 },
#else
#ifdef VMS
    { "/norecursive", DIR_NOR, 0 },
#else
#ifdef datageneral
    { "/norecursive", DIR_NOR, 0 },
#endif /* datageneral */
#endif /* VMS */
#endif /* RECURSIVE */
    { "/not-after",   DIR_NAF, CM_ARG },
    { "/not-before",  DIR_NBF, CM_ARG },
    { "/not-since",   DIR_NAF, CM_INV|CM_ARG },
#ifdef RECURSIVE
    { "/recursive",   DIR_REC, 0 },
#else
#ifdef VMS
    { "/recursive",   DIR_REC, 0 },
#else
#ifdef datageneral
    { "/recursive",   DIR_REC, 0 },
#endif /* datageneral */
#endif /* VMS */
#endif /* RECURSIVE */
    { "/simulate",    DIR_SIM, 0 },
    { "/since",       DIR_AFT, CM_ARG|CM_INV },
    { "/smaller-than",DIR_SMA, CM_ARG },
    { "/type",        DIR_BIN, CM_ARG },
    { "/verbose",     DIR_VRB, CM_INV },
    { "",0,0 }
};
static int ntouchswtab = (sizeof(touchswtab) / sizeof(struct keytab)) - 1;

static struct keytab changeswtab[] = {  /* CHANGE command switches */
    { "/after",       DIR_AFT, CM_ARG },
    { "/backup",      DIR_BAK, CM_ARG },
    { "/before",      DIR_BEF, CM_ARG },
    { "/case",           7777, CM_ARG },
    { "/count",       DIR_COU, CM_ARG },
    { "/destination", DIR_DES, CM_ARG },
    { "/dotfiles",    DIR_DOT, 0 },
    { "/except",      DIR_EXC, CM_ARG },
    { "/larger-than", DIR_LAR, CM_ARG },
    { "/list",        DIR_VRB, 0 },
    { "/modtime",     DIR_MOD, CM_ARG },
    { "/nodotfiles",  DIR_NOD, 0 },
#ifdef RECURSIVE
    { "/norecursive", DIR_NOR, 0 },
#endif /* RECURSIVE */
    { "/not-after",   DIR_NAF, CM_ARG },
    { "/not-before",  DIR_NBF, CM_ARG },
    { "/not-since",   DIR_NAF, CM_INV|CM_ARG },
#ifdef RECURSIVE
    { "/recursive",   DIR_REC, 0 },
#endif /* RECURSIVE */
    { "/simulate",    DIR_SIM, 0 },
    { "/since",       DIR_AFT, CM_ARG|CM_INV },
    { "/smaller-than",DIR_SMA, CM_ARG },
    { "/verbose",     DIR_VRB, CM_INV },
    { "",0,0 }
};
static int nchangeswtab = (sizeof(changeswtab) / sizeof(struct keytab)) - 1;

#define CHMT_U 0                        /* CHANGE command modtime options */
#define CHMT_P 1

static struct keytab chmttab[] = {
    { "preserve",     CHMT_P, 0 },
    { "update",       CHMT_U, 0 }
};
static int nchmttab = 2;

static int dir_date = -1;               /* Option defaults (-1 means none) */
static int dir_page = -1;
static int dir_verb =  1;
static int dir_msg  = -1;
#ifdef VMS
static int dir_sort = -1;               /* Names are already sorted in VMS */
static int dir_rvrs = -1;
#else
static int dir_sort =  1;               /* Sort by default */
static int dir_rvrs =  0;               /* Not in reverse */
#endif /* VMS */
static int dir_skey = DIRS_NM;          /* By name */
#ifdef RECURSIVE
static int dir_recu = -1;
#endif /* RECURSIVE */
static int dir_mode = -1;
static int dir_show = -1;               /* Show all files by default */
int dir_dots =  -1;                     /* Except dot files */
int dir_back =  1;
int dir_head =  0;
static char * dirmsg = NULL;
static int dirmsglen = 0;

#ifndef NOSHOW
VOID
showdiropts() {
    int x = 0;
    extern int optlines;
    prtopt(&optlines,"DIRECTORY");
    if (dir_show > 0) {
        prtopt(&optlines,(dir_show == 1) ? "/FILES" :
               ((dir_show == 2) ? "/DIRECTORIES" : "/ALL"));
        x++;
    } else {
        prtopt(&optlines,"/ALL");
        x++;
    }
    if (dir_verb > -1) {
        prtopt(&optlines,dir_verb ? "/VERBOSE" : "/BRIEF");
        x++;
    }
    if (dir_page > -1) {
        prtopt(&optlines,dir_page ? "/PAGE" : "/NOPAGE");
        x++;
    }
    if (dir_date > -1) {
        prtopt(&optlines,dir_date ? "/ENGLISHDATE" : "/ISODATE");
        x++;
    }
    if (dir_dots > -1) {
        prtopt(&optlines,dir_dots ? "/DOTFILES" : "/NODOTFILES");
        x++;
    }
    if (dir_back > -1) {
        prtopt(&optlines,dir_back ? "/BACKUP" : "/NOBACKUP");
        x++;
    }
    if (dir_head > -1) {
        prtopt(&optlines,dir_head ? "/HEADING" : "/NOHEADING");
        x++;
    }
#ifdef RECURSIVE
    if (dir_recu > -1) {
        prtopt(&optlines,dir_recu ? "/RECURSIVE" : "/NORECURSIVE");
        x++;
    }
#endif /* RECURSIVE */
    if (dir_mode > -1) {
        prtopt(&optlines,dir_mode ? "/XFERMODE" : "/NOXFERMODE");
        x++;
    }
    if (dir_sort == 0) {
        x++;
        prtopt(&optlines,"/NOSORT ");
    } else if (dir_sort > 0) {
        x++;
        if (dir_skey == DIRS_NM) ws = "/SORT:NAME";
        else if (dir_skey == DIRS_SZ) ws = "/SORT:SIZE";
        else if (dir_skey == DIRS_DT) ws = "/SORT:DATE";
        prtopt(&optlines,ws);
    }
    if (dir_rvrs > -1) {
        prtopt(&optlines,dir_rvrs ? "/REVERSE" : "/ASCENDING");
        x++;
    }
    if (dir_msg > -1) {
        if (dir_msg == 0) {
            prtopt(&optlines,"/NOMESSAGE");
        } else {
            ckmakmsg(tmpbuf,TMPBUFSIZ,"/MESSAGE:{",dirmsg,"}",NULL);
            prtopt(&optlines,tmpbuf);
        }
        x++;
    }
    if (!x) prtopt(&optlines,"(no options set)");
    prtopt(&optlines,"");
}
#endif /* NOSHOW */

int
setdiropts() {                          /* Set DIRECTORY option defaults */
    int xb = -1, xv = -1, xp = -1, xd = -1, xh = -1, xf = -1;
    int xk = -1, xr = -1, xs = -1, xx = -1, xm = -1, xa = -1, xg = -1;
    int getval;
    char c;
    while (1) {
        if ((wy = cmswi(dirswtab,ndirswtab,"Switch","",xxstring)) < 0) {
            if (wy == -3)
              break;
            else
              return(wy);
        }
        c = (char)cmgbrk();
        if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
            printf("?This switch does not take an argument\n");
            return(-9);
        }
        if (!getval && (cmgkwflgs() & CM_ARG)) {
            printf("?This switch requires an argument\n");
            return(-9);
        }
        switch (wy) {
          case DIR_BRF: xv = 0; break;
          case DIR_VRB: xv = 1; break;
          case DIR_PAG: xp = 1; break;
          case DIR_NOP: xp = 0; break;
          case DIR_ISO: xd = 0; break;
          case DIR_DAT: xd = 1; break;
          case DIR_HDG: xh = 1; break;
          case DIR_NOH: xh = 0; break;
          case DIR_DOT: xf = 1; break;
          case DIR_NOD: xf = 0; break;
          case DIR_ALL: xa = 3; break;
          case DIR_DIR: xa = 2; break;
          case DIR_FIL: xa = 1; break;
          case DIR_SRT:
            wx = DIRS_NM;
            if (getval)
              if ((wx = cmkey(dirsort,ndirsort,"Sort key","name",
                              xxstring)) < 0)
                return(wx);
            xk = wx;
            xs = 1;
            break;
          case DIR_NOS: xs = 0; break;
          case DIR_ASC: xx = 0; break;
          case DIR_DSC: xx = 1; break;
          case DIR_REC: xr = 1; break;
          case DIR_NOR: xr = 0; break;
          case DIR_TYP: xm = 1; break;
          case DIR_NOT: xm = 0; break;
          case DIR_BUP: xb = 1; break;
          case DIR_NOB: xb = 0; break;
          case DIR_NOM: xg = 0; break;
          case DIR_MSG:
            if (getval)
              if ((wx = cmfld("Message to append to each line",
                             "",
                             &ws,
                             xxstring
                             )) < 0)
                return(wx);
            xg = 1;
            ckstrncpy(tmpbuf,brstrip(ws),TMPBUFSIZ);
            break;
          default:
            printf("?This option can not be set\n");
            return(-9);
        }
    }
    if ((wx = cmcfm()) < 0)              /* Get confirmation */
      return(wx);
    if (xv > -1) dir_verb = xv;         /* Confirmed, save defaults */
    if (xp > -1) dir_page = xp;
    if (xd > -1) dir_date = xd;
    if (xh > -1) dir_head = xh;
    if (xs > -1) dir_sort = xs;
    if (xk > -1) dir_skey = xk;
    if (xx > -1) dir_rvrs = xx;
    if (xf > -1) dir_dots = xf;
    if (xa > -1) dir_show = xa;
    if (xm > -1) dir_mode = xm;
    if (xb > -1) dir_back = xb;
#ifdef RECURSIVE
    if (xr > -1) dir_recu = xr;
#endif /* RECURSIVE */
    if (xg > -1) dir_msg  = xg;
    if (xg > 0)
      makestr(&dirmsg,tmpbuf);
    return(success = 1);
}

int
#ifdef CK_ANSIC
domydir( int cx )                     /* Internal DIRECTORY command */
#else
domydir(cx) int cx;
#endif /* CK_ANSIC */
{
    extern char *months[], *tempdir;
#ifdef VMS
    _PROTOTYP( char * zrelname, (char *,char *) );
    char * cdp = NULL;
#endif /* VMS */
    struct zattr xxstruct;

    int chmtopt = CHMT_U;
    char name[CKMAXPATH+1], outfile[CKMAXPATH+1], *p = NULL, c = NUL;
    char chgspec[CKMAXPATH+1];          /* CHANGE filespec as given */
    char linebuf[CKMAXPATH+CKMAXPATH+256];
    char string1[1024], string2[1024];  /* For CHANGE */
    char modtime[100];
    char * mstr = NULL, * dstr = NULL, * s2 = NULL;
    static char * cv = NULL;            /* /COUNT: variable name */
    CK_OFF_T len = (CK_OFF_T)0, nbytes = (CK_OFF_T)0;
    CK_OFF_T minsize = (CK_OFF_T)-1, maxsize = (CK_OFF_T)-1;
    long ndirs = 0, nfiles = 0, nmatches = 0;
    int verbose = 0, wild = 0, page = 0, n = 0, engdate = 0, summary = 0;
    int heading = 0, xsort = 0, reverse = 0, sortby = 0, msg = 0;
    int k, i = 0, x = 0, nx = 0, skey = 0, dlen = 0, itsadir = 0;
    int show = 3, xfermod = 0, backup = 1, rc = 0, getval = 0;
    int touch = 0;
    int change = 0;                     /* Doing CHANGE command */
    int chcase = 0;                     /* CHANGE case dependence */
    int s1len = 0;                      /* CHANGE string1 length */
    int s2len = 0;                      /* CHANGE string2 length */
    int fs = 0;
    int multiple = 0;
    int cmifn1 = 1, cmifn2 = 0;
    int dir_top = 0, dir_cou = 0;
#ifdef CKSYMLINK
    int dontshowlinks = 0;
    int dontfollowlinks = 0;
#endif /* CKSYMLINK */
    int arrayindex = -1;
    int simulate = 0;
    struct FDB sw, fi, fl;
    char dbuf[256], xbuf[32];
    int reallysort = 0;
    int changeinplace = 0;
    int changebackup = 0;
    int changes = 0;                    /* Change counter per file */
    int totalchanges = 0;               /* Change counter all files */

#ifndef NOSPL
    char array = NUL;
    char ** ap = NULL;
#endif /* NOSPL */
/*
  The switch values are static so that an early return does not leak
  them.  Each call starts with none.
*/
    static char
      * dir_aft = NULL,
      * dir_bef = NULL,
      * dir_naf = NULL,
      * dir_nbf = NULL,
      * dir_exc = NULL;
    char * xlist[16];

    debug(F101,"domydir cx","",cx);
    makestr(&dir_aft,NULL);
    makestr(&dir_bef,NULL);
    makestr(&dir_naf,NULL);
    makestr(&dir_nbf,NULL);
    makestr(&dir_exc,NULL);
    makestr(&cv,NULL);

    chgsourcedir[0] = NUL;              /* CHANGE source directory */
    chgdestdir[0] = NUL;                /* CHANGE destination directory */
    chgbackupdir[0] = NUL;              /* CHANGE backup directory */
    changeinplace = 1;                  /* CHANGE'ing files in place */
    changebackup = 0;                   /* Backing up CHANGEd files */
    changes = 0;
    totalchanges = 0;

    g_matchdot = matchdot;              /* Save global matchdot setting */
#ifdef COMMENT
    nolinks = 2;                        /* (it should already be 2) */
#endif  /* COMMENT */
    outfile[0] = NUL;                   /* No output file yet */

    modtime[0] = '\0';                  /* Initialize TOUCH /MODTIME */

    if (ofp != stdout) {                /* In case of previous interruption */
        if (ofp) fclose(ofp);
        ofp = stdout;
    }
    for (i = 0; i < 16; i++) xlist[i] = NULL;

    dir_top = 0;
    name[0] = NUL;
    freedirlist();                      /* In case not freed last time */
    page      = dir_page > -1 ? dir_page : xaskmore; /* Set option defaults */
    engdate   = dir_date > -1 ? dir_date : 0;
    verbose   = dir_verb > -1 ? dir_verb : 1;
    heading   = dir_head > -1 ? dir_head : 0;
    xsort     = dir_sort > -1 ? dir_sort : 0;
    sortby    = dir_skey > -1 ? dir_skey : 0;
    reverse   = dir_rvrs > -1 ? dir_rvrs : 0;
    msg       = dir_msg  > -1 ? dir_msg  : 0;
#ifdef UNIXOROSK
    if (dir_dots > -1) matchdot = dir_dots;
#endif /* UNIXOROSK */
    xfermod   = dir_mode > -1 ? dir_mode : 0;
    backup    = dir_back > -1 ? dir_back : 1;
#ifdef RECURSIVE
    recursive = dir_recu > -1 ? dir_recu : 0;
#endif /* RECURSIVE */
    show      = dir_show > -1 ? dir_show : 3;

    diractive = 1;                      /* This is a DIRECTORY command */

    switch (cx) {
      case XXWDIR:                      /* WDIRECTORY */
        debug(F100,"domydir WDIRECTORY","",0);
        reverse = 1;                    /* Reverse chronological order */
        xsort = 1;
        sortby = DIRS_DT;
        break;
      case XXHDIR:                      /* HDIRECTORY */
        debug(F100,"domydir HDIRECTORY","",0);
        reverse = 1;                    /* Reverse order by size */
        xsort = 1;
        sortby = DIRS_SZ;
        break;
      case XXTOUC:
        diractive = 0;                  /* This is NOT a DIRECTORY command */
        touch = 1;
        verbose = 0;
        break;
      case XXCHG:                       /* CHANGE 2013-04-18 */
        diractive = 0;                  /* This is NOT a DIRECTORY command */
        change = 1;
        verbose = 0;
    }

#ifdef CK_TTGWSIZ
#ifdef OS2
    ttgcwsz();                          /* Screen length for more-prompting */
#else /* OS2 */
    /* Check whether window size changed */
    if (ttgwsiz() > 0) {
        if (tt_rows > 0 && tt_cols > 0) {
            cmd_rows = tt_rows;
            cmd_cols = tt_cols;
        }
    }
#endif /* OS2 */
#endif /* CK_TTGWSIZ */

    cmifn1 = nolinks | 1;               /* 1 = files or directories */
    cmifn2 = 0;                         /* 0 = not directories only */

  again:

    cmfdbi(&sw,                         /* First FDB - command switches */
           _CMKEY,                      /* fcode */
           "Enter or Return to confirm the command, or\n\
 file specification, or switch",
           "",                          /* default */
           "",                          /* addtl string data */
           touch ? ntouchswtab : (change ? nchangeswtab : ndirswtab),
           4,                           /* addtl numeric data 2: 4 = cmswi */
           xxstring,                    /* Processing function */
           touch ? touchswtab : (change ? changeswtab : dirswtab),
           &fi                          /* Pointer to next FDB */
           );
    cmfdbi(&fi,                         /* 2nd FDB - filespec to match */
           _CMIFI,                      /* fcode */
           "File specification",        /* hlpmsg */
#ifdef datageneral
           "+",                         /* Default filespec is wildcard */
#else                                   /* that matches all files... */
#ifdef VMS
           "*.*",
#else
           "*",
#endif /* VMS */
#endif /* datageneral */
           "",                          /* addtl string data */
           cmifn1,
           cmifn2,                      /* 1 = only dirs; 0 files or dirs */
           xxstring,
           NULL,
           &fl
           );
    cmfdbi(&fl,                         /* Anything that doesn't match */
           _CMFLD,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           xxstring,
           NULL,
           NULL
           );
    while (1) {                         /* Parse 0 or more switches */
        x = cmfdb(&sw);                 /* Parse something */
        debug(F101,"domydir cmfdb","",x);
        if (x < 0)
          return(x);
        if (cmresult.fcode != _CMKEY)   /* Break out if not a switch */
          break;
        c = (char)cmgbrk();
        if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
            printf("?This switch does not take an argument\n");
            return(-9);
        }
        k = cmresult.nresult;
        if (!getval &&
            (cmgkwflgs() & CM_ARG) && k != DIR_TOP && k != DIR_COU) {
            printf("?This switch requires an argument\n");
            return(-9);
        }
        switch (k) {
          case DIR_COU: {
              dir_cou++;
              if (getval) {
                  if ((x = cmfld("Variable for result","",&ws,NULL)) < 0)
                    return(x);
                  makestr(&cv,ws);
              }
              break;
          }
          case DIR_BRF: verbose = 0; break;
          case DIR_VRB: verbose = 1; break;
#ifdef CK_TTGWSIZ
          case DIR_PAG: page = 1;    break;
          case DIR_NOP: page = 0;    break;
#endif /* CK_TTGWSIZ */
          case DIR_ISO: engdate = 0; break;
          case DIR_DAT: engdate = 1; break;
          case DIR_HDG: heading = 1; break;
          case DIR_NOH: heading = 0; break;
#ifdef UNIXOROSK
          case DIR_DOT: matchdot = 1; break;
          case DIR_NOD: matchdot = 0; break;
#endif /* UNIXOROSK */
          case DIR_ALL:
            show = 3;
            cmifn1 |= 1;
            cmifn2 = 0;
            goto again;
          case DIR_DIR:
            show = 2;
            cmifn1 |= 1;
            cmifn2 = 1;
            goto again;
          case DIR_FIL:
            show = 1;
            cmifn1 &= ~(1);
            cmifn2 = 0;
            goto again;
          case DIR_SRT:
            x = DIRS_NM;
            if (c == ':' || c == '=')
              if ((x = cmkey(dirsort,ndirsort,"Sort key","name",xxstring)) < 0)
                return(x);
            xsort = 1;
            sortby = x;
            break;

          case DIR_BUP: backup  = 1; fs++;   break;
          case DIR_NOB: backup  = 0; fs++;   break;

          case DIR_NOS: xsort = 0;     break;
          case DIR_ASC: reverse = 0;   break;
          case DIR_DSC: reverse = 1;   break;
#ifdef RECURSIVE
          case DIR_REC: recursive = 1; diractive = 1; break;
          case DIR_NOR: recursive = 0; diractive = 0; break;
#endif /* RECURSIVE */
          case DIR_TYP: xfermod = 1;   break;
          case DIR_NOT: xfermod = 0;   break;

#ifdef CKSYMLINK
          case DIR_LNK:                 /* Follow links */
#ifdef COMMENT
            /* A command switch shouldn't be setting a global value! */
            nolinks = 0;
#endif  /* COMMENT */
            cmifn1 &= ~(2);
            dontfollowlinks = 0;
            goto again;
          case DIR_NLK:                 /* Don't follow links */
#ifdef COMMENT
            nolinks = 2;
#endif  /* COMMENT */
            cmifn1 &= ~(2);
            dontfollowlinks = 1;
            goto again;
          case DIR_NOL:                 /* Don't show links at all */
            dontshowlinks = 1;
            goto again;
#endif /* CKSYMLINK */

          case DIR_NOM: msg     = 0;   break;
          case DIR_MSG:
            if (c == ':' || c == '=')
              if ((x = cmfld("Message to append to each line",
                             "",
                             &ws,
                             xxstring
                             )) < 0)
                return(x);
            msg = 1;
            ckstrncpy(tmpbuf,brstrip(ws),TMPBUFSIZ);
            break;

          case DIR_SMA:
          case DIR_LAR: {
              CK_OFF_T y;
              if (!getval) break;
              if ((x = cmnumw("File size in bytes","0",10,&y,xxstring)) < 0)
                return(x);
              fs++;
              show = 1;
              switch (cmresult.nresult) {
                case DIR_SMA: minsize = y; break;
                case DIR_LAR: maxsize = y; break;
              }
              break;
          }
          case DIR_TOP:
            dir_top = 10;
            if (!getval) break;
              if ((x = cmnum("How many lines to show","10",10,
                             &wy,xxstring))< 0)
                return(x);
              dir_top = wy;
              break;

#ifndef NOSPL
          case DIR_ARR:
            if (c != ':' && c != '=') {
                printf("?Array name required\n");
                return(-9);
            }
            if ((x = cmfld("Array name (a single letter will do)",
                           "",
                           &ws,
                           NULL
                           )) < 0) {
                if (x == -3) {
                    printf("?Array name required\n");
                    return(-9);
                } else
                  return(x);
            }
            if (!*ws) {
                printf("?Array name required\n");
                return(-9);
            }
            s2 = ws;
            if (*ws == CMDQ) ws++;
            if (*ws == '&') ws++;
            if (!isalpha(*ws)) {
                printf("?Bad array name - \"%s\"\n",s2);
                return(-9);
            }
            array = *ws++;
            if (isupper(array)) array = (char)tolower(array);
            if (*ws && (*ws != '[' || *(ws+1) != ']')) {
                printf("?Bad array name - \"%s\"\n",s2);
                return(-9);
            }
            break;
#endif /* NOSPL */

          case DIR_AFT:
          case DIR_BEF:
          case DIR_NAF:
          case DIR_NBF:
            if (!getval) break;
            if ((x = cmdate("File-time","",&ws,0,xxstring)) < 0) {
                if (x == -3) {
                    printf("?Date-time required\n");
                    rc = -9;
                } else
                  rc = x;
                goto xdomydir;
            }
            fs++;
            switch (k) {
              case DIR_AFT: makestr(&dir_aft,ws); break;
              case DIR_BEF: makestr(&dir_bef,ws); break;
              case DIR_NAF: makestr(&dir_naf,ws); break;
              case DIR_NBF: makestr(&dir_nbf,ws); break;
            }
            break;
          case DIR_EXC:
            if (!getval) break;
            if ((x = cmfld("Pattern","",&ws,xxstring)) < 0) {
                if (x == -3) {
                    printf("?Pattern required\n");
                    rc = -9;
                } else
                  rc = x;
                goto xdomydir;
            }
            fs++;
            makestr(&dir_exc,ws);
            break;

          case DIR_SUM:
            summary = 1;
            break;

          case DIR_BIN: {
              extern struct keytab txtbin[];
              extern int xfiletype;
              if (!getval) break;
              if ((x = cmkey(txtbin,3,"","all",xxstring)) < 0) {
                  rc = x;
                  goto xdomydir;
              }
              if (x == 2) {
                  xfiletype = -1;
              } else {
                  xfiletype = x;
                  fs = 1;
              }
              break;
          }
          case DIR_OUT:
            if ((x = cmofi("File for directory listing","",&ws,xxstring)) < 0)
              return(x);
            ckstrncpy(outfile,ws,CKMAXPATH+1);
            break;

          case DIR_SIM:                 /* TOUCH or CHANGE /SIMULATE */
            simulate = 1;
            break;

          case 7777:                    /* CASE: (CHANGE only) */
            if (change) {
                if ((x = cmkey(onoff,2,"","on",xxstring)) < 0)
                  return(x);
                chcase = x;
            }
            break;

          case DIR_MOD:                 /* TOUCH or CHANGE /MODTIME: */
            if (change) {
                if ((x = cmkey(chmttab,nchmttab,"","update",xxstring)) < 0)
                  return(x);
                chmtopt = x;
                break;
            }
            if ((x = cmdate("File modification date-time",
                            "now",&ws,0,xxstring)) < 0)
              return(x);
            ckstrncpy(modtime,brstrip(ws),100);
            break;

          case DIR_DES:                 /* CHANGE /DESTINATION:dirname */
          case DIR_BAK:                 /* CHANGE /BACKUP:dirname */
            if (change) {
                int x9;
                char * whatdir = chgdestdir;
                char * hmsg = "Directory for changed files";

                if (k == DIR_BAK) {
                    hmsg = "Directory for backing up original files";
                    whatdir = chgbackupdir;
                }
                x9 = cmdir(hmsg,"",&ws,xxstring);
                if (x9 < 0) {
                      if (x9 == -3) {
                        printf("?Parse error\n");
                        return(-9);
                    }
                    return(x9);
                }
                x9 = isdir(ws);           /* this is overkill but... */
                if (x9 < 0) {
                      if (x9 == -3) {
                        printf("?Directory name required\n");
                        return(-9);
                    }
                    return(x9);
                }
                ckstrncpy(whatdir,ws,CKMAXPATH);
                if (!isdir(whatdir)) { /* Double overkill */
                    printf("?%s is not a directory name\n",whatdir);
                    return(-9);
                }
                switch (k) {
                  case DIR_DES:         /* DESTINATION switch given */
                    changeinplace = 0;  /* Making new files */
                    break;
                  case DIR_BAK:         /* BACKUP switch given */
                    changebackup = 1;   /* Backup up original files */
                    break;
                }
            }
            break;

          default:
            printf("?Sorry, not implemented yet - \"%s\"\n", atmbuf);
            goto xdomydir;
        }
    }
    ckstrncpy(line,cmresult.sresult,LINBUFSIZ); /* Safe copy of filespec */
    ckstrncpy(chgspec,line,CKMAXPATH+1); /* Unbraced copy for CHANGE */

/* ^^^ START MULTIPLE */

    while (!touch && !change) {         /* Multiple filespecs only for DIR */
        x = cmfld("Another filespec or Enter","",&ws,xxstring);
        if (x == -3)
          break;
        if (x < 0)
          return(x);
        ckstrncat(line,",",LINBUFSIZ);
        ckstrncat(line,ws,LINBUFSIZ);
        multiple++;
    }
    ckmakmsg(tmpbuf,TMPBUFSIZ,"{",line,"}",NULL);
    ckstrncpy(line,tmpbuf,LINBUFSIZ);
    cmresult.nresult = 1;
    cmresult.fcode = _CMIFI;

/* ^^^ END MULTIPLE */

    ckstrncpy(name,line,CKMAXPATH);

    if (change) {                       /* Finish parsing CHANGE command */
        debug(F110,"CHANGE source file",line,0);
        x = cmfld("Text to be changed","",&ws,xxstring);
        if (x < 0) {
            if (x == -3) {
                printf("?You must specify the text to be changed\n");
                return(-9);
            } else {
                return(x);
            }
        }
        ws = brstrip(ws);
        s1len = ckstrncpy(string1,ws,1024);
        debug(F110,"CHANGE string1",string1,0);

        x = cmfld("Text to change it to","",&s2,xxstring);
        if (x < 0 && x != -3) return(x);
        s2 = brstrip(s2);
        s2len = ckstrncpy(string2,s2,1024);
        debug(F110,"CHANGE string2",string2,0);
    }
    if ((x = cmcfm()) < 0)              /* Get confirmation */
      return(x);
/*
  Command is TOUCH and file doesn't exist.
*/
    if (touch) {                        /* TOUCH */
        ws = line;                       /* fdc - 5 October 2022 */

        if ((cmresult.fcode == _CMIFI && zchki(ws) == (CK_OFF_T)-1)) {
            FILE * fp;
            ws = brstrip(ws);
            if (!iswild(ws)) {
                /* Given date-time, if any, else current date-time */
                dstr = ckcvtdate(modtime[0] ? modtime : "",0);
                xxstruct.date.val = dstr;
                xxstruct.date.len = (int)strlen(xxstruct.date.val);
                xxstruct.lprotect.len = 0;
                xxstruct.gprotect.len = 0;
#ifdef UNIX
                if (ws[0] == '~')
                  ws = tilde_expand(ws);
#endif  /* UNIX */
                /* the IF condition was added 2013-04-15 */

                if (zchki(ws) < 0) {     /* If file doesn't already exist... */
                    fp = fopen(ws,"w");  /* Create it */
                    if (!fp) {
                        printf("?TOUCH %s: %s\n",ws,ck_errstr());
                        rc = -9;
                        goto xdomydir;
                    }
                    fclose(fp);
                }
                debug(F110,"TOUCH CREATE NONEXISTENT",ws,0);
                if (zstime(ws,&xxstruct,0) < 0) {
                    debug(F110,"TOUCH ZSTIME FAILED",ws,0);
                    printf("?TOUCH %s: %s\n",name,ck_errstr());
                    rc = -9;
                    goto xdomydir;
                }
                debug(F110,"TOUCH ZSTIME OK",xxstruct.date.val,0);
                multiple++;             /* Force new directory scan */
            }
        }
    } else
    if (cmresult.fcode != _CMIFI) {     /* Nothing matched */
        /*
          Note - this never gets executed because after the "begin
          multiple" hack above, the result is always _CMIFI).
        */
        char * m;

        if (*ws == '/')
#ifdef UNIXOROSK
          m = "does not match switch or name of accessible file";
#else
#ifdef OS2
        m = "does not match switch or name of accessible file";
#else
        m = "no switches match";
#endif /* OS2 */
#endif /* UNIXOROSX */
        else
          m = "not found or not accessible";
        printf("\"%s\" - %s\n",ws,m);
        rc = -9;
        goto xdomydir;
    }
#ifdef COMMENT
    /* This can't be right because it's based on _CMCFM */
    wild = cmresult.nresult;            /* Wildcard was given? */
    debug(F111,"domydir cmifi2",ws,wild);
#else
    wild = 0;
#endif  /* COMMENT */
    debug(F111,"domydir cmifi2",ws,wild);
    if (outfile[0]) {                   /* If an output file was specified */
        ofp = fopen(outfile,"w");       /* open it */
        if (!ofp) {
            printf("?Can't open output file %s: %s\n",outfile,ck_errstr());
            ofp = stdout;
            return(-9);
        }
        page = 0;
    }

#ifdef OS2
    if (!wild) {
        if (zchki(ws) == -2) {           /* Found a directory */
            p = ws + (int)strlen(ws) - 1; /* Yes */
            if (*p == '\\' || *p == '/')
              strcat(ws, "*");
            else if (*p == ':')
              strcat(ws, "./*");
            else
              strcat(ws, "/*");
            wild = 1;                   /* Now it's wild */
        }
    }
#else
    if (!wild) if (isdir(ws)) {          /* Is it a directory? */
        p = ws + (int)strlen(ws) - 1;     /* Yes */
#ifdef VMS
        {
            /* Convert from FOO.DIR;1 to [x.FOO] if necessary */
            char buf[CKMAXPATH+1];
            debug(F000,"domydir directory 0",ws,*p);
            if (cvtdir(ws,buf,CKMAXPATH) > 0)
              ckstrncpy(line,buf,LINBUFSIZ);
        }
#endif /* VMS */
        debug(F000,"domydir directory 1",ws,*p);
#ifdef VMS
        if (*p == ']' || *p == '>' || *p == ':')
          strcat(ws, "*.*");
#else
#ifdef datageneral
        if (*p == ':')
          strcat(ws, "+");
        else
          strcat(ws, ":+");
#else
#ifdef STRATUS
        if (*p == '>')
          strcat(ws, "*");
        else
          strcat(ws, ">*");
#endif /* STRATUS */
#endif /* datageneral */
#endif /* VMS */
        wild = 1;                       /* Now it's wild */
        debug(F000,"domydir directory 2",ws,*p);
    }
#endif /* OS2 */

#ifdef ZXREWIND
/* cmifi() already called nzxpand so we can just re-use the same list. */
    if (!multiple) {
        x = zxrewind();                 /* Rewind the list */
        debug(F111,"domydir zxrewind",ws,x);
    } else {
#endif /* ZXREWIND */
/*
  In case we gave multiple filespecs they are now in {a,b,c} list format.
  Which is a valid wildcard.  We pass it to nzxpand() to get back the list
  of files that match.  This is fine for DIRECTORY but it's not fine for
  TOUCH because we want TOUCH to see those names so it can create the files.
  So for now at least, if TOUCH is to be used to create files -- as opposed
  to changing the timestamps of existing files -- it can only do one file
  at a time.
*/
        if (!touch && !change) ws = name; /* fdc - 5 October 2022 */
        nzxopts = (show == ZX_DIRONLY) ? ZX_DIRONLY :
          (show == ZX_FILONLY ? ZX_FILONLY : 0);
        if (matchdot)  nzxopts |= ZX_MATCHDOT;
        if (recursive) nzxopts |= ZX_RECURSE;
        x = nzxpand(ws,nzxopts);             /* Expand file list */
        debug(F111,"domydir nzxpand",ws,x);
        debug(F111,"999 domydir nzxpand result",ws,x);
#ifdef ZXREWIND
    }
#endif /* ZXREWIND */

#ifndef NOSPL
    if (array) {
        int n9, xx;
        n9 = (x < 0) ? 0 : x;
        if ((xx = dclarray(array,n9)) < 0) {
            printf("?Array declaration failure\n");
            rc = -9;
            goto xdomydir;
        }
        arrayindex = xx;
        ap = a_ptr[xx];                 /* Pointer to list of elements */
        if (ap)                         /* Set element 0 to dimension */
          makestr(&(ap[0]),"0");        /* which so far is zero */
        if (n9 < 1) {                    /* No files matched, done. */
            rc = 0;
            goto xdomydir;
        }
    } else
#endif /* NOSPL */
      if (!touch && x < 1) {
#ifdef CKROOT
          extern int ckrooterr;
          if (ckrooterr)
            printf("?Off limits: %s\n",ws);
          else
#endif /* CKROOT */
            if (x == 0 && isdir(ws))
              printf("?Empty directory - \"%s\"\n", ws);
            else
              printf("?%s %s match - \"%s\"\n",
                     (x == 0) ? "No" : "Too many",
                     (show == 2) ? "directories" : "files",
                     brstrip(ws)
                     );
          rc = -9;
          goto xdomydir;
    }
    nx = x;                             /* Remember how many files */
    reallysort = xsort;
    if (nx < 2) reallysort = 0;         /* Skip sorting if none or one */
    xsort = 1;                          /* 2013-12-06 but do everything else */

    if (msg) {
        makestr(&dirmsg,tmpbuf);
        dirmsglen = (int)strlen(tmpbuf);
    }

#ifdef VMS
    cdp = zgtdir();                     /* Get current directory */
    debug(F110,"domydir VMS zgtdir",cdp,0);
#endif /* VMS */

    if (xsort && verbose) {             /* If sorting, allocate space */
        if (!(dirlist = (char **) malloc((x + 1) * sizeof(char **)))) {
            if (!quiet) {
                printf("* Warning: Failure to allocate memory for sorting.\n");
                printf("* Will proceed without sorting...\n");
            }
            xsort = 0;
        }
        debug(F101,"domydir sort malloc","",xsort);
    }

    /* Display the listing */

#ifndef NOSPL
    if (array)                          /* Storing instead of printing */
      heading = 0;
#endif /* NOSPL */

    if (heading) {                      /* If /HEADING print heading */
        zfnqfp(ws,TMPBUFSIZ,tmpbuf);
        fprintf(ofp,"\nDirectory of %s\n\n",tmpbuf);
        n += 3;
    }
    if (page > -1)                      /* Paging */
      xaskmore = page;

    if (dir_exc)                        /* Have exception list? */
      makelist(dir_exc,xlist,16);       /* Yes, convert to array */

    if (!verbose && !touch && !change) { /* /BRIEF */
        if (outfile[0]) {               /* To file  */
            int k9 = 0;
            znext(name);
            while (name[0]) {           /* One line per file */
                k9++;
                if (fs) if (fileselect(name,
                                       dir_aft,dir_bef,dir_naf,dir_nbf,
                                       minsize,maxsize,!backup,16,xlist) < 1) {
                    znext(name);
                    continue;
                }
                fprintf(ofp,"%s\n",name);
                znext(name);
            }
            if (heading)
              fprintf(ofp,"Files: %d\n\n",k9);
            rc = 1;
            goto xdomydir;
        } else {
            rc = xfilhelp(x,"","",n,0,1,
                          dir_aft,dir_bef,dir_naf,dir_nbf,
                          minsize,maxsize,!backup,16,xlist);
            if (rc < 0)
              goto xdomydir;
            if (heading && rc > 0)
              fprintf(ofp,"Files: %d\n\n",x); /* (Might scroll a line or 2) */
            rc = 1;
            goto xdomydir;
        }
    }
    ndirs = nfiles = 0L;                /* Initialize counters */
    nbytes = (CK_OFF_T)0;

    if (change) {                       /* CHANGE - check for conflicts */
        struct zfnfp * fp;
        char dbuf9[CKMAXPATH+1];
        char bbuf[CKMAXPATH+1];

        /* Source directory path */
        fp = zfnqfp(chgspec,(int)sizeof(chgsourcedir),chgsourcedir);
        if (fp) {
            if (fp->fname)              /* fname is NULL for a directory */
              chgsourcedir[fp->fname - fp->fpath] = NUL;
            debug(F110,"CHANGE source directory",chgsourcedir,0);
            if (chgdestdir[0]) {
                debug(F110,"CHANGE destination directory",chgdestdir,0);
                zfnqfp(chgdestdir,(int)sizeof(dbuf9),dbuf9);
                debug(F110,"CHANGE destination directory",dbuf9,0);
                if (!strcmp(dbuf9,chgsourcedir)) {
                    printf(
                        "?Destination and source directories are the same\n");
                    success = 0;
                    goto xdomydir;
                }
            }
            if (chgbackupdir[0]) {
                debug(F110,"CHANGE backup directory",chgbackupdir,0);
                zfnqfp(chgbackupdir,(int)sizeof(bbuf),bbuf);
                debug(F110,"CHANGE backup directory",bbuf,0);
                if (!strcmp(bbuf,chgsourcedir)) {
                    printf("?Backup and source directories are the same\n");
                    success = 0;
                    goto xdomydir;
                }
            }
            if (chgbackupdir[0] && chgdestdir[0]) {
                if (!strcmp(bbuf,dbuf9)) {
                    printf(
                        "?Backup and destination directories are the same\n");
                    success = 0;
                    goto xdomydir;
                }
            }
        }
    }
    diractive = 1;                      /* DIRECTORY command is active */
    znext(name);                        /* Get next file */
    while (name[0]) {                   /* Loop for each file */
        if (fs) if (fileselect(name,
                       dir_aft,dir_bef,dir_naf,dir_nbf,
                       minsize,maxsize,!backup,16,xlist) < 1) {
            znext(name);
            continue;
        }
        len = zgetfs(name);             /* Get file length */
        debug(F111,"domydir loop zgetfs",name,len);
#ifdef VMSORUNIX
        itsadir = zgfs_dir;             /* See if it's a directory */
#else
        itsadir = (len == (CK_OFF_T)-2 || isdir(name));
#endif /* VMSOUNIX */
        debug(F111,"domydir itsadir",name,itsadir);
        changes = 0;
        if ((itsadir && (show == 1)) || (!itsadir && (show == 2))) {
            znext(name);
            continue;
        }
        /* Get here when we know we have selected this file */

        nmatches++;
        if (itsadir) {                  /* Accumulate totals for summary */
            ndirs++;
        } else {
            nfiles++;
            nbytes += len;
        }
        dstr = NULL;                    /* File date-time string */

/* BEGIN CHANGE command */

        if (cx == XXCHG) {              /* Command was CHANGE, not DIRECTORY */
            FILE * ifp = NULL;          /* Input file pointer */
            FILE * ofp9 = NULL;          /* Output (temporary) file pointer */
            FILE * bfp = NULL;          /* Backup file pointer */
            char backupfile[CKMAXPATH+1]; /* Backup file */
            char tmpfile[CKMAXPATH];    /* Buffer for filename */
            int linebufsiz = 24575;     /* Buf size for reading file lines */
            char * linebuf9 = NULL;      /* Input file buffer */
            char * lbp = NULL;          /* and pointer to it */
            char * newbuf = NULL;       /* Output file buffer */
            char * nbp = NULL;          /* and pointer */
            int bufleft = 0;            /* Space left in newbuf */
            int j, k9, x9;                /* Workers */
            int failed = 0;             /* Search string not found */

            changes = 0;                /* Change counter */
            k9 = 0;
            x9 = scanfile(name,NULL,nscanfile)       ;
            debug(F111,"domydir CHANGE scanfile",name,x9);
            switch (x9) {                /* Is it a text file? */
              case FT_7BIT: k9++; break;
              case FT_UTF8: k9++; break;
              case FT_UCS2: k9++; break;
              case FT_8BIT: k9++; break;
              case FT_TEXT: k9++; break;
            }
            if (!k9) {
                if (verbose)
                  printf("%s: Skipped (not a text file)\n", name);
                znext(name);
                continue;
            }
            debug(F101,"CHANGE changeinplace","",changeinplace);

#ifdef OS2ORUNIX
            {
                /*
                  Refuse to write the new copy or the backup over the input
                  file.  The check covers files in subdirectories and
                  patterns with wildcards in directory names.  CHANGE runs
                  the check before opening any output file.
                */
                char chk[CKMAXPATH+1], * p7 = name, * p6 = NULL, * d7;
                int i7;
                while (*p7++) { if (ISDIRSEP(*p7)) p6 = p7; } /* Name only */
                for (i7 = 0; i7 < 2; i7++) {
                    if (i7 == 0)
                      d7 = changeinplace ? "" : chgdestdir;
                    else
                      d7 = changebackup ? chgbackupdir : "";
                    if (!*d7)
                      continue;
                    ckstrncpy(chk,d7,CKMAXPATH);
                    if (!p6)
                      ckstrncat(chk,STRDIRSEP,CKMAXPATH);
                    ckstrncat(chk,p6 ? p6 : name,CKMAXPATH);
                    if (zcmpfn(name,chk)) {
                        printf("?%s and source directories are the same\n",
                               i7 ? "Backup" : "Destination");
                        success = 0;
                        goto xdomydir;
                    }
                }
            }
#endif /* OS2ORUNIX */

            if (changeinplace) {        /* CHANGing in place? */
                int x8 = 0;
                if (!tempdir) {         /* Need a temporary directory */
                    x8++;
                } else if (!*tempdir) {
                    x8++;
                }
/*
  It might make more sense to fall back on the current directory, or the
  directory specified in the filespec, because that one has to be writeable or
  the files could not be changed.
*/
                if (x8) {
                    printf(
    "?Temporary directory not defined, use SET TEMP-DIRECTORY to define one.\n"
                    );
                    success = 0;
                    goto xdomydir;
                }
                ckstrncpy(tmpfile,tempdir,CKMAXPATH); /* Temp directory */
                ckstrncat(tmpfile,"__x",CKMAXPATH); /* Temp filespec */
                if (simulate) {
                    /* Too much */
                    /* printf("Would create temp file %s\n",tmpfile); */
                } else {
                    ofp9 = fopen(tmpfile,"w"); /* Open temporary file */
                    debug(F110,"CHANGE in place tmpfile",tmpfile,0);
                    if (!ofp9) {
                        printf("?Can't open temporary file %s: %s\n",
                               tmpfile,ck_errstr());
                        success = 0;
                        goto xdomydir;
                    }
                }
            } else {                    /* Making a new copy of the file */
                char * p9 = name, * p2 = NULL;
                debug(F110,"CHANGE chgdestdir",chgdestdir,0);
                ckstrncpy(tmpfile,chgdestdir,CKMAXPATH);
                debug(F110,"CHANGE tmpfile",tmpfile,0);
                while (*p9++) { if (ISDIRSEP(*p9)) p2 = p9; } /* Name only */
                if (!p2) {              /* name had no slashes in it */
                    p2 = name;
                    ckstrncat(tmpfile,STRDIRSEP,CKMAXPATH);
                }
                debug(F110,"CHANGE name",p2,0);
                ckstrncat(tmpfile,p2,CKMAXPATH);
                debug(F110,"CHANGE final tmpfile",tmpfile,0);
                if (simulate) {
                    printf("Would create new file %s\n",tmpfile);
                } else {
                    debug(F110,"CHANGE /dest tmpfile",tmpfile,0);
                    ofp9 = fopen(tmpfile,"w"); /* Open temporary file */
                    if (!ofp9) {
                        printf("?Can't open destination file %s: %s\n",
                               tmpfile,ck_errstr());
                        success = 0;
                        goto xdomydir;
                    }
                }
            }
            if (changebackup) {         /* Backing up original file? */
                char * p8 = name, * p2 = NULL;
                ckstrncpy(backupfile,chgbackupdir,CKMAXPATH);
                debug(F111,"CHANGE backupfile",backupfile,1);
                while (*p8++) { if (ISDIRSEP(*p8)) p2 = p8; } /* Name only */
                if (!p2) {              /* name had no slashes in it */
                    p2 = name;
                    ckstrncat(backupfile,STRDIRSEP,CKMAXPATH);
                }
                debug(F111,"CHANGE backupfile",backupfile,2);
                ckstrncat(backupfile,p2,CKMAXPATH);
                debug(F111,"CHANGE backupfile",backupfile,3);
                if (simulate) {
                    printf("Would back up original file to %s\n",
                           backupfile);
                } else {
                    bfp = fopen(backupfile,"w"); /* Open temporary file */
                    if (!bfp) {
                        printf("?Can't open backup file %s: %s\n",
                               backupfile,ck_errstr());
                        success = 0;
                        goto xdomydir;
                    }
                }
            }
            if ((ifp = fopen(name,"r")) == NULL) { /* Open input file */
                printf("?Can't open file %s: %s\n",ws,ck_errstr());
                fclose(ofp9);
                success = 0;
                goto xdomydir;
            }
            /* Get timestamp of original file */
            debug(F101,"CHANGE timestamp changebackup","",changebackup);
            if (chmtopt == CHMT_P || changebackup) {
                debug(F110,"CHANGE file timestamp name",name,0);
                dstr = zfcdat(name);
                if (!dstr) dstr = "";
                if (!*dstr) printf("WARNING: can't get date for %s\n",name);
                debug(F110,"CHANGE file timestamp dstr",dstr,0);
                xxstruct.date.val = dstr; /* change file's modtime */
                xxstruct.date.len = (int)strlen(xxstruct.date.val);
                xxstruct.lprotect.len = 0;
                xxstruct.gprotect.len = 0;
            }
            linebuf9 = (char *) malloc(linebufsiz+1); /* Line buffer */
            if (!linebuf9) {
                printf("?Memory allocation failure\n");
                fclose(ofp9);
                fclose(ifp);
                if (bfp) fclose(bfp);
                success = 0;
                goto xdomydir;
            }
            newbuf = (char *) malloc(linebufsiz+1); /* Buffer for copy */
            if (!newbuf) {
                free(linebuf9);
                printf("?Memory allocation failure\n");
                fclose(ofp9);
                fclose(ifp);
                if (bfp) fclose(bfp);
                success = 0;
                goto xdomydir;
            }
            /* Loop through lines of each original file... */

            while (fgets(linebuf9, linebufsiz, ifp)) { /* Read a line */
                if (changebackup && !simulate) {
                    if (fputs(linebuf9, bfp) == EOF) { /* Backing up */
                        printf("?%s: Write failed - %s\n",
                               backupfile,ck_errstr());
                        failed++;
                        break;
                    }
                }
                nbp = newbuf;
                lbp = linebuf9;
                bufleft = linebufsiz;   /* Space left in newbuf */
                x9 = ckindex(string1,lbp,0,0,chcase);
                if (x9 == 0) {           /* Nothing to replace */
                    if (!simulate) {
                        if (fputs(lbp, ofp9) == EOF) {
                            printf("?%s: Write failed - %s\n",
                                   tmpfile,ck_errstr());
                            failed++;
                            break;
                        }
                    }
                } else while (1) {      /* One or maybe more occurrences */
                    changes++;          /* Count this change */
                    totalchanges++;     /* Increment total changes */
                    j = x9 + s2len - 1;  /* Size of addition to newbuf */
                    bufleft -= j;       /* Remaining space in newbuf after */
                    if (bufleft > j) {  /* If space enough */
                        char c9;
                        c9 = lbp[x9];
                        lbp[x9] = NUL;   /* Terminate for strncpy */
                        strncpy(nbp,lbp,bufleft); /* Copy this piece */
                        lbp[x9] = c9;
                        nbp += (x9 - 1); /* adjust destination pointer */
                        strncpy(nbp,string2,bufleft); /* replacement string */
                        nbp += s2len;   /* and adjust destination pointer */
                    } else {            /* Otherwise fail. */
                        failed++;
                        printf("?%s: Write failed - %s\n",tmpfile,ck_errstr());
                        break;
                    }
                    lbp += x9 + s1len - 1; /* Adjust source pointer */
                    x9 = ckindex(string1,lbp,0,0,chcase); /* Get next */
                    if (!x9) {       /* No more string1's found in this line */
                        if (!simulate) { /* Write changes */
                            if (fputs(newbuf, ofp9) == EOF) {
                                printf("?%s: Write failed - %s\n",
                                       tmpfile,ck_errstr());
                                failed++;
                                break;
                            }
                            if (*lbp) {   /* And write out last chunk if any */
                                if (fputs(lbp, ofp9) == EOF) {
                                    printf("?%s: Write failed - %s\n",
                                           tmpfile,ck_errstr());
                                    failed++;
                                    break;
                                }
                            }
                        }
                        break;
                    }
                }
            }
            fclose(ifp);                /* End... close files */
            if (!simulate) {
                if (bfp) fclose(bfp);
                fclose(ofp9);
            }
            bfp = ifp = ofp9 = NULL;
            free(linebuf9);              /* and free buffers */
            free(newbuf);
            if (simulate) {             /* Simulation run */
                if (failed) {
                    printf("Would fail: %s\n",name);
                } else if (changes) {
                    printf("Would change: %s\n",name);
                } else if (verbose) {
                    printf("Would not change: %s\n",name);
                }
                zdelet(tmpfile);
            } else if (!failed) {       /* Really changing */
                char * result = name;
                if (changes) {          /* If changes were made */
                    if (changeinplace) { /* Changing in place... */
                        x9 = zrename(tmpfile,name); /* Replace original file */
                        if (x9 < 0) {
                            printf("?Rename temporary file %s to %s failed",
                                   tmpfile, name);
                            zdelet(tmpfile); /* delete temporary file */
                            success = 0;
                            goto xdomydir;
                        }
                    } else {            /* Making new file... */
                        result = tmpfile;
                    }
                    if (chmtopt == CHMT_P) { /* If preserving file dates */
                        debug(F110,"Setting modtime",result,0);
                        if (zstime(result,&xxstruct,0) < 0) {
                            printf("?Error \
preserving original modtime: %s %s\n",
                                   result,
                                   ck_errstr()
                                   );
                            rc = -9;
                            goto xdomydir;
                        }
                    }
                    /* Change modtime of backup file unconditionally */
                    debug(F111,"CHANGE modtime",backupfile,changebackup);
                    if (changebackup) {
                        if (zstime(backupfile,&xxstruct,0) < 0) {
                            printf("?Modtime error on backup file %s: %s\n",
                                   backupfile,
                                   ck_errstr()
                                   );
                            rc = -9;
                            goto xdomydir;
                        }
                    }
                    if (verbose)
                      printf("Changed %s: %s -> %s\n",result,string1,string2);
                } else if (changeinplace) {
                    zdelet(tmpfile);    /* Delete temporary file */
                    if (changebackup) zdelet(backupfile); /* and backup */
                }
            }
            if (znext(name))            /* Get next file */
              continue;
            success = 1;                /* If none we're finished */
            goto xdomydir;
        }

/* TOUCH command... */

        if (cx == XXTOUC) {             /* Command was TOUCH, not DIRECTORY */
            /* Given date-time, if any, else current date-time */
            debug(F110,"TOUCH dstr before",dstr,0);
            dstr = ckcvtdate(modtime[0] ? modtime : "",0);
            debug(F110,"TOUCH dstr after",dstr,0);
            xxstruct.date.val = dstr;
            xxstruct.date.len = (int)strlen(xxstruct.date.val);
            xxstruct.lprotect.len = 0;
            xxstruct.gprotect.len = 0;
            if (simulate) {
                printf(" %s (%s)\n",name,dstr);
            } else {
                if (zstime(name,&xxstruct,0) < 0) {
                    printf("?TOUCH %s: %s\n",name,ck_errstr());
                    rc = -9;
                    goto xdomydir;
                }
            }
            if (!verbose || simulate) { /* No listing so just go back */
                znext(name);            /* and do next file. */
                continue;
            }
        }
        if (summary) {                  /* Summary only, no detail */
            znext(name);
            continue;
        }
/*
  NOTE: The sprintf's in this routine should be safe.  They involve
  permission strings, date/time strings, and filenames, all of which have
  known maximum lengths; none of these items is input from users.  The
  destination buffers are large enough to hold maximum sizes for any and
  all items.  NOTE 2: If command was TOUCH, dstr was already set just
  above.
*/
        if (!dstr) {                    /* Get file's modification date/time */
            dstr = zfcdat(name);
            debug(F111,"domydir zcfdat",dstr,0);
        }
        if (!dstr) dstr = "";
        {
/*
  Note that zfcdat() always returns "" or yyyymmdd hh:mm:ss, so any warnings
  about possible out-of-bounds dstr[] array refs do not apply.  This block of
  code is to stifle the warnings and also allows for any out-of-spec
  zfcdat() implementations.
*/
            int x9;
            char * p9 = "00000000 00:00:00";
            x9 = ckstrncpy(xbuf,dstr,32);
            if (x9 < 17) ckstrncpy(&xbuf[x9],p9+x9,32-x9);
            dstr = xbuf;
        }
        if (engdate) {                  /* English date requested? */
            int month, day, year, hour, minute, seconds;
            month = (dstr[4]-48)*10 + (dstr[5]-48);
            mstr  = (month > 0 && month <= 12) ? months[month-1] : "xxx";
            day   = (dstr[6]-48)*10 + (dstr[7]-48);
            year  = (((dstr[0]-48)*10 +
                      (dstr[1]-48))*10 +
                      (dstr[2]-48))*10 +
                      (dstr[3]-48);
            hour  = (dstr[9]-48)*10 + (dstr[10]-48);
            minute = (dstr[12]-48)*10 + (dstr[13]-48);
            seconds = (dstr[15]-48)*10 + (dstr[16]-48);
            sprintf(dbuf,               /* SAFE */
                    "%2d-%s-%4d %02d:%02d:%02d",
                    day,mstr,year,hour,minute,seconds
                    );
            dstr = dbuf;
        } else {                        /* ISO date */
            dbuf[0] = dstr[0];          /* yyyy */
            dbuf[1] = dstr[1];
            dbuf[2] = dstr[2];
            dbuf[3] = dstr[3];
            dbuf[4] = '-';
            dbuf[5] = dstr[4];          /* mm (numeric) */
            dbuf[6] = dstr[5];
            dbuf[7] = '-';
            dbuf[8] = dstr[6];          /* dd */
            dbuf[9] = dstr[7];
            strcpy(dbuf+10,dstr+8);     /* hh:mm:ss */
            dstr = dbuf;
        }
        dlen = (int)strlen(dbuf);            /* Length of date */
        name[CKMAXPATH] = NUL;
#ifdef CK_PERMS
#ifdef VMSORUNIX
        p = ziperm(name);               /* Get permissions */
        debug(F110,"ziperm perms",p,0);
#else
        p = zgperm(name);
        debug(F110,"zgperm perms",p,0);
#endif /* VMSORUNIX */
#else
        p = NULL;
        debug(F110,"NULL perms",p,0);
#endif /* CK_PERMS */

#ifdef VMS
        /* Get relative name to save space -- VMS fullnames are long... */
        ckstrncpy(name,zrelname(name,cdp),CKMAXPATH);
#endif /* VMS */

        if (itsadir && len < (CK_OFF_T)0) { /* Directory */
#ifdef VMS
            sprintf(linebuf,"%-22s%-10s  %s  %s",p,"<DIR>",dstr,name);
#else
            if (p)
              sprintf(linebuf,"%10s%-10s  %s  %s",p,"<DIR>",dstr,name);
            else
              sprintf(linebuf,"%-10s  %s  %s", "<DIR>", dstr, name);
#endif /* VMS */
        } else {                        /* Regular file */
#ifdef VMS
            sprintf(linebuf,"%-22s%10s  %s  %s", p, ckfstoa(len), dstr, name);
#else
            if (p)
              sprintf(linebuf,"%10s%10s  %s  %s", p, ckfstoa(len), dstr, name);
            else
              sprintf(linebuf,"%10s  %s  %s", ckfstoa(len), dstr, name);
#endif /* VMS */
        }
#ifdef UNIX
#ifdef CKSYMLINK
        if (zgfs_link) {                /* If it's a symlink */
            if (dontshowlinks) {        /* If /NOLINKS don't show it */
                znext(name);
                continue;
            }
        }
        if (zgfs_link && !dontfollowlinks) { /* Symlink and following links */
            int n9, m;                   /* Show what the link points to */
            extern char linkname[];
            n9 = (int)strlen(linebuf);
            m = (int)strlen(linkname) + n9;
            if (m < CKMAXPATH + 58)
              strcpy(linebuf+n9, " -> "); /* safe (checked) */
            if (m + 4 < CKMAXPATH - 58)
              strcpy(linebuf+n9+4, linkname); /* safe (checked) */
        } else
#endif /* CKSYMLINK */
#endif /* UNIX */
        if (xfermod) {                  /* Show transfer mode */
            int x9, y;
            char * s = "";
            y = -1;
            x9 = scanfile(name,&y,nscanfile);
            switch (x9) {
              case FT_TEXT: s = " (T)"; break;
              case FT_7BIT: s = " (T)(7BIT)"; break;
              case FT_8BIT: s = " (T)(8BIT)"; break;
#ifdef UNICODE
              case FT_UTF8: s = " (T)(UTF8)"; break;
              case FT_UCS2:
                s = y ? " (T)(UCS2LE)" : " (T)(UCS2BE)";
                break;
#endif /* UNICODE */
              case FT_BIN:  s = " (B)"; break;
            }
            if (!*s) {
                s = binary ? " (B)" : " (T)";
            }
            if (*s) {
                int n9;
                n9 = (int)strlen(linebuf);
                if (n9 + 4 < CKMAXPATH - 58)
                  strcpy(linebuf+n9, s); /* safe (checked) */
            }
        }
        if (msg && dirmsg) {
            int n9;
            n9 = (int)strlen(linebuf);
            if (n9 + dirmsglen + 2 < CKMAXPATH)
              sprintf((char *)(linebuf+n9)," %s", dirmsg); /* SAFE */
        }
        if (xsort) {            /* Sorting - save line */
            i = (int)strlen(linebuf);
            if ((ndirlist >= nx) ||
                !(dirlist[ndirlist] = (char *)malloc(i+1))) {
                printf("?Memory allocation error - try /NOSORT\n");
                rc = -9;
                goto xdomydir;
            }
            strcpy(dirlist[ndirlist],linebuf); /* safe */
            ndirlist++;
        }
        znext(name);                    /* Peek ahead to next file */
        if (!xsort) {
            if (!touch || (touch && verbose))
              fprintf(ofp,"%s\n",linebuf);
            if (page && (name[0] || heading)) { /* If /PAGE */
                if (cmd_cols > 0) {
                    int x9 = (int)strlen(linebuf);
                    int y;
                    y = (x9 % cmd_cols) ? 1 : 0;
                    n += x9 / cmd_cols + y;
                } else {
                    n++;
                }
#ifdef CK_TTGWSIZ
                if (n > (cmd_rows - 3)) { /* Do more-prompting */
                    if (!askmore()) {
                        rc = 0;
                        goto xdomydir;
                    } else {
                        n = 0;
                    }
                }
#endif /* CK_TTGWSIZ */
            }
        }
    }
    if (xsort) {
        int namepos;
        skey = 0;
#ifdef VMS
        namepos = dlen + 35;
        switch (sortby) {
          case DIRS_NM: skey = namepos; break;
          case DIRS_DT: skey = 33; break;
          case DIRS_SZ: skey = 21;
        }
#else
        if (p) {
            namepos = dlen + 24;
            switch (sortby) {
              case DIRS_NM: skey = namepos; break;
              case DIRS_DT: skey = 22; break;
              case DIRS_SZ: skey = 10;
            }
        } else {
            namepos = dlen + 14;
            switch (sortby) {
              case DIRS_NM: skey = namepos; break;
              case DIRS_DT: skey = 12; break;
              case DIRS_SZ: skey = 0;
            }
        }
#endif /* VMS */
        if (reallysort) sh_sort(dirlist,NULL,ndirlist,skey,reverse,filecase);
        if (dir_top > 0 && dir_top < ndirlist)
          ndirlist = dir_top;
        for (i = 0; i < ndirlist; i++) {
#ifndef NOSPL
            /* Storing result filenames in an array... */
            if (array) {
                char * name9;
                name9 = dirlist[i] + namepos;
                debug(F111,"domydir array",name9,nfiles);
                if (ap)
                  makestr(&(ap[i+1]),name9);
                continue;
            }
#endif /* NOSPL */
            /* Printing the result filenames, size, date, etc... */
            fprintf(ofp,"%s\n",dirlist[i]);
            if (page && (i < ndirlist -1 || heading)) { /* If /PAGE */
                if (cmd_cols > 0) {
                    int x9 = (int)strlen(dirlist[i]);
                    int y;
                    y = (x9 % cmd_cols) ? 1 : 0;
                    n += ((int)strlen(dirlist[i]) / cmd_cols) + y;
                } else {
                    n++;
                }
#ifdef CK_TTGWSIZ
                if (n > (cmd_rows - 3)) { /* Do more-prompting */
                    if (!askmore()) {
                        rc = 0;
                        goto xdomydir;
                    } else {
                        n = 0;
                    }
                }
#endif /* CK_TTGWSIZ */
            }
        }
#ifndef NOSPL
        if (array) {
            if (ap)
              makestr(&(ap[0]),ckitoa(ndirlist));
            rc = 1;
            goto xdomydir;
        }
#endif /* NOSPL */
    }
    if (heading || summary) {
#ifdef CKFLOAT
        CKFLOAT gm;
#endif /* CKFLOAT */
        fprintf(ofp,"\n%ld director%s, %ld file%s, %s byte%s",
               ndirs,
               (ndirs == 1) ? "y" : "ies",
               nfiles,
               (nfiles == 1) ? "" : "s",
               ckfstoa(nbytes),
               (nbytes == 1) ? "" : "s"
               );
#ifdef CKFLOAT
        gm = ((CKFLOAT) nbytes ) / 1000000.0;
        if (gm > 1000.0)
          fprintf(ofp," (%0.2fGB)",(gm / 1000.0));
        else if (gm >= 0.01)
          fprintf(ofp," (%0.2fMB)",gm);
#endif /* CKFLOAD */
        fprintf(ofp,"\n\n");
    } else if (dir_cou && !cv) {
        fprintf(ofp,"\n Files: %ld\n\n",nfiles);
    }
  xdomydir:
#ifndef NOSPL
    if (dir_cou && cv) {                /* /COUNT:var */
        int n9;
        n9 = totalchanges;               /* Number of changes for CHANGE */
        if (cx != XXCHG)                /* Number for files for DIRECTORY */
          n9 = (int)nfiles;
        addmac(cv,ckitoa(n9));           /* set the variable */
        makestr(&cv,NULL);              /* free this */
    }
    if (ap) {                           /* If we have a result array */
        if (a_dim[arrayindex] > nmatches) /* but it was not filled */
          a_dim[arrayindex] = (int)nmatches;   /* adjust dimension */
    }
#endif  /* NOSPL */
    if (g_matchdot > -1) {
        matchdot = g_matchdot;          /* Restore these... */
        g_matchdot = -1;
    }
    freedirlist();
    for (i = 0; i < 16; i++) {          /* Free the /EXCEPT: list */
        if (xlist[i]) free(xlist[i]);
        xlist[i] = NULL;
    }
    if (ofp != stdout) {                /* Close any output file */
        if (ofp) fclose(ofp);
        ofp = stdout;
    }
    if (rc > 0)
      success = 1;
    return(rc);
}

int
#ifdef CK_ANSIC
dodir( int cx )                         /* Do the DIRECTORY command */
#else
dodir(cx) int cx;
#endif /* CK_ANSIC */
{
#ifdef OS2
    return(domydir(cx));
#else /* OS2 */
    char *dc , *msg;

    if (nopush
#ifdef DOMYDIR                          /* Builds that domydir() by default */
        || (cx == XXDIR  || cx == XXLDIR || cx == XXWDIR ||
            cx == XXHDIR || cx == XXTOUC || cx == XXCHG )
#endif /* DOMYDIR */
        )
      return(domydir(cx));              /* Built-in directory command */

    /* Use the system's directory command. */

    msg = (cx == XXLS) ?
      "Arguments for ls" :
        "Directory and/or file specification";
    if ((wx = cmtxt(msg,"",&ws,xxstring)) < 0)
      return(wx);

    ckstrncpy(tmpbuf,ws,TMPBUFSIZ);      /* Copy the filespec */
    ws = tmpbuf;

    if ((wy = cmcfm()) < 0) return(wy);

    lp = line;
    if (!(dc = getenv("CK_DIR")))
      dc = DIRCMD;
    ckmakmsg(lp,LINBUFSIZ,dc," ",ws,NULL);
    debug(F110,"DIR",line,0);
#ifdef VMS
    conres();
#endif /* VMS */
    wx = zshcmd(line);
#ifdef VMS
    concb((char)escape);
#endif /* VMS */
    return(success = (wx < 1) ? 0 : 1);
#endif /* OS2 */
}

#ifndef NOSERVER
#ifndef NOFRILLS
/* Do the ENABLE and DISABLE commands */

int
#ifdef CK_ANSIC
doenable( int y, int x )
#else
doenable(y,x) int y, x;
#endif /* CK_ANSIC */
{
/*
  Y is a mode mask (1 = local, 2 = remote): positive to enable those
  modes, negative to disable them.  Other modes keep their setting.
*/
#define ENSET(v) (v) = (y > 0) ? ((v) | y) : ((v) & ~(-y))
#ifdef CK_LOGIN
    if (isguest)                        /* IKSD: Don't let guests */
      return(0);                        /* enable anything that's disabled */
#endif /* CK_LOGIN */
    switch (x) {
      case EN_ALL:
        ENSET(en_cwd); ENSET(en_cpy); ENSET(en_del);
        ENSET(en_dir); ENSET(en_fin); ENSET(en_get);
        ENSET(en_ren); ENSET(en_sen); ENSET(en_set);
        ENSET(en_spa); ENSET(en_typ); ENSET(en_ret);
        if (!inserver) {
            ENSET(en_who); ENSET(en_mai); ENSET(en_pri);
        }
        ENSET(en_mkd); ENSET(en_rmd);
        ENSET(en_xit);
#ifndef datageneral
        ENSET(en_bye);
#endif /* datageneral */
#ifndef NOPUSH
        if (!nopush && !inserver)
          ENSET(en_hos);
#endif /* NOPUSH */
#ifndef NOSPL
        ENSET(en_asg); ENSET(en_que);
#endif /* NOSPL */
        break;

      case EN_BYE:
#ifndef datageneral
/*
  In Data General AOS/VS Kermit can't log out its superior process.
*/
        ENSET(en_bye);
#endif /* datageneral */
        break;
      case EN_CPY:
        ENSET(en_cpy);
        break;
      case EN_CWD:
        ENSET(en_cwd);
#ifdef IKSD
        if (inserver && en_cwd == 0) {
            fnrpath = PATH_OFF;
            fnspath = PATH_OFF;
        }
#endif /* IKSD */
        break;
      case EN_DEL:                      /* Deleting of files */
        ENSET(en_del);
        break;
      case EN_DIR:
        ENSET(en_dir);
        break;
      case EN_FIN:
        ENSET(en_fin);
        break;
      case EN_GET:
        ENSET(en_get);
        break;
#ifndef NOPUSH
      case EN_HOS:
        if (!nopush)
         ENSET(en_hos);
        break;
#endif /* NOPUSH */
      case EN_REN:
        ENSET(en_ren);
        break;
      case EN_SEN:
        ENSET(en_sen);
        break;
      case EN_SET:
        ENSET(en_set);
        break;
      case EN_SPA:
        ENSET(en_spa);
        break;
      case EN_TYP:
        ENSET(en_typ);
        break;
      case EN_WHO:
        ENSET(en_who);
        break;
#ifndef NOSPL
      case EN_ASG:
        ENSET(en_asg);
        break;
      case EN_QUE:
        ENSET(en_que);
        break;
#endif /* NOSPL */
      case EN_RET:
        ENSET(en_del);
        break;
      case EN_MAI:
#ifdef CK_LOGIN
        if (isguest && y > 0) {
            printf("?Sorry, not valid for guests\n");
            return(-9);
        }
#endif /* CK_LOGIN */
        ENSET(en_mai);
        break;
      case EN_PRI:
#ifdef CK_LOGIN
        if (isguest && y > 0) {
            printf("?Sorry, not valid for guests\n");
            return(-9);
        }
#endif /* CK_LOGIN */
        ENSET(en_pri);
        break;
      case EN_MKD:
        ENSET(en_mkd);
        break;
      case EN_RMD:
        ENSET(en_rmd);
        break;
      case EN_XIT:
        ENSET(en_xit);
        break;
      case EN_ENA:
        if (y > 0 && (y & ~en_ena)) {
            printf("?Sorry, DISABLE ENABLE can not be undone\n");
            return(-9);
        }
        if (y < 0)
          en_ena_lock |= -y;            /* Disabled bits stay disabled */
        ENSET(en_ena);
        break;
      default:
        return(-2);
    }
    return(1);
}
#endif /* NOFRILLS */
#endif /* NOSERVER */

#ifndef NOFRILLS

static int del_lis = 0;
static int del_dot = 0;
static int del_hdg = 0;
static int del_pag = -1;
static int del_ask = 0;

#ifndef NOSHOW
VOID
showdelopts() {
    int x = 0;
    extern int optlines;
    prtopt(&optlines,"");
    prtopt(&optlines,"DELETE");
    if (del_ask > -1) {
        prtopt(&optlines, del_ask ? "/ASK" : "/NOASK");
        x++;
    }
#ifdef UNIXOROSK
    if (del_dot > -1) {
        prtopt(&optlines, del_dot ? "/DOTFILES" : "/NODOTFILES");
        x++;
    }
#endif /* UNIXOROSK */
    if (del_lis > -1) {
        prtopt(&optlines, del_lis ? "/LIST" : "/NOLIST");
        x++;
    }
    if (del_hdg > -1) {
        prtopt(&optlines, del_hdg ? "/HEADING" : "/NOHEADING");
        x++;
    }
#ifndef CK_TTGWSIZ
    if (del_pag > -1) {
        prtopt(&optlines, del_pag ? "/PAGE" : "/NOPAGE");
        x++;
    }
#endif /* CK_TTGWSIZ */
    if (!x) prtopt(&optlines,"(no options set)");
    prtopt(&optlines,"");
}
#endif /* NOSHOW */


int
setdelopts() {
    int x_lis = -1, x_pag = -1, x_dot = -1, x_hdg = -1, x_ask = -1;
    int getval = 0;
    char c;
    while (1) {
        if ((wy = cmswi(deltab,ndeltab,"Switch","",xxstring)) < 0) {
            if (wy == -3)
              break;
            else
              return(wy);
        }
        c = (char)cmgbrk();
        if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
            printf("?This switch does not take an argument\n");
            return(-9);
        }
        if (!getval && (cmgkwflgs() & CM_ARG)) {
            printf("?This switch requires an argument\n");
            return(-9);
        }
        switch (wy) {
          case DEL_DOT:
            x_dot = 1;
            break;
          case DEL_NOD:
            x_dot = 0;
            break;
          case DEL_HDG:
            x_hdg = 1;
            break;
          case DEL_LIS:
            x_lis = 1;
            break;
          case DEL_NOL:
            x_lis = 0;
            break;
#ifndef CK_TTGWSIZ
          case DEL_PAG:
            x_pag = 1;
            break;
          case DEL_NOP:
            x_pag = 0;
            break;
#endif /* CK_TTGWSIZ */
          case DEL_QUI:
            x_lis = 0;
            break;
          case DEL_VRB:
            x_lis = 1;
            break;
          case DEL_ASK:
            x_ask = 1;
            break;
          case DEL_NAS:
            x_ask = 0;
            break;
          default:
            printf("?Sorry, this option can not be set\n");
            return(-9);
        }
    }
    if ((wx = cmcfm()) < 0)              /* Get confirmation */
      return(wx);
    if (x_pag > -1) del_pag = x_pag;
    if (x_dot > -1) del_dot = x_dot;
    if (x_hdg > -1) del_hdg = x_hdg;
    if (x_lis > -1) del_lis = x_lis;
    if (x_ask > -1) del_ask = x_ask;
    return(success = 1);
}

#ifdef OS2
static char ** xmtchs = NULL;
static int xmtchn = 0;
#endif /* OS2 */

int
dodel() {                               /* DELETE */
    int i, k, x;
#ifdef VMS
    int j;
#endif /* VMS */
    int fs = 0;                         /* Need to call fileselect() */
    CK_OFF_T len = 0;
    int bad = 0;
    int getval = 0, asking = 0;
    int simulate = 0, rc = 0;
    CK_OFF_T minsize = -1L, maxsize = -1L;
    int havename = 0, confirmed = 0;
    int qflag = 0;
    int summary = 0;
    int deldirs = 0;
    int deltree = 0;
    int itsadir = 0;
    int argisdir = 0;
    int xmode = -1, scan = 0, skip = 0;
#ifdef COMMENT
    int pass = 0;
#endif /* COMMENT */
    char c;
    char * deldef = "";
    char safebuf[CKMAXPATH+1];
    struct FDB sw, fi, fl;
    char
      * del_aft = NULL,
      * del_bef = NULL,
      * del_naf = NULL,
      * del_nbf = NULL,
      * del_exc = NULL;
    int
      x_lis = 0,
      /* x_dot = -1, */
      x_hdg = 0;

    char * dxlist[8];

    for (i = 0; i < 8; i++) dxlist[i] = NULL;

    g_matchdot = matchdot;

    if (del_lis > -1) x_lis    = del_lis;
    if (del_dot > -1) matchdot = del_dot;
    if (del_hdg > -1) x_hdg    = del_hdg;
    if (del_pag > -1) xaskmore = del_pag;
    if (del_ask > -1) asking   = del_ask;

    diractive = 1;
    nolinks = 2;                        /* By default don't follow links */

    cmfdbi(&sw,                         /* First FDB - command switches */
           _CMKEY,                      /* fcode */
           "File specification;\n or switch",
           "",                          /* default */
           "",                          /* addtl string data */
           ndeltab,                     /* addtl numeric data 1: tbl size */
           4,                           /* addtl numeric data 2: 4 = cmswi */
           xxstring,                    /* Processing function */
           deltab,                      /* Keyword table */
           &fi                          /* Pointer to next FDB */
           );
    cmfdbi(&fl,                         /* Anything that doesn't match */
           _CMFLD,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           xxstring,
           NULL,
           NULL
           );
  again:
    cmfdbi(&fi,                         /* 2nd FDB - file to delete */
           _CMIFI,                      /* fcode */
           "File(s) to delete",         /* hlpmsg */
           deldef,                      /* default */
           "",                          /* addtl string data */
           nolinks | deldirs,           /* 0 = files, 1 = files or dirs */
           0,                           /* 1 = dirs only */
           xxstring,
           NULL,
           &fl
           );
    while (!havename && !confirmed) {
        x = cmfdb(&sw);                 /* Parse something */
        if (x < 0) {                    /* Error */
            if (x == -3)
              break;
            if (x == -2 || x == -9)
              printf("?Does not match switch or filename: \"%s\"\n",atmbuf);
            return(x);
        }
        if (cmresult.fcode != _CMKEY)   /* Break out if not a switch */
          break;
        c = (char)cmgbrk();             /* Get break character */
        if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
            printf("?This switch does not take an argument\n");
            rc = -9;
            goto xdelete;
        }
        if (!getval && (cmgkwflgs() & CM_ARG)) {
            printf("?This switch requires an argument\n");
            rc = -9;
            goto xdelete;
        }
        switch (k = cmresult.nresult) {
          case DEL_AFT:
          case DEL_BEF:
          case DEL_NAF:
          case DEL_NBF:
            if (!getval) break;
            if ((x = cmdate("File-time","",&ws,0,xxstring)) < 0) {
                if (x == -3) {
                    printf("?Date-time required\n");
                    x = -9;
                } else
                  rc = x;
                goto xdelete;
            }
            fs++;
            deltree = 0;
            switch (k) {
              case DEL_AFT: makestr(&del_aft,ws); break;
              case DEL_BEF: makestr(&del_bef,ws); break;
              case DEL_NAF: makestr(&del_naf,ws); break;
              case DEL_NBF: makestr(&del_nbf,ws); break;
            }
            break;
          case DEL_DOT:
            matchdot = 1;
            break;
          case DEL_NOD:
            matchdot = 0;
            break;
          case DEL_ALL:
            fs = 0;
#ifdef VMS
            deldef = "*.*";             /* UNIX, Windows, OS/2 */
#else
#ifdef datageneral
            deldef = "+";               /* AOS/VS */
#else
            deldef = "*";               /* UNIX, Windows, OS/2, VMS... */
#endif /* datageneral */
#endif /* VMS */
            deltree = 1;
            nolinks = 2;
            matchdot = 1;
            recursive = 1;
            /* Fall through */
          case DEL_DIR:
            deldirs = 1;
            goto again;
          case DEL_EXC:
            if (!getval) break;
            if ((x = cmfld("Pattern","",&ws,xxstring)) < 0) {
                if (x == -3) {
                    printf("?Pattern required\n");
                    x = -9;
                } else
                  rc = x;
                goto xdelete;
            }
            fs++;
            deltree = 0;
            makestr(&del_exc,ws);
            break;
          case DEL_HDG:
            x_hdg = 1;
            break;
#ifdef RECURSIVE
          case DEL_REC:
            recursive = 1;
            break;
#endif /* RECURSIVE */
          case DEL_LIS:
            x_lis = 1;
            break;
          case DEL_SUM:
            summary = 1;
            x_lis = 0;
            x_hdg = 1;
            break;
          case DEL_NOL:
            x_lis = 0;
            break;
#ifndef CK_TTGWSIZ
          case DEL_PAG:
            xaskmore = 1;
            break;
          case DEL_NOP:
            xaskmore = 0;
            break;
#endif /* CK_TTGWSIZ */
          case DEL_QUI:
            qflag = 1;
            x_lis = 0;
            break;
          case DEL_VRB:
            x_lis = 1;
            break;

          case DEL_SMA:
          case DEL_LAR:
            if (!getval) break;
            if ((x = cmnum("File size in bytes","0",10,&wy,xxstring)) < 0)
              return(x);
            fs++;
            deltree = 0;
            switch (cmresult.nresult) {
              case DEL_SMA: minsize = wy; break;
              case DEL_LAR: maxsize = wy; break;
            }
            break;

          case DEL_SIM:
            simulate = 1;
            x_lis = 1;
            break;
          case DEL_ASK:
            asking = 1;
            break;
          case DEL_NAS:
            asking = 0;
            break;
          case DEL_TYP: {
              extern struct keytab txtbin[];
              if (!getval) break;
              if ((x = cmkey(txtbin,3,"","",xxstring)) < 0)
                return(x);
              if (x == 2) {             /* ALL */
                  xmode = -1;
              } else {                  /* TEXT or BINARY only */
                  xmode = x;
                  scan = 1;
              }
              break;
          }
          default:
            printf("?Not implemented yet - \"%s\"\n",atmbuf);
            return(-9);
        }
    }
    if (qflag && (cmresult.fcode == _CMFLD)) {
        if ((x = cmcfm()) < 0)
          return(x);
        else
          return(success = 0);
    }
    if (cmresult.fcode != _CMIFI) {
        if (*atmbuf) {
            CK_OFF_T x9;
            if (iswild(atmbuf) && nzxpand(atmbuf,nzxopts) == 0)
              printf("?No files match: %s\n",brstrip(atmbuf));
            else if ((x9 = zchki(atmbuf)) == -1)
              printf("?File not found: %s\n",brstrip(atmbuf));
            else if (x9 == -2)
              printf("?Not a regular file: %s\n",atmbuf);
            else
              /* printf("?Not a deletable file: %s\n",atmbuf); */
              goto tryanyway;
        } else {
            printf("?A file specification is required\n");
        }
        return(-9);
    }
  tryanyway:
    ckstrncpy(tmpbuf,cmresult.sresult,TMPBUFSIZ); /* Safe copy of filespec */
    if (deldirs) {
        ckstrncpy(safebuf,cmresult.sresult,CKMAXPATH);
#ifdef VMSORUNIX
        len = zgetfs(tmpbuf);           /* Is it a directory name? */
        argisdir = zgfs_dir;            /* Then because of how zxpand() */
        if (argisdir && zgfs_link)      /* works, we have to add it to */
          argisdir = 0;                 /* the list. */
        if (itsadir)
          len = -2;
#else
        len = zchki(tmpbuf);
        if (len < 0)
          argisdir = isdir(tmpbuf);
#endif /* VMSORUNIX */
    }
    debug(F110,"DELETE file",tmpbuf,0);
    if ((x = cmcfm()) < 0)
      return(x);

#ifdef IKSD
#ifdef CK_LOGIN
    if (inserver && isguest) {
        printf("?Sorry, DELETE unavailable to guests\n");
        return(-9);
    }
#endif /* CK_LOGIN */
#endif /* IKSD */

#ifndef OS2ORUNIX
    if (simulate) {
        printf("?Sorry, /SIMULATE not implemented on this platform\n");
        return(-9);
    }
#endif /* OS2ORUNIX */

#ifdef COMMENT
    /* (not needed) */
    if (!iswild(tmpbuf)) {
        char *m;
        errno = 0;
        x = zchki(tmpbuf);
        if (x < 0) {
            switch (x) {
              case -2: m = "Not a regular file"; break;
              case -1: m = "File not found or not accessible"; break;
              default: m = errno ? ck_errstr() : "Can't delete";
            }
            printf("?%s: \"%s\"\n",m,tmpbuf);
            return(-9);
        }
    }
#endif /* COMMENT */

    makelist(del_exc,dxlist,8);

/* tmpbuf[] has the name - now do any needed conversions on it */

#ifdef OS2
    {   /* Lower level functions change / to \, not good for CMD.EXE. */
        char *p = tmpbuf;
        while (*p) {                    /* Change them back to \ */
            if (*p == '/') *p = '\\';
            p++;
        }
    }
#endif /* OS2 */

#ifdef VMS
    if (iswild(tmpbuf)) {
#ifdef COMMENT
        /* Does not handle '.' as version separator */
        char *p = tmpbuf;
        x = 0;
        while (*p) {
            if (*p == ';') {
                x = 1;
                break;
            } else
              p++;
        }
        if (!x) ckstrncat(tmpbuf,";*",TMPBUFSIZ);
#else
        j = 0; x = 0;                   /* for end_dot and number of dots */
        i = strlen(tmpbuf);
        if (tmpbuf[i] == ';') {
            ckstrncat(tmpbuf,"0",TMPBUFSIZ);
        } else {
            if (tmpbuf[i--] == '.')
              j++;
            for (; i >= 0; i--) {
                if (tmpbuf[i] == ';' || tmpbuf[i] == ':' ||
                    tmpbuf[i] == ']' || tmpbuf[i] == '>')
                  break;
                else if (tmpbuf[i] == '.')
                  x++;
            }
            if (tmpbuf[i] != ';') {     /* dot may have been used */
                if (j) {                /* last char is dot */
                  if (x)                /* second is version separator */
                    ckstrncat(tmpbuf,"0",TMPBUFSIZ);
                  else                  /* 'foo.' */
                    ckstrncat(tmpbuf,";0",TMPBUFSIZ);
                } else if (x == 1)      /* lacking a version separator */
                  ckstrncat(tmpbuf,";0",TMPBUFSIZ);
                else if (x == 0)        /* x == 2 has a version */
                  ckstrncat(tmpbuf,".*;0",TMPBUFSIZ);
            }
        }
#endif /* COMMENT */
    }
#endif /* VMS */

    debug(F110,"dodel tmpbuf",tmpbuf,0); /* Filename */

#ifndef OS2ORUNIX                       /* No built-in DELETE code... */
    /* Construct system command. */
    ckmakmsg(line,LINBUFSIZ,DELCMD," ",tmpbuf,NULL);
#else
#ifdef VMS
    if (asking) {                       /* Maybe overwrite in VMS */
        if (x_lis)                      /* if options are needed... */
          ckmakmsg(line,LINBUFSIZ,DELCMD," /confirm/log ",tmpbuf,NULL);
        else
          ckmakmsg(line,LINBUFSIZ,DELCMD," /confirm ",tmpbuf,NULL);
    } else if (x_lis)
      ckmakmsg(line,LINBUFSIZ,DELCMD," /log ",tmpbuf,NULL);
    conres();
#endif /* VMS */

    debug(F110,"dodel line",line,0);
#endif /* OS2ORUNIX */

#ifdef MAC
    success = (zdelet(tmpbuf) == 0);

#else  /* !MAC ... */

#ifdef OS2ORUNIX
    {
        CK_OFF_T filespace = 0;
        int count9 = 0;
        int lines = 0;
        int n = 0;

        ws = tmpbuf;

#ifdef CK_TTGWSIZ
#ifdef OS2
        ttgcwsz();
#else /* OS2 */
        /* Check whether window size changed */
        if (ttgwsiz() > 0) {
            if (tt_rows > 0 && tt_cols > 0) {
                cmd_rows = tt_rows;
                cmd_cols = tt_cols;
            }
        }
#endif /* OS2 */
#endif /* CK_TTGWSIZ */

        if (x_hdg > 0 && !summary) {
            printf("Deleting %s...%s\n", ws, simulate ? " (SIMULATION)" : "");
            n += 2;
        }
#ifdef ZXREWIND
        wz = zxrewind();                 /* Rewind file list */
#else
        if (!deldirs)
          nzxopts = ZX_FILONLY;
        if (recursive) nzxopts |= ZX_RECURSE;
        if (matchdot)  nzxopts |= ZX_MATCHDOT;
        errno = 0;
        wz = nzxpand(ws,nzxopts);         /* Expand file list */
#endif /* ZXREWIND */
        debug(F111,"dodel",ws,wz);

        /* If deleting directories, sort in reverse order */
        /* so we delete the files first, then the directory. */

#ifdef OS2
        /* In K95, we have no mtchs array, nor any control over */
        /* the order in which znext() returns filenames, so we  */
        /* must copy the array and sort it. */
        {
            int i;
            if (xmtchs) {               /* Free previous list in case */
                debug(F101,"dodel freeing previous list","",xmtchn);
                for (i = 0; i < xmtchn; i++) /* it wasn't freed last time. */
                  if (xmtchs[i])
                    free(xmtchs[i]);
                free(xmtchs);
            }
            xmtchn = 0;
            xmtchs = (char **)malloc(wz * (sizeof(char **))); /* New one */
            if (!xmtchs) {
                printf("?Memory allocation failure\n");
                return(-9);
            }
            for (i = 0; i < wz; i++) {
                xmtchs[i] = NULL;
                znext(tmpbuf);
                if (!*tmpbuf)
                  break;
                makestr(&(xmtchs[i]),tmpbuf);
                if (!xmtchs[i]) {
                    printf("?Memory allocation failure\n");
                    xmtchn = i - 1;
                    rc = -9;
                    goto xdelete;
                }
                /* debug(F111,"dodel add",xmtchs[i],i); */
            }
            xmtchn = i;
            debug(F101,"dodel xmtchn","",xmtchn);
            sh_sort(xmtchs,NULL,wz,0,deldirs,0);
        }
#else
#ifdef UNIX
        sh_sort(mtchs,NULL,wz,0,deldirs,filecase);
#endif /* UNIX */
#endif /* OS2 */

        if (wz > 0) {
#ifdef OS2
            int ix = 0;
#endif /* OS2 */
            success = 1;
            if (x_hdg > 0)
              printf("\n");

            while (
#ifdef OS2
                   ix < xmtchn
#else
                   1
#endif /* OS2 */
                   ) {                  /* Loop for all files */
#ifdef OS2
                ckstrncpy(tmpbuf,xmtchs[ix++],TMPBUFSIZ);
#else
                znext(tmpbuf);          /* Get next file */
#endif /* OS2 */
                if (!*tmpbuf) {         /* No more */
                    if (deldirs && recursive && argisdir) {
                        ckstrncpy(tmpbuf,safebuf,TMPBUFSIZ);
                        argisdir = 0;   /* (only do this once) */
                    } else
                      break;
                }
                skip = 0;
                if (!deltree) {
                    if (fs)
                      if (fileselect(tmpbuf,
                                     del_aft,del_bef,del_naf,del_nbf,
                                     minsize,maxsize,0,8,dxlist) < 1) {
                          skip++;
                      }
                }
                if (!skip && scan && itsadir) {
                    skip++;
                }
                if (!skip && scan) {
                      switch (scanfile(tmpbuf,&wy,nscanfile)) {
                      case FT_BIN:
                        if (xmode != 1)
                          skip++;
                        break;
                      case FT_TEXT:
                      case FT_7BIT:
                      case FT_8BIT:
#ifdef UNICODE
                      case FT_UTF8:
                      case FT_UCS2:
#endif /* UNICODE */
                        if (xmode != 0)
                          skip++;
                    }
                }
                if (!skip && asking) {
                    int x9;
                    ckmakmsg(line,LINBUFSIZ," Delete ",tmpbuf,"? ",NULL);
                    x9 = getyesno(line,3);
                    switch (x9) {
                      case 0: continue;           /* no */
                      case 1: break;              /* yes */
                      case 2: goto xdelete;       /* quit */
                      case 3: asking = 0; break;  /* go */
                    }
                }
#ifdef VMSORUNIX
                len = zgetfs(tmpbuf);   /* Get length and accessibility */
                itsadir = zgfs_dir;
                if (itsadir && zgfs_link) { /* Treat links to directories */
                    itsadir = 0;        /* as regular files */
                    if (scan)           /* But not if /TYPE: was given */
                      skip++;
                }
                if (itsadir)            /* (emulate non-Unix code) */
                  len = -2;
#else
                len = zchki(tmpbuf);    /* Get accessibility */
                if (len < 0)            /* See if it's a directory */
                  itsadir = isdir(tmpbuf);
#endif /* VMSORUNIX */

                if (skip) {
#ifdef COMMENT                          /* Too verbose */
                    if (x_lis > 0) {
                        lines++;
                        printf(" %s (SKIPPED)\n",tmpbuf);
#ifdef CK_TTGWSIZ
                        if (++n > cmd_rows - 3)
                          if (!askmore()) { goto xdelete; } else { n = 0; }
#endif /* CK_TTGWSIZ */
                    }
#endif /* COMMENT */
                    continue;
                }

                debug(F111,"DELETE len",tmpbuf,len);
                if (simulate) {
                    filespace += len;
                    count9++;
                    if (x_lis > 0) {
                        lines++;
                        printf(" %s (SELECTED)\n",tmpbuf);
                        if (++n > cmd_rows - 3) {
                            int xx;
                            xx = askmore();
                            if (!xx) goto xdelete; else n = 0;
                        }
                    }
                } else if (len >= 0 || !itsadir) { /* Regular file */
                    zdelet(tmpbuf);                /* or symlink, etc... */
                    if (zchki(tmpbuf) < 0) {
                        filespace += len;
                        count9++;
                        if (x_lis > 0) {
                            lines++;
                            printf(" %s (OK)\n",tmpbuf);
                            if (++n > cmd_rows - 3) {
                              if (!askmore()) { goto xdelete; } else { n = 0; }
                            }
                        }
                    } else {
                        bad++;
                        success = 0;
                        if (x_lis > 0) {
                            lines++;
                            printf(" %s (FAILED: %s)\n",tmpbuf,ck_errstr());
                            if (++n > cmd_rows - 3) {
                              if (!askmore()) { goto xdelete; } else { n = 0; }
                            }
                        }
                    }
                } else if (/* pass > 0 && */ deldirs && itsadir) {
                    /* It's a directory */
                    if (zrmdir(tmpbuf) > -1) { /* Only works if empty */
                        count9++;
                        if (x_lis > 0) {
                            lines++;
                            printf(" %s (OK)\n",tmpbuf);
                            if (++n > cmd_rows - 3) {
                              if (!askmore()) { goto xdelete; } else { n = 0; }
                            }
                        }
                    } else {
                        success = 0;
                        if (x_lis > 0) {
                            lines++;
                            printf(" %s (FAILED: %s)\n",
                                   tmpbuf,
                                   ck_errstr());
                            if (++n > cmd_rows - 3) {
                              if (!askmore()) { goto xdelete; } else { n = 0; }
                            }
                        }
                    }
                } else if (x_lis > 0) {
                    lines++;
                    if (isdir(tmpbuf))
                      printf(" %s (FAILED: directory)\n",tmpbuf);
                    else
                      printf(" %s (FAILED: not a regular file)\n",tmpbuf);
                    if (++n > cmd_rows - 3) {
                        if (!askmore()) { goto xdelete; } else { n = 0; }
                    }
                }
            }
            if (x_hdg > 0) {
                if (lines > 0)
                  printf("\n");
                if (++n > cmd_rows - 3) {
                  if (!askmore()) { goto xdelete; } else { n = 0; }
                }
                printf("%d file%s %sdeleted, %s byte%s %sfreed%s\n",
                       count9,
                       count9 != 1 ? "s" : "",
                       simulate ? "would be " : "",
                       ckfstoa(filespace),
                       filespace != 1 ? "s" : "",
                       simulate ? "would be " : "",
                       simulate ? " (maybe)" : ""
                       );
            }
            if (!x_lis && !success && !quiet) {
                printf("?DELETE failed for %d file%s \
(use DELETE /LIST to see details)\n",
                       bad, bad == 1 ? "" : "s"
                       );
            }
        } else if (x_lis > 0) {
            if (errno)
              printf("?%s: %s\n",ck_errstr(), tmpbuf);
            else
              printf("?Can't delete: %s\n",tmpbuf);
        }
    }
#else /* OS2ORUNIX */
#ifndef VMS                             /* Others - let the system do it. */
    xsystem(line);
    x = nzxpand(tmpbuf,nzxopts);
    success = (x > 0) ? 0 : 1;
    if (x_hdg > 0)
      printf("%s - %sdeleted\n", tmpbuf, success ? "" : "not ");
#else
    if (asking)
      printf("\n");
    x = xsystem(line);                  /* zshcmd returns 1 for success */
    success = (x > 0) ? 1 : 0;
    if (x_hdg > 0 && !asking)
      printf("%s - %sdeleted\n", tmpbuf, success ? "" : "not ");
    concb((char)escape);
#endif /* VMS */
#endif /* OS2ORUNIX */
#endif /* MAC */
  xdelete:
    if (g_matchdot > -1) {
        matchdot = g_matchdot;          /* Restore these... */
        g_matchdot = -1;
    }
#ifdef OS2
    if (xmtchs) {
        int i;
        debug(F101,"dodel freeing list","",xmtchn);
        for (i = 0; i < xmtchn; i++)
          if (xmtchs[i]) free(xmtchs[i]);
        free(xmtchs);
        xmtchs = NULL;
        xmtchn = 0;
    }
#endif /* OS2 */
    debug(F101,"dodel result","",rc);
    return((rc < 0) ? rc : success);
}
#endif /* NOFRILLS */

#ifndef NOSPL                           /* The ELSE command */
_PROTOTYP( VOID pushqcmd, (char *) );

int
doelse() {
    if (!ifcmd[cmdlvl]) {
        printf("?ELSE doesn't follow IF\n");
        return(-2);
    }
#ifdef COMMENT
/*
  Wrong.  This prevents IF..ELSE IF...ELSE IF...ELSE IF...ELSE...
  from working.
*/
    ifcmd[cmdlvl] = 0;
#endif /* COMMENT */
    if (!iftest[cmdlvl]) {              /* If IF was false do ELSE part */
        if (maclvl > -1 || tlevel > -1) { /* In macro or command file */
            debug(F100,"doelse pushing","",0);
#ifndef COMMENT
            pushcmd(NULL);              /* save rest of command. */
#else
            /* This fixes certain obscure problems */
            /* but breaks many other constructions that must work. */
            pushqcmd(NULL);
#endif /* COMMENT */
        } else {                        /* If interactive, */
            cmini(ckxech);              /* just start a new command */
            printf("\n");               /* (like in MS-DOS Kermit) */
            if (pflag) prompt(xxstring);
        }
    } else {                            /* Condition is false */
        if ((wy = cmtxt("command to be ignored","",&ws,NULL)) < 0)
          return(wy);                    /* Gobble up rest of line */
    }
    return(0);
}
#endif /* NOSPL */

#ifndef NOSPL
int
doswitch() {
    char *slp, *ap;                      /* Macro argument pointer */
    int len = 0, x, y, pp = 0;
    char brbuf[3];

    /* Get variable name */

    tmpbuf[0] = NUL;
    brbuf[0] = '{';
    brbuf[1] = '}';
    brbuf[2] = NUL;

    y = cmfld("Variable name","",&ws,xxstring);
    debug(F111,"doswitch cmfld",ws,y);
    if (y < 0) {
        if (y == -3)                    /* Because brstrip() writes */
          ws = brbuf;                    /* into its argument. */
        else
          return(y);
    }
    debug(F110,"doswitch A",ws,0);
    if (!strcmp(ws,"(")) {
        pp++;
        if ((y = cmfld("Variable name","",&ws,xxstring)) < 0) {
            if (y == -3)
              ws = brbuf;
            else
              return(y);
            debug(F110,"doswitch B",ws,0);
        }
    }
    len = ckstrncpy(tmpbuf,brstrip(ws),TMPBUFSIZ);
    if (tmpbuf[0] == CMDQ) {
        if (chkvar(ws) < 1) {
            printf("?Variable name required\n");
            return(-9);
        }
    }
    if (pp > 0) {                       /* If open paren given parse closing */
        if ((y = cmfld("Closing parenthesis","",&ws,NULL)) < 0)
          return(y);
        if (strcmp(atmbuf,")")) {
            printf("?Closing parenthesis required\n");
            return(-9);
        }
    }
    slp = line;
    x = ckstrncpy(slp,"_switx ",LINBUFSIZ); /* _switx + space */
    slp += x;
    ap = slp;
    debug(F010,"SWITCH a",line,0);

#ifdef COMMENT
    x = ckmakmsg(slp,LINBUFSIZ-x,tmpbuf," ",NULL,NULL); /* name + SP */
#else
    {                                   /* variable name + SP */
        char * p = tmpbuf;
        if (len > 0) {
            if (tmpbuf[0] == '(' && tmpbuf[len-1] == ')') {
                tmpbuf[len-1] = NUL;
                p++;
            }
        }
        x = ckmakmsg(slp,LINBUFSIZ-x,"{",brstrip(p),"}"," ");
    }
#endif /* COMMENT */
    debug(F010,"SWITCH b",line,0);
    slp += x;

    /* Get body */

    if ((y = cmtxt("series of cases","",&ws,NULL)) < 0) return(y);
    if ((y = (int)strlen(ws)) < 1) return(-2);
    if (ws[0] != '{' && ws[y-1] != '}') { /* Supply braces if missing */
        ckmakmsg(tmpbuf,TMPBUFSIZ,"{ ",ws," }",NULL);
        ws = tmpbuf;
    }
    if (litcmd(&ws,&slp,(LINBUFSIZ - (int)(slp - (char *)line) - 2)) < 0) {
        printf("?Unbalanced braces\n");
        return(0);
    }
    debug(F010,"SWITCH c",line,0);

    x = mlook(mactab,"_switx",nmac);    /* Look up SWITCH macro definition */
    if (x < 0) {                        /* Not there? */
        addmmac("_switx",sw_def);       /* Put it back. */
        if ((x = mlook(mactab,"_switx",nmac)) < 0) { /* Look it up again. */
            printf("?SWITCH macro definition gone!\n"); /* Shouldn't happen. */
            return(success = 0);
        }
    }
    debug(F010,"SWITCH command",line,0); /* Execute the SWITCH macro. */
    success = dodo(x,ap,cmdstk[cmdlvl].ccflgs | CF_IMAC);
    debug(F101,"SWITCH status","",success);
    return(success);
}

int
dofor() {                               /* The FOR command. */
    int i, fx, fy, fz;                  /* loop variables */
    char *ap, *di;                      /* macro argument pointer */
    int pp = 0;                         /* Paren level */
    int mustquote = 0;

    debug(F100,"dofor entry","",0);
    for (i = 0; i < 2; i++) {
        if ((wy = cmfld("Variable name","",&ws,NULL)) < 0) {
            if (wy == -3) {
                printf("?Variable name required\n");
                return(-9);
            } else
              return(wy);
        }
        if (strcmp(ws,"("))
          break;
        pp++;
    }
#ifdef COMMENT
    if ((wy = parsevar(ws,&wx,&wz)) < 0)    /* Check variable. */
      return(wy);
#else
    if (*ws == CMDQ)                     /* If loop variable starts with */
      mustquote++;                      /* backslash, mustquote is > 0. */
#endif /* COMMENT */
    debug(F111," dofor loop variable mustquote",ws,mustquote);

    lp = line;                          /* Build a copy of the command */
    ckstrncpy(lp,"_forx ",LINBUFSIZ);
    lp += (int)strlen(line);            /* "_for" macro. */
    ap = lp;                            /* Save pointer to macro args. */

    if (*ws == CMDQ) ws++;                /* Skip past backslash if any. */
    while ((*lp++ = *ws++)) ;            /* copy it */
    lp--; *lp++ = SP;                   /* add a space */

    if ((wy = cmnum("initial value","",10,&fx,xxstring)) < 0) {
        if (wy == -3) return(-2);
        else return(wy);
    }
    debug(F101," dofor fx","",fx);
    ws = atmbuf;                         /* Copy the atom buffer */

    if ((int)strlen(ws) < 1) goto badfor;
/*
  In edit 192, we change the loop variables to be evaluated at loop entry,
  not each time through the loop.  This was required in order to allow
  \v(argc) to be used as a loop variable, or in a loop-variable expression.
  Thus, we can't have FOR loops that modify their own exit conditions by
  changing the final value or the increment.  The problem with \v(argc) was
  that it is on the macro stack; after entry into the _forx macro, it is at
  the wrong place.
*/
    sprintf(tmpbuf,"%d",fx);            /* (SAFE) Substitute actual value */
    ws = tmpbuf;
    while ((*lp++ = *ws++)) ;            /* (what they actually typed) */
    lp--; *lp++ = SP;
#ifdef DEBUG
    *lp = NUL;
    debug(F110," dofor line A",line,0);
#endif /* DEBUG */

    if ((wy = cmnum("final value","",10,&fy,xxstring)) < 0) {
        if (wy == -3) return(-2);
        else return(wy);
    }
    debug(F101," dofor loop exit value","",fy);
    ws = atmbuf;                         /* Same deal */
    if ((int)strlen(ws) < 1)
      goto badfor;

    sprintf(tmpbuf,"%d",fy);            /* SAFE */
    ws = tmpbuf;
    while ((*lp++ = *ws++)) ;
    lp--;
    *lp++ = SP;
#ifdef DEBUG
    *lp = NUL;
    debug(F110," dofor line B",line,0);
#endif /* DEBUG */

    x_ifnum = 1;                        /* Increment or parenthesis */
    di = (fx < fy) ? "1" : "-1";        /* Default increment */
    debug(F110," dofor default increment",di,0);
    if ((wy = cmnum("increment",di,10,&fz,xxstring)) < 0) {
        debug(F111," dofor increment parse failed",atmbuf,wy);
        x_ifnum = 0;
        if (wy == -3) {                  /* Premature termination */
            return(-2);
        } else if (wy == -2) {           /* Maybe closing paren */
            if (!strcmp(atmbuf,")")) {
                pp--;                   /* Count it */
                ws = di;                 /* supply default interval */
                fz = atoi(ws);
            } else                      /* Not closing paren, invalid */
              return(wy);
        } else                          /* Other error */
          return(wy);
        debug(F101," dofor default increment supplied","",fz);
    } else {                            /* Number */
        x_ifnum = 0;
        debug(F101," dofor parsed increment ok","",fz);
        ws = atmbuf;                     /* Use it */
    }
    if ((int)strlen(ws) < 1)
      goto badfor;

    sprintf(tmpbuf,"%d",fz);            /* (SAFE) Same deal */
    ws = tmpbuf;
    while ((*lp++ = *ws++)) ;
    lp--; *lp++ = SP;

#ifdef DEBUG
    *lp = NUL;
    debug(F110," dofor FOR command C",line,0);
#endif /* DEBUG */

    /* Insert the appropriate comparison operator */
    if (fz < 0)
      *lp++ = '<';
    else
      *lp++ = '>';
    *lp++ = SP;

#ifdef DEBUG
    *lp = NUL;
    debug(F110," dofor FOR command D",line,0);
#endif /* DEBUG */

    if (pp > 0) {                       /* If open paren given parse closing */
        if ((wy = cmfld("Closing parenthesis","",&ws,NULL)) < 0)
          return(wy);
        if (strcmp(atmbuf,")")) {
            printf("?Closing parenthesis required\n");
            return(-9);
        }
    }
    if ((wy = cmtxt("Command(s) to execute","",&ws,NULL)) < 0) return(wy);
    if ((wy = (int)strlen(ws)) < 1) return(-2);
    debug(F110," doif FOR body A",ws,0);
    if (ws[0] != '{' && ws[wy-1] != '}') { /* Supply braces if missing */
        ckmakmsg(tmpbuf,TMPBUFSIZ,"{ ",ws," }",NULL);
        ws = tmpbuf;
    }
    debug(F110," doif FOR body B",ws,0);
    if (litcmd(&ws,&lp,(LINBUFSIZ - (int)(lp - (char *)line) - 2)) < 0) {
        printf("?Unbalanced braces\n");
        return(0);
    }

#ifdef DEBUG
    *lp = NUL;
    debug(F110," doif FOR body C",ws,0);
#endif /* DEBUG */

#ifdef COMMENT
/* Too strict */
    if (fz == 0) {
        printf("?Zero increment not allowed\n");
        return(0);
    }
#endif /* COMMENT */
/*
  In C-Kermit 8.0 we allow bare macro names anywhere a numeric-valed variable
  could appear.  But this caused trouble for the FOR loops because the quoting
  in for_def[] assumed a \%i-style loop variable.  We account for this here in
  the if (mustquote)...else logic by invoking separate FOR macro definitions
  in the two cases.
*/
    debug(F100," dofor choosing FOR macro definition","",0);
    if (mustquote) {                    /* \%i-style loop variable */
        debug(F101," dofor choosing _forx because mustquote","",mustquote);
        wx = mlook(mactab,"_forx",nmac); /* Look up FOR macro definition */
        if (wx < 0) {                    /* Not there? */
            addmmac("_forx",for_def);   /* Put it back. */
            if ((wx = mlook(mactab,"_forx",nmac)) < 0) { /* Look it up */
                printf("?FOR macro definition gone!\n");
                return(success = 0);
            }
            debug(F110," dofor loop var is \\%x",for_def[0],0);
        }
    } else {                            /* Loop variable is a macro */
        debug(F101," dofor choosing _forz because mustquote","",mustquote);
        wx = mlook(mactab,"_forz",nmac);
        if (wx < 0) {
            addmmac("_forz",foz_def);
            if ((wx = mlook(mactab,"_forz",nmac)) < 0) {
                printf("?FOR macro definition gone!\n");
                return(success = 0);
            }
        }
        debug(F110," dofor loop var is macro",foz_def[0],0);
    }
    debug(F010," dofor final FOR body",line,0); /* Execute the FOR macro. */
    debug(F100," dofor done, chaining to dodo()...","",0);
    return(success = dodo(wx,ap,cmdstk[cmdlvl].ccflgs | CF_IMAC));

badfor:
    printf("?Incomplete FOR command\n");
    debug(F100," dofoar parse failure","",0);
    return(-2);
}
#endif /* NOSPL */

#ifndef NOSPL

/*  T O D 2 S E C  --  Convert time of day as hh:mm:ss to secs since midnite */
/*
  Call with a string hh:mm or hh:mm:ss.
  Returns a 0 to 86400 on success, or a negative number on failure.
*/
long
#ifdef CK_ANSIC
tod2sec( char * t )
#else
tod2sec(t) char * t;
#endif /* CK_ANSIC */
{
    long t2;
    long hh = 0L, mm = 0L, ss = 0L;

    if (!t) t = "";
    if (!*t)
      return(-3L);
    debug(F110,"tod2sec",t,0);

    if (isdigit(*t))                    /* Get hours from argument */
      hh = *t++ - '0';
    else
      return(-1L);
    if (isdigit(*t))
      hh = hh * 10 + *t++ - '0';
#ifdef COMMENT
    if (hh > 24L)
      return(-1L);
#endif /* COMMENT */
    if (*t == ':')
      t++;
    else if (!*t)
      goto xtod2sec;
    else
      return(-1L);

    if (isdigit(*t))                    /* Minutes */
      mm = *t++ - '0';
    else
      return(-1L);
    if (isdigit(*t))
      mm = mm * 10 + *t++ - '0';
    if (mm > 60L)
      return(-1L);
    if (*t == ':')
      t++;
    else if (!*t)
      goto xtod2sec;
    else
      return(-1L);

    if (isdigit(*t))                    /* Seconds */
      ss = *t++ - '0';
    else
      return(-1L);
    if (isdigit(*t))
      ss = ss * 10 + *t++ - '0';
    if (ss > 60L)
      return(-1L);

    if (*t > 32)                        /* No trailing junk allowed */
      return(-1L);

  xtod2sec:

    t2 = hh * 3600L + mm * 60L + ss;    /* Seconds since midnight from arg */
    debug(F101,"tod2sec t2","",t2);

    return(t2);
}

int waitinterval = 1;

#ifdef OLDWAIT
#undef OLDWAIT
#endif /* OLDWAIT */

int kbchar = NUL;

int
#ifdef CK_ANSIC
dopaus( int cx )
#else
dopaus(cx) int cx;
#endif /* CK_ANSIC */
{
    long zz;
    extern int sleepcan;

#ifdef OLDWAIT
    zz = -1L;
    x_ifnum = 1;                        /* Turn off internal complaints */
    if (cx == XXWAI)
      wy = cmnum("seconds to wait, or time of day hh:mm:ss",
                "1",10,&wx,xxstring);
    else if (cx == XXPAU)
      wy = cmnum("seconds to pause, or time of day hh:mm:ss",
                "1",10,&wx,xxstring);
    else
      wy = cmnum("milliseconds to sleep, or time of day hh:mm:ss",
                "100",10,&wx,xxstring);
    x_ifnum = 0;
    if (wy < 0) {
        if (wy == -2) {                  /* Invalid number or expression */
            char *p = tmpbuf;           /* Retrieve string from atmbuf */
            int n = TMPBUFSIZ;
            *p = NUL;
            zzstring(atmbuf,&p,&n);     /* Evaluate in case it's a variable */
            zz = tod2sec(tmpbuf);       /* Convert to secs since midnight */
            if (zz < 0L) {
                printf("?Number, expression, or time of day required\n");
                return(-9);
            } else {
                char now[32];           /* Current time */
                char *p;
                long tnow;
                p = now;
                ztime(&p);
                tnow = atol(p+11) * 3600L + atol(p+14) * 60L + atol(p+17);
                if (zz < tnow)          /* User's time before now */
                  zz += 86400L;         /* So make it tomorrow */
                zz -= tnow;             /* Seconds from now. */
            }
        } else
          return(wy);
    }
    if (wx < 0) wx = 0;
    switch (cx) {
      case XXPAU:                       /* PAUSE */
      case XXMSL:                       /* MSLEEP */
        if ((wy = cmcfm()) < 0) return(wy);
        break;
      case XXWAI:                       /* WAIT */
        wz = 0;                          /* Modem signal mask */
        while (1) {                     /* Read zero or more signal names */
            wy = cmkey(mstab,nms,"modem signal","",xxstring);
            if (wy == -3) break;         /* -3 means they typed CR */
            if (wy < 0) return(wy);       /* Other negatives are errors */
            wz |= wy;                     /* OR the bit into the signal mask */
        }
        if ((wy = cmcfm()) < 0) return(wy);
        break;

      default:                          /* Shouldn't happen */
        return(-2);
    }

/* Command is entered, now do it. */

    if (zz > -1L) {                     /* Time of day given? */
        wx = zz;
        if (zz != (long) wx) {
            printf(
"Sorry, arithmetic overflow - hh:mm:ss not usable on this platform.\n"
                   );
            return(-9);
        }
    }
    if (cx == XXMSL) {                  /* Millisecond sleep */
        msleep(zz < 0 ? wx : wx * 1000);
        return(success = 1);
    }
    if (cx == XXPAU && !sleepcan) {     /* SLEEP CANCELLATION is OFF */
        sleep(wx);
        return(success = 1);
    }

    /* WAIT, or else SLEEP with cancellation allowed... */

    do {                                /* Sleep loop */
        int mdmsig;
        if (sleepcan) {                 /* Keyboard cancellation allowed? */
            if (wy = conchk()) {         /* Did they type something? */
#ifdef COMMENT
                while (wy--) coninc(0);  /* Yes, gobble it all up */
#else
                /* There is a debate over whether PAUSE should absorb    */
                /* its cancelling character(s).  There are several       */
                /* reasons why it should gobble at least one character:  */
                /* (1) MS-DOS Kermit does it                             */
                /* (2) if not, subsequent PAUSE commands will terminate  */
                /*     immediately                                       */
                /* (3) if not, subsequent ASK commands will use it as    */
                /*     valid input.  If \13, then it will get no input   */
                /* (4) if not, then the character appears on the command */
                /*     line after all enclosing macros are complete.     */
                kbchar = coninc(0);     /* Gobble one up */
#endif /* COMMENT */
                break;                  /* And quit PAUSing or WAITing */
            }
        }
        if (cx == XXWAI) {              /* WAIT (z == modem signal mask) */
            debug(F101,"WAIT x","",wx);
            if (wz > 0) {                /* Looking for any modem signals? */
                mdmsig = ttgmdm();      /* Yes, get them */
                if (mdmsig < 0)         /* Failed */
                  return(success = 0);
                if ((mdmsig & wz) == wz)  /* Got what we wanted? */
                  return(success = 1);  /* Succeed */
            }
            if (wx == 0)                /* WAIT 0 and didn't get our signals */
              break;
        }
        sleep(1);                       /* No interrupt, sleep one second */
    } while (--wx > 0);

    if (cx == XXWAI)                    /* If WAIT and loop exhausted */
      success = (wz == 0);               /* Fail. */
    else                                /*  */
      success = (wx == 0);               /* Set SUCCESS/FAILURE for PAUSE. */
    return(success);

#else  /* New code uses chained FDBs and allows FILE waits... */

    char * m = "";                      /* Help message */
    struct FDB nu, fl;                  /* Parse function descriptor blocks */
    int filewait = 0;
    int mdmsig = 0;
    CK_OFF_T fs = 0;
    char filedate[32];

    kbchar = 0;

    switch (cx) {
      case XXWAI: m = "seconds to wait, or time of day hh:mm:ss"; break;
      case XXPAU: m = "seconds to pause, or time of day hh:mm:ss"; break;
      case XXMSL: m = "milliseconds to sleep, or time of day hh:mm:ss"; break;
    }
    zz = -1L;
    cmfdbi(&nu,
           _CMNUM,                      /* Number */
           m,                           /* Help message */
           (cx == XXMSL) ? "100" : "1", /* Default */
           "",                          /* N/A */
           0,                           /* N/A */
           0,                           /* N/A */
           xxstring,                    /* Processing function */
           NULL,                        /* N/A */
           &fl                          /* Next */
           );
    cmfdbi(&fl,                         /* Time of day */
           _CMFLD,                      /* Field */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           xxstring,                    /* processing func */
           NULL,                        /* N/A */
           NULL                         /* No next */
           );
    wx = cmfdb(&nu);                     /* Parse a number or a field */
    if (wx < 0) {
        if (wx == -3)
          wx = -2;
        return(wx);
    }
    switch (cmresult.fcode) {
      case _CMNUM:                      /* Number */
        wx = cmresult.nresult;
        break;
      case _CMFLD:                      /* Field */
        zz = tod2sec(cmresult.sresult); /* Convert to secs since midnight */
        if (zz < 0L) {
            printf("?Number, expression, or time of day required\n");
            return(-9);
        } else {
            char now[32];               /* Current time */
            char *p;
            long tnow;
            p = now;
            ztime(&p);
            tnow = atol(p+11) * 3600L + atol(p+14) * 60L + atol(p+17);
            if (zz < tnow)              /* User's time before now */
              zz += 86400L;             /* So make it tomorrow */
            zz -= tnow;         /* Seconds from now. */
        }
    }
    debug(F101,"PAUSE/WAIT/MSLEEP zz","",zz);
    switch (cx) {
      case XXPAU:                       /* PAUSE */
      case XXMSL:                       /* MSLEEP */
        if ((wy = cmcfm()) < 0) return(wy);
        break;
      case XXWAI:                       /* WAIT */
        wz = 0;                          /* Modem signal mask */
        wy = cmkey(waittab,nwaittab,"","",xxstring);
        if (wy < 0) {
            if (wy == -3) {
                if ((wy = cmcfm()) < 0)
                  return(wy);
                break;
            } else
              return(wy);
        }
        if (wy == WAIT_FIL) {            /* FILE */
            int wild = 0;
            if ((wz = cmkey(wfswi,nwfswi,"event","",xxstring)) < 0)
              return(wz);
            filewait = wz;
            if (filewait == WF_MOD || filewait == WF_DEL)
              wz = cmifi("Filename","",&ws,&wild,xxstring);
            else
              wz = cmfld("Filename","",&ws,xxstring);
            if (wz < 0)
              return(wz);
            if (wild || ((filewait == WF_CRE) && iswild(ws))) {
                printf("?Wildcards not valid here\n");
                return(-9);
            }
            ckstrncpy(tmpbuf,ws,TMPBUFSIZ);
            if ((wz = cmcfm()) < 0)
              return(wz);
            break;
        } else if (wy != WAIT_MDM) {     /* A modem signal */
            wz |= wy;                     /* OR the bit into the signal mask */
        }
        if (!filewait) {                /* Modem signals... */
            while (1) {                 /* Get zero or more signal names */
                wy = cmkey(mstab,nms,"modem signal","",xxstring);
                if (wy == -3) break;     /* -3 means they typed CR */
                if (wy < 0) return(wy);   /* Other negatives are errors */
                wz |= wy;                 /* OR the bit into the signal mask */
            }
            if ((wy = cmcfm()) < 0) return(wy);
            break;
        }
        /* Fall through */
        /* filewait is always 0 here; this is unreachable */

      default:                          /* Shouldn't happen */
        return(-2);
    } /* switch (cx) */

/* Command is entered, now do it. */

    if (zz > -1L) {                     /* Time of day given? */
        wx = (int)zz;
        if (zz != (long) wx) {
            printf(
"Sorry, arithmetic overflow - hh:mm:ss not usable on this platform.\n"
                   );
            return(-9);
        }
    }
    if (sleepcan)
      concb((char)escape);              /* Ensure single-char wakeup */

    if (cx == XXMSL) {                  /* Millisecond sleep */
        msleep(zz < 0 ? wx : wx * 1000);
        return(success = 1);
    }
    if (cx == XXPAU && !sleepcan) {     /* SLEEP CANCELLATION is OFF */
        ck_blockbegin();
        sleep(wx);
        ck_blockend();
        return(success = 1);
    }
    if (filewait) {                     /* FILE... */
        fs = zchki(tmpbuf);             /* Check if file exists */
        switch (filewait) {
          case WF_DEL:
            if (fs == -1)
              return(success = 1);
            break;
          case WF_MOD:
            if (fs == -1) {
                printf("?File does not exit: %s\n",tmpbuf);
                return(-9);
            }
            ws = zfcdat(tmpbuf);         /* Get current modification date */
            if (!ws) ws = "";
            if (ckstrncpy(filedate,ws,32) != 17) {
                printf("?Can't get modification time: %s\n",tmpbuf);
                return(-9);
            }
            break;
          case WF_CRE:
            if (fs > -1)
              return(success = 1);
            break;
        }
    }
    do {                                /* Polling loop */
        if (sleepcan) {                 /* Keyboard cancellation allowed? */
            if ((wy = conchk()) > 0) {   /* Did they type something? */
                kbchar = coninc(0);     /* Yes, get first char they typed */
                debug(F000,"WAIT kbchar","",kbchar);
#ifdef COMMENT
                while (--wy > 0)         /* Gobble the rest up */
                  coninc(0);
#endif /* COMMENT */
                return(success = 0);    /* And quit PAUSing or WAITing */
            }
        }
        if (filewait == 0) {
            if (cx == XXWAI) {          /* WAIT for modem signals */
                if (wz != 0) {
                    mdmsig = ttgmdm();  /* Get them. */
                    debug(F101,"WAIT ttgmdm","",mdmsig);
                    if (mdmsig < 0)     /* Failure to get them? */
                      return(success = 0); /* Fail. */
                    if ((mdmsig & wz) == wz) /* Got desired ones? */
                      return(success = 1); /* Succeed. */
                } else if (wx == 0)
                  return(success = 0);
            }
        } else {                        /* FILE... */
            fs = zchki(tmpbuf);         /* Get file status */
            if (filewait == WF_MOD) {   /* Wait for modification */
                if (fs == -1)           /* Failure to get status */
                  return(success = 0);  /* so WAIT fails. */
                ws = zfcdat(tmpbuf);     /* Get current modification time */
                if (!ws) ws = "";         /* And compare with the time */
                if (strcmp(ws,filedate)) /* when the WAIT started */
                  return(success = 1);
            } else if (filewait == WF_DEL) { /* Wait for deletion */
                if (fs == -1)           /* If file doesn't exist, */
                  return(success = 1);  /* succeed. */
            } else if (filewait == WF_CRE) { /* Wait for creation */
                if (fs != -1)           /* If file exists */
                  return(success = 1);  /* succeed. */
            }
        }
        if (wx < 1)                      /* SLEEP/WAIT/PAUSE 0 */
          break;
        ck_blockbegin();
        sleep(waitinterval);            /* No interrupt, sleep */
        ck_blockend();
        wx -= waitinterval;              /* Deduct sleep time */
    } while (wx > 0);

    if (cx == XXWAI)                    /* WAIT time expired */
      success = (wz == 0 && !filewait); /* Succeed if waiting for nothing */
    else                                /* For SLEEP or PAUSE, success */
      success = (wx == 0);               /* depends on whether it was */
    return(success);                    /* interrupted from the keyboard. */
#endif /* OLDWAIT */
}
#endif /* NOSPL */

#ifdef OS2ORUNIX
_PROTOTYP(int zcmpfn,(char *, char *));
#endif /* OS2ORUNIX */

#ifndef NOFRILLS
#ifdef NT
int
dolink() {
    /* Parse a file or a directory name */
    int x, z, listing = 0, havename = 0, wild = 0, rc = 1;
    struct FDB sw, fi;

    cmfdbi(&sw,                         /* 2nd FDB - optional /PAGE switch */
           _CMKEY,                      /* fcode */
           "Filename or switch",        /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           nqvswtab,                    /* addtl numeric data 1: tbl size */
           4,                           /* addtl numeric data 2: 4 = cmswi */
           xxstring,                    /* Processing function */
           qvswtab,                     /* Keyword table */
           &fi                          /* Pointer to next FDB */
           );

    cmfdbi(&fi,                         /* 1st FDB - file to type */
           _CMIFI,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           3,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           xxstring,
           NULL,
           NULL
           );

    while (!havename) {
        x = cmfdb(&sw);                 /* Parse something */
        if (x < 0)                      /* Error */
          return(x);
        switch (cmresult.fcode) {
          case _CMKEY:
            switch (cmresult.nresult) {
              case DEL_LIS:
              case DEL_VRB:
                listing = 1;
                break;
              case DEL_NOL:
              case DEL_QUI:
                listing = 0;
                break;
            }
            break;
          case _CMIFI:
            ws = cmresult.sresult;
            havename = 1;
            break;
          default:
            return(-2);
        }
    }
    wild = cmresult.nresult;            /* Source specification wild? */

    ckstrncpy(line,ws,LINBUFSIZ);        /* Make a safe copy of source name */
    ws = line;

    if (!wild)
      wild = iswild(line);

    wp = tmpbuf;                         /* Place for new name */
    if ((x = cmofi(wild ? "Target directory" : "New name",
                   "",&ws,xxstring)) < 0) { /* Get new name */
        if (x == -3) {
            printf("?%s required\n", wild ? "Target directory" : "New name");
            return(-9);
        } else return(x);
    }
    ckstrncpy(wp,ws,TMPBUFSIZ);          /* Make a safe copy of the new name */
    if ((wy = cmcfm()) < 0) return(wy);

    if (!wild) {                        /* Just one */
        if (listing) printf("%s => %s ",line,wp);
        if (zlink(line,wp) < 0) {
            if (listing) printf("(FAILED: %s\n",ck_errstr());
            rc = 0;
        } else {
            if (listing) printf("(OK)\n");
        }
        return(success = rc);
    }
    if (!isdir(wp)) {                    /* Multiple */
        printf(                         /* if target is not a directory */
"?Multiple source files not allowed if target is not a directory.\n");
        return(-9);
    }
#ifdef COMMENT
    else {                              /* Show full path of target */
        char buf[CKMAXPATH];            /* (too much) */
        if (zfnqfp(wp,CKMAXPATH,buf))
          ckstrncpy(tmpbuf,buf,TMPBUFSIZ);
    }
#endif /* COMMENT */

#ifdef VMS
    conres();                           /* Let Ctrl-C work. */
#endif /* VMS */
    debug(F110,"dolink line",line,0);

#ifdef ZXREWIND
    z = zxrewind();                     /* Rewind file list */
#else
    z = nzxpand(ws,0);                   /* Expand file list */
#endif /* ZXREWIND */
    debug(F111,"dolink p",wp,z);

#ifdef UNIX
    if (wild && z > 1)
      sh_sort(mtchs,NULL,z,0,0,filecase); /* Alphabetize the filename list */
#endif /* UNIX */

    while (z-- > 0) {
        if (!(z == 0 && !wild))
          znext(line);
        if (!line[0])
          break;
        if (listing) printf("%s => %s ",line,wp);
        if (zlink(line,wp) < 0) {
            if (listing) printf("(FAILED: %s\n",ck_errstr());
            rc = 0;
        } else {
            if (listing) printf("(OK)\n");
        }
    }
#ifdef VMS
    concb((char)escape);
#endif /* VMS */
    return(success = rc);
}
#endif /* NT */

#ifdef ZCOPY
int
docopy() {
    int x, listing = 0, nolist = 0, havename = 0, getval;
    char c;
    struct FDB sw, fi;
    int overwrite = OVW_ALWAYS;
    int targetisdir = 0;
    int targetlen = 0;
    int appending = 0;
    int preserve = 0;
    int swapping = 0;
    int fromb64 = 0;
    int tob64 = 0;
    int toscreen = 0;
    int interpret = 0;
    int wild = 0;
    int rc = 1;

    char newname[CKMAXPATH], * nm;
    nm = newname;

    cmfdbi(&sw,                         /* 1st FDB - switches */
           _CMKEY,                      /* fcode */
           "Filename or switch",        /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           ncopytab,                    /* addtl numeric data 1: tbl size */
           4,                           /* addtl numeric data 2: 4 = cmswi */
           xxstring,                    /* Processing function */
           copytab,                     /* Keyword table */
           &fi                          /* Pointer to next FDB */
           );
    cmfdbi(&fi,                         /* 2nd FDB - file to copy */
           _CMIFI,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           xxstring,
           NULL,
           NULL
           );

    while (!havename) {
        x = cmfdb(&sw);                 /* Parse something */
        if (x < 0)                      /* Error */
          return(x);
        switch (cmresult.fcode) {
          case _CMKEY:
            c = (char)cmgbrk();             /* Get break character */
            if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
                printf("?This switch does not take an argument\n");
                rc = -9;
                return(rc);
            }
            if (!getval && (cmgkwflgs() & CM_ARG)) {
                printf("?This switch requires an argument\n");
                rc = -9;
                return(rc);
            }
            switch (cmresult.nresult) {
              case DEL_LIS:
              case DEL_VRB:
                nolist = 0;
                listing = 1;
                break;
              case DEL_NOL:
              case DEL_QUI:
                nolist = 1;
                listing = 0;
                break;
              case 999:
                swapping = 1;
                break;
              case 998:
                appending = 1;
                break;
              case 995:
                preserve = 1;
                break;
              case 994:
                if ((x = cmkey(ovwtab,novwtab,
                               "When to overwrite existing destination file",
                               "",xxstring)) < 0)
                  return(x);
                overwrite = x;
                break;
#ifndef NOSPL
              case 997:
                fromb64 = 1;
                break;
              case 996:
                tob64 = 1;
                break;
#endif /* NOSPL */
#ifdef COPYINTERPRET
              case 992:
                interpret = 1;
                break;
#endif  /* COPYINTERPRET */

              case 993:
                toscreen = 1;
                break;
            }
            break;
          case _CMIFI:
            ws = cmresult.sresult;
            havename = 1;
            break;
          default:
            return(-2);
        }
    }
    wild = cmresult.nresult;
    ckstrncpy(line,ws,LINBUFSIZ);        /* Make a safe copy of source name */
    ws = line;
    wp = tmpbuf;                         /* Place for new name */

    /* Get destination name */
    /*
      Previously the default in Unix was "." but that was (literally!)
      self-destructive: it destroyed the source file!  - fdc, 20 Sep 2022
    */
    if (!toscreen) {
        x = cmofi("destination name and/or directory","",&ws,xxstring);
        if (x < 0) {
            if (x == -3) {
                printf("?Name for destination file required\n");
                return(-9);
            } else return(x);
        }
    }
    ckstrncpy(wp,ws,TMPBUFSIZ);           /* Safe copy of destination name */
    if ((wy = cmcfm()) < 0) return(wy);
    if (appending && swapping) {
        printf("?Sorry, /APPEND and /SWAP conflict\n");
        return(-9);
    }
#ifdef COMMENT
/*
  This unreasonably prevented "COPY /APPEND *.* bigfile" from concatenating
  a bunch of files into one big file.
*/
    if (appending && wild) {
        printf("?Sorry, /APPEND can be used only with single files\n");
        return(-9);
    }
#endif /* COMMENT */

    if (toscreen == 0) {
        targetisdir = isdir(wp);
        x = (int)strlen(wp);
        if (targetisdir) {
#ifdef UNIXOROSK
            if (wp[x-1] != '/') {
                ckstrncat(wp,"/",TMPBUFSIZ);
                x++;
            }
#else
#ifdef OS2
            if (wp[x-1] != '/') {
                ckstrncat(wp,"/",TMPBUFSIZ);
                x++;
            }
#else
#ifdef STRATUS
            if (wp[x-1] != '>') {
                ckstrncat(wp,">",TMPBUFSIZ);
                x++;
            }
#else
#ifdef datageneral
            if (wp[x-1] != ':') {
                ckstrncat(wp,":",TMPBUFSIZ);
                x++;
            }
#else
            if (wp[x-1] != '/') {
                ckstrncat(wp,"/",TMPBUFSIZ);
                x++;
            }
#endif /* datageneral */
#endif /* STRATUS */
#endif /* OS2 */
#endif /* UNIXOROSK */
        }
        targetlen = x;
    }
    if (!appending) {                   /* If /APPEND not given */
        if (wild && !targetisdir) {     /* No wildcards allowed */
            printf(                     /* if target is not a directory */
"?Multiple source files not allowed if target is not a directory.\n");
            return(-9);
        }
    }

#ifdef VMS
    conres();                           /* Let Ctrl-C work. */
#endif /* VMS */
    debug(F110,"docopy line",line,0);
    debug(F110,"docopy p",wp,0);
    debug(F110,"docopy nm",nm,0);

#ifdef ZXREWIND
    wz = zxrewind();                     /* Rewind file list */
#else
    wz = nzxpand(ws,0);                   /* Expand file list */
#endif /* ZXREWIND */

#ifdef UNIX
    if (wild)
      sh_sort(mtchs,NULL,wz,0,0,filecase); /* Alphabetize the filename list */
#endif /* UNIX */

#ifdef IKSD
    if (!targetisdir && zchki(wp) > -1) { /* Destination file exists? */
        if (inserver && (!ENABLED(en_del)
#ifdef CK_LOGIN
                         || isguest
#endif /* CK_LOGIN */
                         )) {
            printf("?Sorry, overwriting existing files is disabled\n");
            return(-9);
        }
    }
#endif /* IKSD */

    if (tob64 && fromb64) {             /* To and from B64 = no conversion */
        tob64 = 0;
        fromb64 = 0;
    }
    debug(F110,"COPY dest",wp,0);

    while (wz > 0) {

        znext(line);
        if (!line[0])
          break;

        errno = 0;                      /* Reset errno */

        if (targetisdir) {
            zstrip(line,&nm);
            ckmakmsg(newname,CKMAXPATH,wp,nm,NULL,NULL);
            nm = newname;
        } else {
            nm = wp;
        }
        if (overwrite) {                /* Overwrite checking? */
            if (zchki(nm) >= (CK_OFF_T)0) { /* Destination file exists? */

                char d1[20], * d2;
                char * n1 = line, * n2 = nm; /* No separator: whole name */
                int i;

                i = (int)strlen(line);       /* Isolate source filename */
                for (; i >= 0; i--) {
                    if (ISDIRSEP(line[i])) {
                        n1 = &line[i+1];
                        break;
                    }
                }
                debug(F110,"COPY n1", n1, 0);
                i = (int)strlen(nm);         /* And destination filename */
                for (; i >= 0; i--) {
                    if (ISDIRSEP(nm[i])) {
                        n2 = &nm[i+1];
                        break;
                    }
                }
                debug(F110,"COPY n2", n2, 0);
                if (!strcmp(n1,n2)) {             /* Same name? */
                    if (overwrite == OVW_NEVER) { /* Never overwrite? */
                        if (listing)              /* Skip */
                          if (listing) printf("%s => %s (SKIPPED)\n",line,nm);
                        continue;
                    }
                    ckstrncpy(d1,zfcdat(line),20); /* Source file timestamp */
                    d2 = zfcdat(nm);           /* Timestamp of dest file */
                    x = strcmp(d1,d2);         /* Compare them */
                    if (((overwrite == OVW_NEWER) && (x < 0)) ||
                        ((overwrite == OVW_OLDER) && (x > 0))) {
                        if (listing)
                          if (listing) printf("%s => %s (SKIPPED)\n",line,nm);
                        continue;
                    }
                }
            }
        }
        if (listing) printf("%s => %s ",line,nm);

        /* Straight copy */
        if (!swapping && !appending && !fromb64 && !tob64
            && !toscreen && !interpret) {
            debug(F110,"COPY zcopy",line,0);
            if ((x = zcopy(line,wp)) < 0) { /* Let zcopy() do it. */
                debug(F111,"COPY not OK",line,x);
                switch (x) {
                  case -2:
                    if (listing)
                      printf("(FAILED: Not a regular file)\n");
                    else if (!nolist)
                      printf("?Not a regular file - %s\n",line);
                    rc = 0;
                    break;
                  case -3:
                    if (listing)
                      printf("(FAILED: Not found or not accessible)\n");
                    else if (!nolist)
                      printf("?Not found or not accessible - %s\n",line);
                    rc = 0;
                    break;
                  case -4:
                    if (listing)
                      printf("(FAILED: Permission denied)\n");
                    else if (!nolist)
                      printf("?Permission denied - %s\n",line);
                    rc = 0;
                    break;
                  case -5:
                    if (listing)
                      printf("(Source and destination are the same file)\n");
                    else if (!nolist)
                      printf(
                          "?Source and destination are the same file - %s\n",
                          line
                          );
                    break;
                  case -6:
                    if (listing)
                      printf("(FAILED: Input/Output error)\n");
                    else if (!nolist)
                      printf("?Input/Output error - %s\n",line);
                    rc = 0;
                    break;
                  case -7:
                    if (listing)
                      printf("(FAILED: %s - %s)\n",wp,ck_errstr());
                    else if (!nolist)
                      printf("?%s - %s\n",ck_errstr(),wp);
                    rc = 0;
                    break;
                  default:
                    if (listing)
                      printf("(FAILED: %s)\n",ck_errstr());
                    else if (!nolist)
                      printf("?%s\n",ck_errstr());
                    rc = 0;
                }
            } else {                    /* Regular copy succeeded */
                debug(F110,"COPY OK..",newname,0);
#ifndef NOXFER
                if (preserve) {         /* Handle /PRESERVE */
                    char * pstr = "";   /* File permissions string */
                    struct zattr xx;    /* File attribute structure */
                    extern char * cksysid;

                    initattr(&xx);      /* Initialize the struct */

                    xx.systemid.val = cksysid; /* Set our system ID */
                    xx.systemid.len = (int)strlen(cksysid);
#ifdef CK_PERMS
                    pstr = zgperm(line); /* Get source file's permissions */
#endif /* CK_PERMS */
                    xx.lprotect.val = pstr;
                    xx.lprotect.len = (int)strlen(pstr);
                    xx.gprotect.len = 0;
                    xx.date.val = zfcdat(line); /* Source file's timestamp */
                    xx.date.len = (int)strlen(xx.date.val);
                    if (zstime(nm,&xx,0) < 0) {
                        printf("?COPY /PRESERVE %s: %s\n",nm,ck_errstr());
                        rc = -9;
                    }
                }
#endif  /* NOXFER */
                if (listing && rc > -1)
                  printf("(OK)\n");
            }

        } else {                        /* Special options */

            int prev, y, cx9 = 0;         /* Variables needed for them */
            int i, t;
            char ibuf[100];
            char obuf[200];
            FILE * in = NULL;
            FILE * out = NULL;

            if (toscreen) out = (FILE *)stdout;

            if ((in = fopen(line,"r")) == NULL) { /* Open input file */
                if (listing)
                  printf("(FAILED: %s)\n",ck_errstr());
                else if (!nolist)
                  printf("?%s - %s)\n",ck_errstr(),line);
                rc = 0;
                continue;
            }
            if (toscreen == 0) {
                if (targetisdir) {      /* Target is directory */
                    char * buf = NULL;  /* so append this filename to it */
                    zstrip(line,&buf);
                    wp[targetlen] = NUL;
                    if (buf)
                      ckstrncat(wp,buf,TMPBUFSIZ);
                }
#ifdef OS2ORUNIX
                if (zcmpfn(line,wp)) {   /* Input and output are same file? */
                    if (listing)
                      printf("(FAILED: Source and destination identical)\n");
                    else if (!nolist)
                      printf("?Source and destination identical - %s\n", line);
                    fclose(in);
                    rc = 0;
                    continue;
                }
#endif /* OS2ORUNIX */
            }
            if (toscreen == 0) {
                if ((out = fopen(wp, (appending ? "a" : "w"))) == NULL) {
                    fclose(in);
                    if (listing)
                      printf("(FAILED: %s - %s)\n",wp,ck_errstr());
                    else if (!nolist)
                      printf("?%s - %s\n",wp,ck_errstr());
                    rc = 0;
                    continue;
                }
            }
#ifndef NOSPL
            if (tob64) {                /* Converting to Base-64 */

                debug(F110,"COPY tob64",line,0);

                while (1) {             /* Loop... */
                    prev = cx9;
                    if ((cx9 = (int)fread(ibuf,1,54,in)) < 1) { /* EOF */
                        if (listing)
                          printf("(OK)\n");
                        break;
                    }
                    if (prev % 3) {
                        if (listing)
                          printf("(FAILED: Phase error at %d)\n",prev);
                        else if (!nolist)
                          printf("?Phase error at %d\n",prev);
                        rc = 0;
                        break;
                    }
                    if (swapping) {
                        if (cx9 & 1) {
                            if (listing)
                              printf("(FAILED: Swap error)\n");
                            else if (!nolist)
                              printf("?Swap error\n");
                            rc = 0;
                            break;
                        }
                        for (i = 0; i < cx9; i+=2) {
                            t = ibuf[i];
                            ibuf[i] = ibuf[i+1];
                            ibuf[i+1] = (char)t;
                        }
                    }
                    if ((y = b8tob64(ibuf,cx9,obuf,180)) < 0) {
                        if (listing)
                          printf("(FAILED: Encoding error)\n");
                        else if (!nolist)
                          printf("?Encoding error\n");
                        rc = 0;
                        break;
                    }
                    fprintf(out,"%s\n",obuf);
                }

            } else if (fromb64) {       /* Converting from Base 64 */

                debug(F110,"COPY fromb64",line,0);
                cx9 = 1;
                while (cx9) {
                    cx9 = (int)fread(ibuf,1,80,in);
                    if ((y = b64tob8(ibuf,cx9,obuf,80)) < 0) {
                        if (listing)
                          printf("(FAILED: Decoding error)\n");
                        else if (!nolist)
                          printf("?Decoding error\n");
                        rc = 0;
                        break;
                    }
                    if (swapping) {
                        if (cx9 & 1) {
                            if (listing)
                              printf("(FAILED: Swap error)\n");
                            else if (!nolist)
                              printf("?Swap error\n");
                            rc = 0;
                            break;
                        }
                        for (i = 0; i < y; i+=2) {
                            t = obuf[i];
                            obuf[i] = obuf[i+1];
                            obuf[i+1] = (char)t;
                        }
                    }
                    if (y > 0) {
                        if (fwrite(obuf,1,y,out) < 1) {
                            if (listing)
                              printf("(FAILED: %s - %s)\n",wp,ck_errstr());
                            else if (!nolist)
                              printf("?%s - %s\n",wp,ck_errstr());
                            rc = 0;
                            break;
                        }
                    }
                }

            } else
#endif /* NOSPL */

            if (swapping) {             /* Swapping bytes */

                CHAR c9[3];
                c9[2] = NUL;

                debug(F110,"COPY swapping",line,0);

                while (1) {
                    cx9 = (int)fread((char *)c9,1,2,in);
                    if (cx9 < 1) {
                        if (listing)
                          printf("(OK)\n");
                        break;
                    } else if (cx9 == 1) {
                        c9[1] = c9[0];
                        c9[0] = NUL;
                        printf(
                            "(WARNING: Odd byte count)");
                        if (!listing) printf("\n");
                    }
                    if (fprintf(out,"%c%c",c9[1],c9[0]) == EOF) {
                        if (listing)
                          printf("(FAILED: %s - %s)\n",wp,ck_errstr());
                        else if (!nolist)
                          printf("?%s - %s\n",wp,ck_errstr());
                        rc = 0;
                        break;
                    }
                }

            } else if (appending) {     /* Appending to target file */

                char c8;

                debug(F110,"COPY appending",line,0);

                while (1) {
                    cx9 = (int)fread(&c8,1,1,in);
                    if (cx9 < 1) {
                        if (listing)
                          printf("(OK)\n");
                        break;
                    }
                    if (fwrite(&c8,1,1,out) < 1) {
                        if (listing)
                          printf("(FAILED: %s - %s)\n",wp,ck_errstr());
                        else if (!nolist)
                          printf("?%s - %s\n",wp,ck_errstr());
                        rc = 0;
                        break;
                    }
                }
            } else if (toscreen || interpret) { /* fdc - 20220920 */
                int i9;
                int p = 0;
                int n = 0;
                int linebufsize = 2000;
                char *linebuf;
                char *xpbuf = NULL;     /* COPY /INTERPRET result */
                linebuf = malloc(linebufsize + 2);
                if (interpret)
                  xpbuf = malloc(TMPBUFSIZ);
                if (!linebuf || (interpret && !xpbuf)) {
                    printf("?Memory allocation failure\n");
                    rc = -1;
                    goto xdocopy;
                }
/*
  This is the only portable way I can think of to read a line at a time.
  getline() isn't portable.  It has to be line by line so Kermit backslash
  escapes aren't broken across lines for COPY /INTERPRET.
*/
                n = 0;
                while (1) {
                    int atend = 0;      /* End of file after a partial line */
                    if (fread(&c,1,1,in) < 1) {
                        if (p == 0)
                          break;
                        atend = 1;
                    }
                    /* LF ends a line.  CR and other bytes are data. */
                    if (atend || c == '\012') {
                        linebuf[p] = 0; /* Null-terminate the line */
#ifdef COPYINTERPRET
                        /* copy /INTERPRET - fdc 20220920 */
                        if (interpret) {
                            int zzrc = 0; /* Return code for zzstring */
                            int tmplen = TMPBUFSIZ;
                            char * newbuf = xpbuf; /* New string to create */
                            zzrc = zzstring(linebuf, &newbuf, &tmplen);
                            /* Replace original string */
                            (void) ckstrncpy(linebuf, xpbuf, linebufsize);
                        }
#endif  /* COPYINTERPRET  */
                        n++;
                        if (toscreen) { /* Write this line out to screen */
#ifdef CK_TTGWSIZ
                            if (n > (cmd_rows - 3)) { /* Do more-prompting */
                                if (!askmore()) {
                                    rc = 0;
                                    goto xdocopy;
                                } else {
                                    n = 0;
                                }
                            }
#endif /* CK_TTGWSIZ */

                            printf("%s\n",linebuf);
                        } else {        /* or disk file */
                            fprintf(out,atend ? "%s" : "%s\n",linebuf);
                        }
                        if (atend)
                          break;
                        for (i9 = 1; i9 < 100; i9++) { /* Clear buffer */
                            linebuf[i9] = NUL;
                        }
                        p = 0;          /* Reset buffer pointer */
                    } else {            /* Normal case, accumulate the line */
                        linebuf[p++] = c;
                        linebuf[p] = NUL;
                        if (p > linebufsize) { /* line too long */
                            rc = -1;
                            break;
                        }
                    }
                }
              xdocopy:
                free(linebuf);
                if (xpbuf) free(xpbuf);
            }
            if (!toscreen) if (out) fclose(out);
            if (in) fclose(in);
        }
#ifdef VMSORUNIX
        concb((char)escape);
#endif /* VMSORUNIX */
    }
    if (rc > -1) success = rc;
    return(rc);
}
#endif /* ZCOPY */
#endif /* NOFRILLS */

#ifndef NOCSETS
#ifndef NOUNICODE
static struct keytab * xfcstab = NULL;  /* For RENAME /CONVERT: */
static char cvtbufin[CKMAXPATH+8] = { NUL, NUL };
static char cvtbufout[CKMAXPATH+8] = { NUL, NUL };
static char * pcvtbufin = NULL;
static char * pcvtbufout = NULL;

static int                              /* Input function xgnbyte() */
#ifdef CK_ANSIC
cvtfnin(void)
#else
cvtfnin()
#endif  /* CK_ANSIC */
{
    CHAR c;
    c = *pcvtbufin++;
    return(c ? c : -1);
}

static int
#ifdef CK_ANSIC
cvtfnout(char c)                        /* Output function for xpnbyte() */
#else
cvtfnout(c) char c;
#endif  /* CK_ANSIC */
{
    if (pcvtbufout - cvtbufout >= CKMAXPATH)
      return(-1);
    *pcvtbufout++ = c;
    *pcvtbufout = NUL;
    return(1);
}

/* Convert a string from any charset to any other charset */

char *
#ifdef CK_ANSIC
cvtstring(char* s,int csin,int csout)
#else
cvtstring(s,csin,csout) char * s; int csin, csout;
#endif
{
    int c;
    extern CK_OFF_T ffc;

    ckstrncpy(cvtbufin,s,CKMAXPATH);    /* Put it in a public place */
    pcvtbufin = cvtbufin;               /* with public pointers */
    pcvtbufout = cvtbufout;
    *pcvtbufout = NUL;

    if (csin == csout)                  /* If the two sets are the same */
      return((char *)cvtbufin);         /* don't bother converting */

    initxlate(csin,csout);              /* Initialize the translator */

    while ((c = xgnbyte(FC_UCS2,csin,cvtfnin)) > -1) { /* Loop thru string */
        if (xpnbyte(c,TC_UCS2,csout,cvtfnout) < 0) {
            ffc = (CK_OFF_T)0;
            return("");
        }
    }
    /* ffc is touched by xgnbyte() but this is not file transfer */
    /* so we have to undo it */
    ffc = (CK_OFF_T)0;
    return((char *)cvtbufout);
}
#endif /* NOUNICODE */
#endif /* NOCSETS */

#ifndef NORENAME
#ifndef NOFRILLS
#ifdef ZRENAME

/* The RENAME command - expanded and improved in 8.0.212 April 2006 */

static char * ren_sub[4] = { NULL,NULL,NULL,NULL }; /* For RENAME /REPLACE */

int ren_list = 0;                       /* Default listing action for RENAME */
int ren_coll = RENX_OVWR;               /* Default collision action */

int
shorename() {
    char * s;
    switch (ren_coll) {
      case RENX_FAIL: s = "fail"; break;
      case RENX_OVWR: s = "overwrite"; break;
      case RENX_SKIP: s = "proceed"; break;
      default: s = "unknown"; break;
    }
    printf(" rename collision: %s\n",s);
    printf(" rename list:      %s\n",showoff(ren_list));
    return(1);
}

int
setrename() {                           /* Parse SET RENAME options */
    int x, y;
    if ((x = cmkey(renamset,nrenamset,"","", xxstring)) < 0)
      return(x);
    switch (x) {
      case REN_OVW:                     /* COLLISION */
        if ((x = cmkey(r_collision,nr_collision,"","", xxstring)) < 0)
          return(x);
        if ((y = cmcfm()) < 0)
          return(y);
        ren_coll = x;
        break;
      case DEL_LIS:                     /* LIST */
        return(seton(&ren_list));
    }
    return(success = 1);
}

/* Reverse a string - Assumes a single-byte character set */

int
#ifdef CK_ANSIC
gnirts( char * s1, char * s2, int len )
#else
gnirts(s1, s2, len) char * s1, * s2; int len;
#endif /* CK_ANSIC */
{
    int n, m = 0;
    if (!s1)                            /* Null source pointer, fail */
      return(0);
    n = (int) strlen(s1);
    if (n > len-1)                      /* Source longer than dest, fail */
      return(0);
    s2[n--] = NUL;                      /* Deposit null byte at end of dest */
    for (; n >= 0; n--) {               /* Copy the rest backwards */
        *s2++ = s1[n];
        m++;
    }
    return(m);
}

/*
  r e n a m e o n e

  Worker function to rename one file for dorenam() (below).
    old        = name of file or directory to be renamed
    new        = new name (not required for /UPPER, /LOWER, and /REPLACE)
    replacing  = 1 if doing string replacement on the name
    casing     = 1 if converting name to lowercase, 2 if to uppercase
    all        = if doing case conversion on all names, not just monocase ones
    converting = 1 if converting character sets
    cset1      = character set to convert from (File Character Set index)
    cset2      = character set to convert to (ditto, see ck?xla.h)
    listing    = 1 to show results of rename
    nolist     = 1 to be completely silent (don't even print error messages)
    op         = 1 means simulate, 2 means check for collision, 0 means rename
    size       = length of result buffer.
    collision  = action to take if destination file already exists:
                 0 = fail
                 1 = overwrite and succeed
                 2 = skip and succeed
  Returns:
     0: on failure to rename or when a forbidden collision would have occurred.
     1: on success (file was renamed or did not need to be renamed).
  Note:
     If this code is ever built on any platform that is not Unix, Windows,
     VMS, or OS/2, this routine might need some adjustment.
*/

/* Opcodes for op... */
#define REN_OP_SIM 1                    /* Simulate */
#define REN_OP_CHK 2                    /* Check for collisions */

static int
#ifdef CK_ANSIC
renameone(char * old, char * new,
          int replacing, int casing, int all, int converting, int cset1,
          int cset2, int listing, int nolist, int op, int rosize,
          int collision )
#else
renameone(old,new,
          replacing,casing,all,converting,cset1,cset2,
          listing,nolist,op,rosize,collision)
    char * old, * new;
    int replacing,casing,all,converting,cset1,cset2,
    listing,nolist,op,rosize,collision;
#endif /* CK_ANSIC */
{
    char buf[CKMAXPATH];                /* Temporary filename buffer */
    char out[CKMAXPATH];                /* Buffer for new name */
    char oldpath[CKMAXPATH];            /* Old name with its path */
    char dir[CKMAXPATH];                /* Destination directory */
    char pat[CKMAXPATH];                /* Path segment on old filename */

    char * destdir;                     /* Destination directory, if any */
    char * srcpath;                     /* Source path, if any */
    int rc = 1, flag = 0, skip = 0;     /* Control */
    int honorcase = 0, replaced = 0;
    int anchor = 0;                     /* 1 = beginning, 2 = end */
    int occur = 0;                      /* Occurrence */
    int minus = 0;                      /* Occurrence is negative */
    int allbut = 0;                     /* Occurrence is "all but" */
    int arg2isfile = 0;                 /* Arg2 ("new") is a filename */

    debug(F110,"RENAMEONE old",old,0);
    debug(F110,"RENAMEONE new",new,0);
    debug(F110,"RENAMEONE ren_sub[0]",ren_sub[0],0);
    debug(F110,"RENAMEONE ren_sub[1]",ren_sub[1],0);
    debug(F110,"RENAMEONE ren_sub[2]",ren_sub[2],0);

    if (op == REN_OP_SIM && !nolist)    /* For convenience */
      listing = 1;
#ifndef NOSPL
    honorcase = inpcas[cmdlvl];         /* Inherit SET CASE value */
#else
#ifdef UNIX
    honorcase = 1;
#else
    honorcase = 0;
#endif  /* UNIX */
#endif  /* NOSPL */

    if (!old) old = "";                 /* In case of bad args */
    if (!new) new = "";
    if (!*old) return(success = 0);
    ckstrncpy(out,new,CKMAXPATH);       /* So we don't write into */
    new = out;                          /* our argument... */
    rosize = CKMAXPATH;

    pat[0] = NUL;                       /* Assume no path in source file.. */
    srcpath = pat;
    {
        int n;                          /* If the old name includes a path */
        n = (int)strlen(old) - 1;       /* put it in a separate place.     */
        for (; n >= 0; n--) {           /* We are renaming the file only.  */
            if (ISDIRSEP(old[n])) {
                ckstrncpy(pat,old,CKMAXPATH);
                pat[n+1] = NUL;
                old = old+n+1;
                break;
            }
        }
    }
    debug(F110,"RENAMEONE old 2",old,0);
    debug(F110,"RENAMEONE pat 2",pat,0);

    dir[0] = NUL;                       /* Assume no destination directory */
    destdir = dir;
    if (*new) {                         /* If Arg2 given */
        if (isdir(new)) {               /* If it's a directory */
            ckstrncpy(dir,new,CKMAXPATH); /* put it here */
        } else {                        /* otherwise */
            arg2isfile++;               /* flag that it's a filename */
        }
    }
    if (!casing && !replacing && !converting) {
        if (!*new)
          return(success = 0);
        if (!arg2isfile) {              /* Destination is a directory? */
            if (!isdir(old)) {          /* and source is not? */
#ifndef VMS
                int n, x = 0;           /* Concatenate them */
                if ((n = (int)strlen(new)) > 0) /* so we can check for */
                  if (ISDIRSEP(new[n-1]))  /* collisions. */
                    x++;
                ckmakmsg(buf,rosize,new,x ? "" : "/", old, "");
#else
                ckmakmsg(buf,rosize,new, old, NULL, NULL);
#endif  /* VMS */
                debug(F110,"RENAMEONE new new",new,0);
                new = buf;
                rosize = CKMAXPATH;
            }
        }
    } else if (*new) {                  /* Directory to move file to */
        int n, x = 0;                   /* after changing its name */
        if (!isdir(new))
          return(success = 0);
#ifndef VMS
        if ((n = (int)strlen(new)) > 0)
          if (ISDIRSEP(new[n-1]))
            x++;
        ckmakmsg(dir,CKMAXPATH,new,x ? "" : "/", "", "");
#else
        ckstrncpy(dir,new,CKMAXPATH);
#endif  /* VMS */
    }

#ifndef NOCSETS
#ifndef NOUNICODE
    if (converting) {
        new = cvtstring(old,cset1,cset2);
    }
#endif  /* NOUNICODE */
#endif  /* NOCSETS */

    if (replacing) {                    /* Replacing strings */
        int todo = 0;
        int len0, len1, len2;
        char c, *p, *s, *bp[3];

        bp[0] = old;                    /* Original name */
        bp[1] = ren_sub[0];             /* String to be replaced */
        bp[2] = ren_sub[1];             /* What to replace it with */
        if (!bp[2]) bp[2] = "";

        len0 = (int)strlen(bp[0]);      /* length of original filename */
        len1 = (int)strlen(bp[1]);      /* length of target substring */
        len2 = (int)strlen(bp[2]);      /* Length of replacement string */

        if (ren_sub[2]) {               /* Optional options */
            p = ren_sub[2];
            while ((c = *p++)) {
                switch (c) {
                  case '^':
                    anchor = 1; occur = 0; minus = 0; allbut = 0; break;
                  case '$':
                    anchor = 2; occur = 0; minus = 0; allbut = 0; break;
                  case 'A': honorcase = 1; minus = 0; allbut = 0; break;
                  case 'a': honorcase = 0; minus = 0; allbut = 0; break;
                  case '-': minus = 1; break;
                  case '~': allbut = 1; break;
                  default:
                    if (isdigit(c)) {
                        occur = c - '0';
                        if (minus) occur = 0 - occur;
                        anchor = 0;
                    }
                    minus = 0;
                }
            }
        }
        if (anchor) {                   /* Anchored replacement... */
            wy = len0 - len1;
            if (wy > 0) {
                int x;
                switch (anchor) {
                  case 1:               /* Anchored at beginning */
                    if (!ckstrcmp(bp[1],bp[0],len1,honorcase)) {
                        x = ckstrncpy(new,bp[2],rosize);
                        (VOID) ckstrncpy(new+x,bp[0]+len1,rosize-x);
                        replaced = 1;
                    }
                    break;
                  case 2:               /* Anchored at end */
                    if (!ckstrcmp(bp[1],bp[0]+wy,len1,honorcase)) {
                        x = ckstrncpy(new,bp[0],wy+1);
                        (VOID) ckstrncpy(new+wy,bp[2],rosize-x);
                        replaced = 1;
                    }
                    break;
                }
            }
            if (!replaced) {
                ckstrncpy(new,old,rosize); /* Keep old name */
                replaced = 1;
            }
        } else {                        /* Replace all occurrences */
            int j, n = 0;               /* or a particular occurrence */
            int x = 0, toolong = 0;
            char * s0 = NULL, * s1 = NULL, * s2 = NULL;
            p = new;                    /* Pointer to new name */

            if (occur < 0) {            /* nth occurrence from the right */
                occur = 0 - occur;
                s0 = (char *)malloc(len0+1); /* Reverse original string */
                if (s0) {
                    (VOID) gnirts(bp[0],s0,len0+1);
                    bp[0] = s0;
                } else return(0);
                s1 = (char *)malloc(len1+1); /* Reverse target string */
                if (s1) {
                    (VOID) gnirts(bp[1],s1,len1+1);
                    bp[1] = s1;
                } else {
                    free(s0);
                    return(0);
                }
                s2 = (char *)malloc(len2+1); /* Reverse replacement string */
                if (s2) {
                    (VOID) gnirts(bp[2],s2,len2+1);
                    bp[2] = s2;
                } else {
                    free(s0);
                    free(s1);
                    return(0);
                }
                debug(F111,"RENAMEONE s0",s0,len0);
                debug(F111,"RENAMEONE s1",s1,len1);
                debug(F111,"RENAMEONE s2",s2,len2);
            }
            s = bp[0];                  /* Pointer to old name */
            p = new;                    /* Pointer to new name */
            j = len0 - len1 + 1;        /* How much to scan */
            while (j-- > 0) {           /* For each character... */
                if (!ckstrcmp(bp[1],s,len1,honorcase)) { /* Match? */
                    n++;                /* Occurrence counter */
                    todo = (occur == 0) ||
                        (!allbut && n == occur) ||
                        (allbut && n != occur);
                    if (!todo) {        /* Desired occurrence? */
                        if (len1 >= rosize) {
                            toolong = 1;
                            break;
                        }
                        rosize -= ckstrncpy(p,bp[1],rosize); /* No... */
                        p += len1;      /* Copy target string */
                        s += len1;      /* instead of replacement string */
                        continue;
                    }
                    if (len2) {         /* If replacement string not empty */
                        if (len2 >= rosize) {
                            toolong = 1;
                            break;
                        }
                        rosize -= ckstrncpy(p,bp[2],rosize); /* Copy it */
                        p += len2;
                    }
                    s += len1;          /* Advance source position */
                } else {                /* No match */
                    if (rosize < 2) {
                        toolong = 1;
                        break;
                    }
                    *p++ = *s++;        /* just copy this character */
                    rosize--;
                }
            }
            if (!toolong && (int)strlen(s) >= rosize)
              toolong = 1;
            if (toolong) {              /* New name does not fit in out[] */
                if (s0) free(s0);
                if (s1) free(s1);
                if (s2) free(s2);
                if (listing)
                  printf("%s => (FAILED: new name too long)\n",old);
                else if (!nolist)
                  printf("?New name too long: %s\n",old);
                return(success = 0);
            }
            while ((*p++ = *s++));      /* Done copy the rest */
            replaced = 1;               /* Remember we changed the name */
            if (s0) {                   /* Were we doing "all but"? */
                debug(F110,"RENAMEONE new1",new,0);
                x = (int)strlen(new);   /* Unreverse the result */
                if ((p = (char *)malloc(x+2))) {
                    (VOID) gnirts(new,p,x+2);
                    debug(F110,"RENAMEONE new2",new,0);
                    ckstrncpy(new,p,x+2);
                    free(p);
                }
                if (s0) free(s0);       /* Free the temporary strings */
                if (s1) free(s1);
                if (s2) free(s2);
                debug(F110,"RENAMEONE new3",new,0);
            }
        }
    }
    if (casing) {                       /* Changing case? */
        char c, * t;                    /* See if mixed case. */
        if (!replaced)
          ckstrncpy(new,old,rosize);      /* Copy old name to new name */
        t = new;
        while ((c = *t++)) {
            if (islower(c)) flag |= 1; /* Have a lowercase letter */
            else if (isupper(c)) flag |= 2; /* Have an uppercase letter */
            if (flag == 3) break;       /* Have a mixed-case name */
        }
        if (all || flag < 3) {  /* Not skipping or not mixed case */
            if (casing == 1 && flag != 1) /* Change case to lower */
              (VOID) cklower(new);
            else if (casing == 2 && flag != 2) /* Change case to upper */
              (VOID) ckupper(new);
        }
    }
    if (*destdir && !arg2isfile) {      /* Moving without renaming */
        ckstrncat(srcpath,old,CKMAXPATH);
        old = srcpath;
        new = destdir;
    } else if (*destdir || *srcpath) {  /* Were there any pathnames? */
        ckmakmsg(oldpath,CKMAXPATH,srcpath,old,NULL,NULL);
        old = oldpath;
        if (*destdir) {                 /* Directory-to-move-to given? */
            ckstrncat(destdir,new,CKMAXPATH);
            new = destdir;
        } else if (*srcpath && !arg2isfile) { /* Or was there a source path? */
            ckstrncat(srcpath,new,CKMAXPATH);
            new = srcpath;
        }
    }
    skip = 0;                           /* Can we skip this one? */
#ifdef COMMENT
    if (casing && !replaced) {
        skip = (((all == 0) && (flag == 3)) || (flag == casing)) ? 1 : 0;
        if (!skip && destdir) skip = 0;
    }
#endif  /* COMMENT */
    if (!skip) {
        if (!ckstrcmp(old,new,-1,1))
          skip = 1;
    }
    if (op == 0 && !skip && (collision != RENX_OVWR)) {
        if (zchki(new) > (CK_OFF_T)-1) { /* New file already exists?  */
            switch (collision) {        /* Yes, take specified action */
              case RENX_SKIP:           /* Skip this one and proceed  */
                skip = 2;
                break;
              case RENX_FAIL:           /* Or fail. */
                skip = 3;
                if (!listing && !nolist)
                  printf("?File already exists: %s\n",new);
            }
        }
    }
    debug(F110,"RENAMEONE new",new,0);
    debug(F101,"RENAMEONE flag","",flag);
    debug(F101,"RENAMEONE skip","",skip);
    debug(F100,"RENAMEONE ----------------","",0);

    if (skip == 3) {
        if (listing) printf("%s => %s (SKIPPED: %s already exists)\n",
                            old,new,new);
        rc = 0;
    } else if (skip) {                  /* Skipping this one */
        if (listing) printf("%s => %s (%s)\n",
                            old,new,
                            (skip == 2) ? "COLLISION: SKIPPED" : "SKIPPED");
    } else {                            /* Have to rename this one */
        if (op == REN_OP_CHK) {         /* Checking for collisions */
            return((zchki(new) > (CK_OFF_T)-1) ? 0 : 1 );
        } else if (op == REN_OP_SIM) {  /* Simulating */
            if (listing) printf("%s => %s (SIMULATED)\n",old,new);
        } else {                        /* Really renaming */
            if (listing) printf("%s => %s ",old,new);
            if (zrename(old,new) < 0) {
                rc = 0;
                if (listing)
                  printf("(FAILED: %s)\n",ck_errstr());
                else if (!nolist)
                  printf("?%s\n",ck_errstr());
            } else {
                if (listing) printf("(OK)\n");
            }
        }
    }
    return(success = rc);  /* Succeeds also if nothing needed to be renamed */
}

int
dorenam() {
#ifndef NOCSETS
#ifndef NOUNICODE
    extern int nfilc;
    extern struct keytab fcstab[];
    extern struct csinfo fcsinfo[];
#endif  /* NOUNICODE */
#endif  /* NOCSETS */
    int cset1 = 0, cset2 = 0;

    int x, z, fn, listing = 0, havename = 0, wild = 0, rc = 1, noarg = 0;
    int nolist = 0, all = 0, casing = 0, replacing = 0, getval = 0, sim = 0;
    int converting = 0, collision = 0;

    char c;
    struct FDB sw, fi;

    collision = ren_coll;               /* Inherit SET RENAME COLLISION */
    listing = ren_list;                 /* Inhereit SET RENAME LIST */

    if (ren_sub[0]) makestr(&(ren_sub[0]),NULL);
    if (ren_sub[1]) makestr(&(ren_sub[1]),NULL);
    if (ren_sub[2]) makestr(&(ren_sub[2]),NULL);
    line[0] = NUL;
    tmpbuf[0] = NUL;

    cmfdbi(&sw,                         /* 1st FDB - switches */
           _CMKEY,                      /* fcode */
           "Filename or switch",        /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           nrenamsw,                    /* addtl numeric data 1: tbl size */
           4,                           /* addtl numeric data 2: 4 = cmswi */
           xxstring,                    /* Processing function */
           renamsw,                     /* Keyword table */
           &fi                          /* Pointer to next FDB */
           );

    cmfdbi(&fi,                         /* 2nd FDB - file or directory name */
           _CMIFI,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           3,                           /* Flags */
           0,                           /* 0 = Parse file or directory names */
           xxstring,
           NULL,
           NULL
           );

    if (cmflgs == 1) {
        printf("?File or directory name required\n");
        return(-9);
    }
    while (!havename) {
        noarg = 0;
        x = cmfdb(&sw);                 /* Parse something */
        if (x == -3) {                  /* They hit Enter prematurely */
            printf("?Command incomplete\n");
            return(-9);
        } else if (x < 0) {             /* Other error */
            if (x == -1)
              return(x);
            if (iswild(atmbuf) && nzxpand(atmbuf,nzxopts) == 0)
              printf("?No files match: %s\n",brstrip(atmbuf));
            else if (zchki(atmbuf) == -1)
              printf("?File not found: %s\n",brstrip(atmbuf));
            else
              printf("?Error with switch or filename: %s\n",brstrip(atmbuf));
            return(-9);
        }
        fn = cmresult.nresult;          /* For brevity */
        switch (cmresult.fcode) {       /* Handle each kind of field */
          case _CMKEY:                  /* Keyword (switch) */
            c = (char)cmgbrk();
            if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
                printf("?This switch does not take an argument\n");
                return(-9);
            }
            if (!getval && (cmgkwflgs() & CM_ARG))
              noarg = 1;                /* Remember arg is missing */
            switch (cmresult.nresult) { /* Handle the switch */
              case DEL_LIS:             /* /LIST */
              case DEL_VRB:             /* /VERBOSE */
                listing = 1;
                break;
              case DEL_NOL:             /* /NOLIST */
              case DEL_QUI:             /* /QUIET */
                nolist = 1;
                listing = 0;
                break;
              case DEL_SIM:             /* /SIMULATE */
                sim = 1;
                break;
              case REN_UPP:             /* /UPPER: */
              case REN_LOW:             /* /LOWER */
                all = 1;
                if (!noarg) {
                    if ((x = cmkey((fn == REN_UPP) ? r_upper : r_lower,
                                   2, "","all",xxstring)) < 0) {
                        if (x == -3)
                          x = 1;
                        else
                          return(x);
                    }
                    all = x;
                }
                /* 0 = don't convert; 1 = convert to lower; 2 = to upper */
                casing = (fn == REN_UPP) ? 2 : 1;
                converting = 0;
                break;
              case REN_OVW:             /* /COLLISION */
                if (!noarg) {
                    if ((x = cmkey(r_collision,
                                   nr_collision,"","overwrite",xxstring))<0) {
                        if (x == -3)
                          x = RENX_OVWR;
                        else
                          return(x);
                    }
                    collision = x;
                }
                break;
              case REN_RPL:             /* /REPLACE: */
                if (noarg) {
                    printf("?This switch requires an argument\n");
                    return(-9);
                }
                if ((x = cmfld("String to remove, or {{String1}{String2}}",
                               "",&ws,xxstring)) < 0) {
                    if (x == -3) {
                        printf("?Target string required\n");
                        x = -9;
                    }
                    return(x);
                }
                if (ws[0]) {
                    if (ws[0] == '{' && ws[1] == '{') /* Get the list */
                      makelist(ws,ren_sub,3);
                    else
                      makestr(&(ren_sub[0]),ws);
                }
                converting = 0;
                break;

              case REN_SPA:             /* /FIXSPACES: */
                if (!noarg) {
                  if ((x = cmfld("Character or string to replace spaces with",
                                 "_",&ws,xxstring)) < 0) {
                      if (x == -3) {
                          ws = "_";
                      } else {
                          return(x);
                      }
                  }
                }
                makestr(&(ren_sub[0])," ");
                makestr(&(ren_sub[1]),noarg ? "_" : brstrip(ws));
                makestr(&(ren_sub[3]),NULL);
                converting = 0;
                break;

#ifndef NOCSETS
#ifndef NOUNICODE
              case REN_XLA:             /* /CONVERT:cset1:cset2 */
                if (!xfcstab) {         /* Make a copy of the file charset */
                    int i, x9;           /* table with CM_ARG set for each */
                    x9 = (nfilc + 1) * sizeof(struct keytab);
                    xfcstab = (struct keytab *)malloc(x9);
                    if (!xfcstab) {
                        printf("?Memory allocation failure\n");
                        return(-9);
                    }
                    for (i = 0; i < nfilc; i++) {
                        xfcstab[i].kwd = fcstab[i].kwd;
                        xfcstab[i].kwval = fcstab[i].kwval;
                        xfcstab[i].flgs = fcstab[i].flgs | CM_ARG;
                    }
                }
                if ((x = cmswi(xfcstab,nfilc,
                               "Character-set of old name","",xxstring)) < 0) {
                    if (x == -3) {
                        printf("?Pair of character-set names required\n");
                        return(-9);
                    } else
                      return(x);
                }
                cset1 = x;
                c = (char)cmgbrk();
                if (!getval) {
                    printf("?Secondcharacter-set name required\n");
                    return(-9);
                }
                if ((x = cmkey(fcstab,nfilc,
                               "Character-set of new name","",xxstring)) < 0) {
                    if (x == -3) {
                        printf("?Second character-set name required\n");
                        return(-9);
                    } else
                      return(x);
                }
                cset2 = x;
                if (casing)
                  casing = 0;
                if (ren_sub[0])
                  makestr(&(ren_sub[0]),NULL);
                if (ren_sub[1])
                  makestr(&(ren_sub[1]),NULL);
                if (ren_sub[2])
                  makestr(&(ren_sub[2]),NULL);
                converting = 1;
                break;
#endif  /* NOUNICODE */
#endif  /* NOCSETS */
            }
            break;
          case _CMIFI:                  /* File or directory name */
            ws = cmresult.sresult;
            havename = 1;
            break;
          default:
            printf("?File or directory name required\n");
            return(-9);
        }
    }
    if (havename) {
        ckstrncpy(line,ws,LINBUFSIZ);    /* Make a safe copy of source name */
    } else {
        printf("?Internal error\n");
        return(-9);                     /* Shouldn't happen */
    }
    wild = cmresult.nresult;            /* Source specification wild? */
    if (!wild)
      wild = iswild(line);

    debug(F111,"RENAME WILD",line,wild);

    wp = tmpbuf;                         /* Place for new name */
    wp[0] = NUL;
    replacing = ren_sub[0] ? 1 : 0;

#ifdef COMMENT
    if (!(casing || replacing || converting)) {
        if ((x = cmofi(wild ? "Target directory" : "New name",
                       "",&ws,xxstring)) < 0) { /* Get new name */
            if (x == -3) {
                printf("?%s required\n",
                       wild ? "Target directory" : "New name");
                return(-9);
            } else return(x);
        }
        ckstrncpy(wp,ws,TMPBUFSIZ);      /* Make a safe copy of the new name */
    }
#else
    if ((x = cmofi(wild ? "Target directory" : "New name",
                   "",&ws,xxstring)) < 0) { /* Get new name */
        if (x == -3) {
            if (casing || replacing || converting) {
                ws = "";
            } else {
                printf("?%s required\n",
                       wild ? "Target directory" : "New name");
                return(-9);
            }
        } else return(x);
    }
    ckstrncpy(wp,ws,TMPBUFSIZ);          /* Make a safe copy of the new name */
#endif  /* COMMENT */

    if ((wy = cmcfm()) < 0) return(wy);   /* Confirm the command */

#ifdef COMMENT
#ifndef NOUNICODE
    if (converting) {
        printf(" From: %s\n",fcsinfo[cset1].keyword);
        printf(" To:   %s\n",fcsinfo[cset2].keyword);
    }
#endif  /* NOUNICODE */
    if (casing) {
        printf("CASING: %s\n", (casing == 1) ? "LOWER" : "UPPER");
    }
    if (replacing) {
        printf("REPLACING: '%s' with '%s'\n",
               ren_sub[0],
               ren_sub[1] ? ren_sub[1] : "");
    }
#endif  /* COMMENT */

    ws = line;
    if (!wild)                          /* Just one */
      return(success =
             renameone(ws,wp,
                       replacing,casing,all,converting,cset1,cset2,
                       listing,nolist,sim,TMPBUFSIZ,collision));

    if (!casing && !replacing && !converting) { /* Multiple files */
        if (!isdir(wp)) {
            printf(                     /* if target is not a directory */
"?Multiple source files not allowed if target is not a directory.\n");
            return(-9);
        }
    }
#ifdef COMMENT
    else {                              /* Show full path of target */
        char buf[CKMAXPATH];            /* (too much) */
        if (zfnqfp(wp,CKMAXPATH,buf))
          ckstrncpy(tmpbuf,buf,TMPBUFSIZ);
    }
#endif /* COMMENT */

#ifdef VMS
    conres();                           /* Let Ctrl-C work. */
#endif /* VMS */
    debug(F110,"dorename line",line,0);

#ifdef ZXREWIND
    z = zxrewind();                     /* Rewind file list */
#else
    z = nzxpand(ws,0);                   /* Expand file list */
#endif /* ZXREWIND */
    debug(F111,"dorename p",wp,z);

#ifdef UNIX
    if (wild && z > 1)
      sh_sort(mtchs,NULL,z,0,0,filecase); /* Alphabetize the filename list */
#endif /* UNIX */

    /* For /COLLISION:FAIL make a silent pass to see if there would be any */

    if (collision == RENX_FAIL) {
        int n = 0;
        char rline[CKMAXPATH+2];
        while (z-- > 0) {
            if (!(z == 0 && !wild))
              znext(rline);
            if (!rline[0])
              break;
            if (!renameone((char *)rline,wp,
                           replacing,casing,all,converting,cset1,cset2,
                           0,1,REN_OP_CHK,TMPBUFSIZ,RENX_FAIL))
              n++;
        }
        if (n > 0) {
            printf("?Failed: %d file%s would be overwritten\n",
                   n, (n != 1) ? "s" : "");
#ifdef VMS
            concb((char)escape);
#endif /* VMS */
            return(success = 0);
        }
        /* Get the file list back. */
#ifdef ZXREWIND
        z = zxrewind();
#else
        z = nzxpand(ws,0);
#endif /* ZXREWIND */
    }
    while (z-- > 0 && rc > 0) {
        char rline2[CKMAXPATH+2];
        if (!(z == 0 && !wild))
          znext(rline2);
        if (!rline2[0])
          break;
        rc = renameone((char *)rline2,wp,
                       replacing,casing,all,converting,cset1,cset2,
                       listing,nolist,sim,TMPBUFSIZ,collision);
    }
#ifdef VMS
    concb((char)escape);
#endif /* VMS */
    return(success = rc);
}
#endif /* ZRENAME */
#endif /* NOFRILLS */
#endif /* NORENAME */

#ifndef NOSPL

/* Do the RETURN command */

int
#ifdef CK_ANSIC
doreturn( char *s )
#else
doreturn(s) char *s;
#endif /* CK_ANSIC */
{
    int x;
    extern int tra_asg;
    char * rline3, * rlp;

    if (cmdlvl < 1) {
        printf("\n?Can't return from level %d\n",maclvl);
        return(success = 0);
    }
    rline3 = malloc(LINBUFSIZ);
    if (rline3 == NULL)
      return(success = 0);
    rlp = rline3;                          /* Expand return value now */
    x = LINBUFSIZ-1;
    if (!s) s = "";
    debug(F110,"RETURN s",s,0);
    if (zzstring(s,&rlp,&x) > -1) {
        s = rline3;
        debug(F110,"RETURN zzstring",s,0);
    }

    /* Pop from all FOR/WHILE/SWITCH/XIFs */
    while ((maclvl > 0) &&
           (m_arg[maclvl-1][0]) &&
           (cmdstk[cmdlvl].src == CMD_MD) &&
           (!strncmp(m_arg[maclvl-1][0],"_xif",4) ||
            !strncmp(m_arg[maclvl-1][0],"_for",4) ||
            !strncmp(m_arg[maclvl-1][0],"_swi",4) ||
            !strncmp(m_arg[maclvl-1][0],"_whi",4))) {
        debug(F111,"RETURN IF/FOR/WHI/SWI pop",m_arg[maclvl-1][0],maclvl);
        dogta(XXPTA);                   /* Put args back */
        popclvl();                      /* Pop up two levels */
        popclvl();
    }
    if (tra_asg) {                      /* If tracing show return value */
        if (*s)
          printf("<<< %s: \"%s\"\n", m_arg[maclvl][0], s);
        else
          printf("<<< %s: (null)\n", m_arg[maclvl][0]);
    }
    popclvl();                          /* Pop from enclosing TAKE or macro */
    debug(F111,"RETURN tolevel",s,maclvl);
    if (!s) s = "";
    if (!*s) s = NULL;
    makestr(&(mrval[maclvl+1]),s);      /* Set the RETURN value */
    free(rline3);
    return(success = 1);                /* Macro succeeds if we RETURN */
}
#endif /* NOSPL */

#ifndef NOSPL
/* Do the OPEN command */

int
doopen()  {                             /* OPEN { append, read, write } */
    int x, y, z = 0; char *s;
    static struct filinfo fcb;          /* (must be static) */
    if ((x = cmkey(opntab,nopn,"mode","",xxstring)) < 0) {
        if (x == -3) {
            printf("?Mode required\n");
            return(-9);
        } else return(x);
    }
    switch (x) {
      case OPN_FI_R:                    /* Old file (READ) */
        if (chkfn(ZRFILE) > 0) {
            printf("?Read file already open\n");
            return(-2);
        }
        if ((z = cmifi("File to read","",&s,&y,xxstring)) < 0) {
            if (z == -3) {
                printf("?Input filename required\n");
                return(-9);
            } else return(z);
        }
        if (y) {                                /* No wildcards allowed */
            printf("\n?Please specify a single file\n");
            return(-2);
        }
        ckstrncpy(line,s,LINBUFSIZ);
        if ((int)strlen(line) < 1) return(-2);
        if ((z = cmnum("buffer size","4096",10,&y,xxstring)) < 0)
          return(z);
        if (y < 1) {
            printf("?Positive number required\n");
            return(-9);
        }
        if ((z = cmcfm()) < 0) return(z);
        readblock = y;
        if (readbuf)
          free((char *)readbuf);
        if (!(readbuf = (CHAR *) malloc(readblock+1))) {
            printf("?Can't allocate read buffer\n");
            return(-9);
        }
        return(success = zopeni(ZRFILE,line));

#ifndef MAC
#ifndef NOPUSH
      case OPN_PI_R:                    /* Pipe/Process (!READ) */
        if (nopush) {
            printf("?Read from pipe disabled\n");
            return(success=0);
        }
        if (chkfn(ZRFILE) > 0) {
            printf("?Read file already open\n");
            return(-2);
        }
        if ((y = cmtxt("System command to read from","",&s,xxstring)) < 0) {
            if (y == -3) {
                printf("?Command name required\n");
                return(-9);
            } else return(y);
        }
        ckstrncpy(line,brstrip(s),LINBUFSIZ);
        if (!line[0]) return(-2);
        if ((y = cmcfm()) < 0) return(y);
        if (!readbuf) {
            if (!(readbuf = (CHAR *) malloc(readblock+1))) {
                printf("?Can't allocate read buffer\n");
                return(-9);
            }
        }
        return(success = zxcmd(ZRFILE,line));

      case OPN_PI_W:                    /* Write to pipe */
        if (nopush) {
            printf("?Write to pipe disabled\n");
            return(success=0);
        }
        if (chkfn(ZWFILE) > 0) {
            printf("?Write file already open\n");
            return(-2);
        }
        if ((y = cmtxt("System command to write to","",&s,xxstring)) < 0) {
            if (y == -3) {
                printf("?Command name required\n");
                return(-9);
            } else return(y);
        }
        ckstrncpy(line,brstrip(s),LINBUFSIZ);
        if (!line[0]) return(-2);
        if ((y = cmcfm()) < 0) return(y);
        success = zxcmd(ZWFILE,line);
        if (!success && msgflg)
          printf("Can't open process for writing: %s\n",line);
        return(success);
#endif /* NOPUSH */
#endif /* MAC */

      case OPN_FI_W:                    /* New file (WRITE) */
      case OPN_FI_A:                    /* (APPEND) */
        if ((z = cmofi("Name of local file to create","",&s,xxstring)) < 0) {
            if (z == -3) {
                printf("?Filename required\n");
                return(-9);
            } else return(z);
        }
        if (z == 2) {
            printf("?Sorry, %s is a directory name\n",s);
            return(-9);
        }
        if (chkfn(ZWFILE) > 0) {
            printf("?Write/Append file already open\n");
            return(-2);
        }
        fcb.bs = fcb.cs = fcb.fmt = fcb.org = fcb.cc = fcb.typ = 0;
        fcb.rl = 0L;
        fcb.lblopts = 0;
        fcb.dsp = (x == OPN_FI_W) ? XYFZ_N : XYFZ_A; /* Create or Append */
        ckstrncpy(line,s,LINBUFSIZ);
        if ((int)strlen(line) < 1) return(-2);
        if ((y = cmcfm()) < 0) return(y);
        return(success = zopeno(ZWFILE,line,NULL,&fcb));

#ifndef NOLOCAL
      case OPN_SER:                     /* OPEN PORT or LINE */
      case OPN_NET: {                   /* OPEN HOST */
          extern int didsetlin, ttnproto;
          if (x == OPN_NET) {
              z = ttnproto;
              ttnproto = NP_NONE;
          }
          if ((y = setlin((x == OPN_SER) ? XYLINE : XYHOST, 1, 0)) < 0) {
              if (x == OPN_NET)
                ttnproto = z;
              success = 0;
          }
          didsetlin++;
          return(y);
      }
#endif /* NOLOCAL */

      default:
        printf("?Not implemented");
        return(-2);
    }
}
#endif /* NOSPL */

#ifndef NOXFER
/*  D O X G E T  --  GET command parser with switches  */

#ifdef CK_LABELED
int g_lf_opts = -1;
extern int lf_opts;
#endif /* CK_LABELED */

int
#ifdef CK_ANSIC
doxget( int cx )
#else
doxget(cx) int cx;
#endif /* CK_ANSIC */
{
    extern int                          /* External variables we need */
#ifdef RECURSIVE
      recursive,
#endif /* RECURSIVE */
      xfermode, fdispla, protocol, usepipes,
      g_binary, g_xfermode, g_displa, g_rpath, g_usepipes;
    extern char * rcv_move;             /* Directory to move new files to */
    extern char * rcv_rename;           /* What to rename new files to */
    extern char * rcvexcept[];          /* RECEIVE / GET exception list */
    int opkt  =  0;                     /* Flag for O-Packet needed */

#ifdef PIPESEND
    extern int pipesend;
    extern char * rcvfilter;
#endif /* PIPESEND */
    extern struct keytab rpathtab[];
    extern int nrpathtab;
    extern struct keytab confirmtab[];
    extern int nconfirmtab;
    extern CK_OFF_T calibrate;
    int asname = 0;                     /* Flag for have as-name */
    int konly = 0;                      /* Kermit-only function */
    int c, i, n, confirmed = 0;         /* Workers */
    int getval = 0;                     /* Whether to get switch value */
    int rcvcmd = 0;                     /* Whether it is the RECEIVE command */
    int mget = 0;                       /* Whether it is the MGET command */
    struct stringint pv[SND_MAX+1];    /* Temporary array for switch values */
    struct FDB sw, fl, cm;              /* FDBs for each parse function */
    char * cmdstr = "this command";

#ifdef NEWFTP
    if (cx == XXGET || cx == XXREGET || cx == XXMGET || cx == XXRETR) {
        extern int ftpget;
        extern int ftpisopen();
        if ((ftpget == 1) || ((ftpget == 2) && ftpisopen())) {
            int x;
            x = doftpget(cx,0);
            debug(F101,"doftpget return","",x);
            if (x > -1)
              success = x;
            debug(F101,"doftpget success","",success);
            return(x);
        }
    }
#endif /* NEWFTP */

    debug(F101,"xget cx","",cx);

    oopts = -1;
    omode = -1;

    for (i = 0; i <= SND_MAX; i++) {    /* Initialize switch values */
        pv[i].sval = NULL;
        pv[i].ival = -1;
        pv[i].wval = (CK_OFF_T)-1;
    }
    /* Preset switch values based on top-level command that called us */

    switch (cx) {
      case XXREC:                       /* RECEIVE */
        cmdstr = "RECEIVE";
        rcvcmd = 1; break;
      case XXGET:                       /* GET */
        cmdstr = "GET";
        konly = 1;
        break;
#ifdef CK_RESEND
      case XXREGET:                     /* REGET */
        cmdstr = "REGET";
        konly = 1;
        pv[SND_BIN].ival = 1;           /* Implies /BINARY */
        pv[SND_RES].ival = 1; break;
#endif /* CK_RESEND */
      case XXRETR:                      /* RETRIEVE */
        cmdstr = "RETRIEVE";
        konly = 1;
        pv[SND_DEL].ival = 1; break;
#ifdef PIPESEND
      case XXCREC:                      /* CRECEIVE */
        cmdstr = "CRECEIVE";
        konly = 1;
        rcvcmd = 1;
        pv[SND_CMD].ival = 1; break;
      case XXCGET:                      /* CGET */
        cmdstr = "CGET";
        konly = 1;
        pv[SND_CMD].ival = 1; break;
#endif /* PIPESEND */
#ifndef NOMGET
      case XXMGET:                      /* MGET */
        cmdstr = "MGET";
        konly = 1;
        mget = 1; break;
#endif /* NOMGET */
    }
    debug(F111,"xget rcvcmd",cmdstr,rcvcmd);
    debug(F101,"xget konly","",konly);

#ifdef CK_XYZ
    if (!rcvcmd && protocol != PROTO_K) {
        printf("?Sorry, %s works only with Kermit protocol\n",cmdstr);
        return(-9);
    }
#endif /* CK_XYZ */

    /* Set up chained parse functions... */

    cmfdbi(&sw,                         /* First FDB - command switches */
           _CMKEY,                      /* fcode */
           rcvcmd ?
           "Optional name/template to store incoming files under, or switch" :
           "Remote filename, or switch", /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           rcvcmd ? nrcvtab : ngettab,  /* addtl numeric data 1: tbl size */
           4,                           /* addtl numeric data 2: 4 = cmswi */
           xxstring,                    /* Processing function */
           rcvcmd ? rcvtab : gettab,    /* Keyword table */
           &fl                          /* Pointer to next FDB */
           );
    if (rcvcmd || mget)                 /* RECEIVE or MGET */
      cmfdbi(&fl,
           _CMTXT,                      /* fcode */
           rcvcmd ?                     /* hlpmsg */
             "Output filename or Command" : /* Output filename */
             "File(s) to GET",              /* Files we are asking for */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
#ifdef COMMENT
#ifdef CK_XYZ
           (protocol == PROTO_X || protocol == PROTO_XC) ?
             xxstring :
             (rcvcmd ? (xx_strp)0  : xxstring)
#else
           rcvcmd ? (xx_strp)0  : xxstring /* Processing function */
#endif /* CK_XYZ */
#else  /* COMMENT */
           xxstring                     /* Always evaluate - fdc 2006/02/01 */
#endif  /* COMMENT */
             ,
           NULL,
           &cm
           );
    else
      cmfdbi(&fl,                       /* Remote filename or command */
           _CMFLD,                      /* fcode */
           "Remote filename",           /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           xxstring,
           NULL,
           &cm
           );
    cmfdbi(&cm,                         /* Confirmation */
           _CMCFM,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           NULL,
           NULL,
           NULL
           );

    /* (See doxsend() for fuller commentary) */

    while (1) {                         /* Parse 0 or more switches */
        wx = cmfdb(&sw);                 /* Parse something */
        debug(F101,"xget cmfdb","",wx);
        if (wx < 0)                      /* Error */
          goto xgetx;                   /* or reparse needed */
        if (cmresult.fcode != _CMKEY)   /* Break out if not a switch */
          break;
        c = cmgbrk();                   /* Get break character */
        if ((getval = (c == ':' || c == '=')) && !(cmgkwflgs() & CM_ARG)) {
            printf("?This switch does not take an argument\n");
            wx = -9;
            goto xgetx;
        }
        if (!getval && (cmgkwflgs() & CM_ARG)) {
            printf("?This switch requires an argument\n");
            wx = -9;
            goto xgetx;
        }
        n = cmresult.nresult;           /* Numeric result = switch value */
        debug(F101,"xget switch","",n);

        switch (n) {                    /* Process the switch */
#ifdef PIPESEND
          case SND_CMD:                 /* These take no args */
            if (nopush) {
                printf("?Sorry, system command access is disabled\n");
                wx = -9;
                goto xgetx;
            } else if (rcvfilter) {
                printf(
"?Sorry, no GET /COMMAND when RECEIVE FILTER selected\n");
                wx = -9;
                goto xgetx;
            }
            if (rcvcmd)
              sw.hlpmsg = "Command, or switch"; /* Change help message */
#endif /* PIPESEND */
            /* Fall through */

          case SND_REC:                 /* /RECURSIVE */
            pv[SND_PTH].ival = PATH_REL; /* Implies relative pathnames */
            pv[n].ival = 1;             /* Set the recursive flag */
            break;

          case SND_RES:                 /* /RECOVER */
            pv[SND_BIN].ival = 1;       /* Implies /BINARY */
            pv[n].ival = 1;             /* Set the resend flag */
            break;

          case SND_DEL:                 /* /DELETE */
          case SND_SHH:                 /* /QUIET */
          case SND_CAL:                 /* /CALIBRATE */
          case SND_XPA:                 /* /TRANSPARENT */
            pv[n].ival = 1;             /* Just set the appropriate flag */
            break;

          case SND_PIP:                 /* /PIPES:{ON,OFF} */
            if (!getval) {
                pv[n].ival = 1;
                break;
            }
            if ((wx = cmkey(onoff,2,"","on",xxstring)) < 0)
              goto xgetx;
            if (!nopush)
              pv[n].ival = wx;
            break;

          /* File transfer modes - each undoes the others */

          case SND_BIN:                 /* Binary */
          case SND_TXT:                 /* Text */
          case SND_IMG:                 /* Image */
          case SND_LBL:                 /* Labeled */
            pv[SND_BIN].ival = 0;       /* Unset all */
            pv[SND_TXT].ival = 0;
            pv[SND_IMG].ival = 0;
            pv[SND_LBL].ival = 0;
            pv[n].ival = 1;             /* Set the requested one */
            break;

          case SND_EXC:                 /* Excludes */
            if (!getval) break;
            if ((wx = cmfld("Pattern","",&ws,xxstring)) < 0) {
                if (wx == -3) {
                    printf("?Pattern required\n");
                    wx = -9;
                }
                goto xgetx;
            }
            wy = (int)strlen(ws);
            if (wy > 256) {
                printf("?Pattern too long - 256 max\n");
                wx = -9;
                goto xgetx;
            }
            makestr(&pv[n].sval,ws);
            if (pv[n].sval)
              pv[n].ival = 1;
            break;

#ifdef COMMENT
          /* Not implemented */
          case SND_PRI:                 /* GET to printer */
            pv[n].ival = 1;
            if (!getval) break;
            if ((wx = cmfld("Print options","",&ws,xxstring)) < 0)
              goto xgetx;
            pv[n].sval = malloc((int)strlen(ws)+1);
            if (pv[n].sval)
              strcpy(pv[n].sval,ws);     /* safe */
            break;
#endif /* COMMENT */

          case SND_MOV:                 /* MOVE after */
          case SND_REN:                 /* RENAME after */
            if (!getval) break;
            if ((wx = cmfld(n == SND_MOV ?
           "device and/or directory for source file after sending" :
           "new name for source file after sending",
                           "",
                           &ws,
                           n == SND_MOV ? xxstring : NULL
                           )) < 0) {
                if (wx == -3) {
                    printf("%s\n", n == SND_MOV ?
                           "?Destination required" :
                           "?New name required"
                           );
                    wx = -9;
                }
                goto xgetx;
            }
            ws = brstrip(ws);
            makestr(&pv[n].sval, *ws ? ws : NULL); /* Empty clears it */
            pv[n].ival = pv[n].sval ? 1 : -1;
            break;

          case SND_ASN:                 /* As-name */
            if (!getval) break;
            if (mget) {
                printf("?Sorry, as-name not allowed with MGET\n");
                wx = -9;
                goto xgetx;
            }
            if (
#ifdef COMMENT
                (wx = cmfld("Name to store it under","",&ws,NULL))
#else
                (wx = cmfld("Name to store it under","",&ws,xxstring))
#endif  /* COMMENT */
                < 0)
              goto xgetx;
            ws = brstrip(ws);
            if (*ws) {
                makestr(&pv[n].sval,ws);
                if (pv[n].sval)
                  pv[n].ival = 1;
            }
            break;

#ifdef PIPESEND
          case SND_FLT:                 /* Filter */
            debug(F101,"xget /filter getval","",getval);
            if (!getval) break;
            if ((wx = cmfld("Filter program to receive through",
                           "",&ws,NULL)) < 0) {
                if (wx == -3)
                  ws = "";
                else
                  goto xgetx;
            }
            if (*ws) ws = brstrip(ws);
            wy = (int)strlen(ws);
            /* Make sure they included "\v(...)" */
            for (wx = 0; wx < wy; wx++) {
                if (ws[wx] != '\\') continue;
                if (ws[wx+1] == 'v') break;
            }
            if (wx == wy) {
                printf(
                "?Filter must contain a replacement variable for filename.\n"
                       );
                wx = -9;
                goto xgetx;
            }
            pv[n].ival = 1;
            makestr(&pv[n].sval, *ws ? ws : NULL);
            break;
#endif /* PIPESEND */

          case SND_PTH:                 /* Pathnames */
            if (!getval) {
                pv[n].ival = PATH_REL;
                break;
            }
            if ((wx = cmkey(rpathtab,nrpathtab,"","on",xxstring)) < 0)
              goto xgetx;
            pv[n].ival = wx;             /* Ditto */
            break;

          case SND_CFM:                 /* /CONFIRM */
            if (!getval) {
                pv[n].ival = CONFIRM_ON;
                break;
            }
            if ((wx = cmkey(confirmtab,nconfirmtab,"","on",xxstring)) < 0)
              goto xgetx;
            pv[n].ival = wx;
            break;

          case SND_NAM:                 /* Filenames */
            if (!getval) break;
            if ((wx = cmkey(fntab,nfntab,"","converted",xxstring)) < 0)
              goto xgetx;
            pv[n].ival = wx;
            break;

          case SND_PRO:                 /* Protocol to use */
            if (!getval) break;
            if ((wx = cmkey(protos,nprotos,"File-transfer protocol","",
                           xxstring)) < 0) {
                if (wx == -3)
                  wx = 0;
                else
                  goto xgetx;
            }
            debug(F111,"xget /proto",atmbuf,wx);
            pv[n].ival = wx;
            if (konly && wx != PROTO_K) {
                printf(
"?Sorry, this command works only with Kermit protocol\n"
                       );
                wx = -9;
                goto xgetx;
            }
            break;

          default:
            printf("?Unexpected switch value - %d\n",cmresult.nresult);
            wx = -9;
            goto xgetx;
        }
    }
    debug(F101,"xget cmresult fcode","",cmresult.fcode);

    cmarg = line;                       /* Initialize string pointers */
    cmarg2 = tmpbuf;
    asname = 0;
    line[0] = NUL;                      /* and buffers. */
    tmpbuf[0] = NUL;

    switch (cmresult.fcode) {           /* How did we get out of switch loop */
      case _CMFLD:                      /* (3) Remote filespec */
        ckstrncpy(line,cmresult.sresult,LINBUFSIZ);
        break;
      case _CMTXT:                      /* (4) As-name */
        if (rcvcmd) {
            ckstrncpy(tmpbuf,cmresult.sresult,TMPBUFSIZ);
            if ((int)strlen(tmpbuf) > 0)
              asname = 1;
        } else {
            ckstrncpy(line,cmresult.sresult,LINBUFSIZ);
        }
        /* Fall through */
      case _CMCFM:                      /* (6) Confirmation */
        confirmed = 1;
        break;
      default:
        printf("?Unexpected function code: %d\n",cmresult.fcode);
        wx = -9;
        goto xgetx;
    }
    debug(F110,"xget string",cmarg,0);
    debug(F101,"xget confirmed","",confirmed);

    /*
      cmarg holds the request text as typed, with its braces and
      doublequotes.  cmtxt() and cmfld() only find where the field
      ends, and xxstring() has resolved backslash escapes.

      For MGET the text can name several files, each grouped with
      braces or doublequotes.  cksplit(), as xwords() uses it, splits
      the text into names without their delimiters.  GET, REGET and
      RETRIEVE take one name, and brstrip() removes its delimiters.

      brquote() then puts each name that holds a space or starts with
      '{' in braces, so that fnsplit() at the far end keeps it whole.
      The far end does not need to know doublequote grouping.
    */
    if (mget) {
        struct stringarray * sa;
        char qbuf[LINBUFSIZ*2];
        char newline[LINBUFSIZ];
        int i9, len = 0;

        sa = cksplit(1,0,cmarg," ","ALL",1+2,0,0,1);
        newline[0] = NUL;
        if (sa && sa->a_size > 0 && sa->a_head) {
            for (i9 = 1; i9 <= sa->a_size; i9++) { /* cksplit() is 1-indexed */
                if (!sa->a_head[i9]) continue;
                brquote(sa->a_head[i9],qbuf,sizeof(qbuf));
                if (len > 0 && len < LINBUFSIZ - 1)
                  newline[len++] = ' ';
                ckstrncpy(newline+len,qbuf,LINBUFSIZ-len);
                len = (int)strlen(newline);
            }
        }
        ckstrncpy(line,newline,LINBUFSIZ);
    } else if (*cmarg) {
        char qbuf[LINBUFSIZ*2];

        cmarg = brstrip(cmarg);         /* Strip any braces */
        brquote(cmarg,qbuf,sizeof(qbuf));
        ckstrncpy(line,qbuf,LINBUFSIZ);
    }
    cmarg = line;

    if (!confirmed) {                   /* CR not typed yet, get more fields */
        if (pv[SND_CMD].ival > 0) {
            debug(F100,"xget calling cmtxt","",0);
            wx = cmtxt("Local command to pipe into","",&ws,NULL);
            if (wx < 0 && wx != -3) goto xgetx;
            if (wx != -3) {
                ckstrncpy(tmpbuf,ws,TMPBUFSIZ);
                asname = 1;
            }
        } else if (!rcvcmd) {
#ifdef VMS
            /* cmofi() fails if you give it a directory name */
            wx = cmfld("Name or directory for incoming file","",&ws,NULL);
            debug(F111,"xget cmfld",ws,wx);
#else
            wx = cmofi("Name or directory for incoming file","",&ws,NULL);
            debug(F111,"xget cmofi",ws,wx);
#endif /* VMS */
            if (wx < 0 && wx != -3) goto xgetx;
            if (wx != -3) {
                ckstrncpy(tmpbuf,ws,TMPBUFSIZ);
                if ((wx = cmcfm()) < 0) goto xgetx;
                asname = 1;
            }
        }
    }
    /* Arrive here with cmarg and cmarg2 all set */

    debug(F111,"xget asname",cmarg2,asname);
    if (!asname) {
        if (pv[SND_ASN].sval)
          ckstrncpy(tmpbuf,pv[SND_ASN].sval,TMPBUFSIZ);
        else
          tmpbuf[0] = NUL;
    }
    cmarg2 = brstrip(cmarg2);           /* Strip outer braces if any. */
    debug(F110,"xget cmarg",cmarg,0);
    debug(F110,"xget cmarg2",cmarg2,0);

    if (!*cmarg &&
        (cx == XXGET || cx == XXREGET || cx == XXCGET || cx == XXMGET)) {
        printf("?A remote file specification is required\n");
        wx = -9;
        goto xgetx;
    }
#ifdef PIPESEND
    if (pv[SND_CMD].ival > 0) {         /* /COMMAND sets pipesend flag */
        wx = -9;
        if (!*cmarg2) {
            printf("?Command required\n");
            goto xgetx;
        } else if (nopush) {
            printf("?Sorry, system command access is disabled\n");
            goto xgetx;
        } else if (rcvfilter) {
            printf("?Sorry, no GET /COMMAND while RECEIVE FILTER selected\n");
            goto xgetx;
        } else
          pipesend = 1;
    }
    debug(F101,"xget /COMMAND pipesend","",pipesend);
#endif /* PIPESEND */

#ifdef CK_RESEND
    if (pv[SND_RES].ival > 0) {         /* REGET or GET /RECOVER */
#ifdef RECURSIVE
        if (pv[SND_REC].ival > 0) {     /* RECURSIVE */
#ifdef COMMENT
            printf("?Unsupported option combination: /RECOVER /RECURSIVE\n");
            wx = -9;
            goto xgetx;
#else
            opkt = 1;
#endif /* COMMENT */
        }
#endif /* RECURSIVE */
        if (pv[SND_DEL].ival > 0) {     /* /DELETE */
#ifdef COMMENT
            printf("?Unsupported option combination: /RECOVER /DELETE\n");
            wx = -9;
            goto xgetx;
#else
            opkt = 1;
#endif /* COMMENT */
        }
    }
#endif /* CK_RESEND */

    if (pv[SND_EXC].ival > 0)           /* /EXCEPT */
      makelist(pv[SND_EXC].sval,rcvexcept,NSNDEXCEPT);

#ifdef IKS_OPTION
    if (!rcvcmd
#ifdef CK_XYZ
         && protocol == PROTO_K
#endif /* CK_XYZ */
         ) {
        if (!iks_wait(KERMIT_REQ_START,1)) {
            printf(
              "?A Kermit Server is not available to process this command\n");
            wx = -9;                     /* correct the return code */
            goto xgetx;
        }
    }
#endif /* IKS_OPTION */

#ifdef CK_XYZ
    {
        int po, pg;                     /* (for clarity) */
        po = pv[SND_PRO].ival;          /* /PROTOCOL option */
        pg = protocol;                  /* Protocol global  */
        if ((rcvcmd && !*cmarg2) &&     /* If no as-name was given */
            /* and /PROTOCOL is XMODEM or global protocol is XMODEM... */
            ((po <  0 && (pg == PROTO_X || pg == PROTO_XC)) ||
             (po > -1 && (po == PROTO_X || po == PROTO_XC)))
            ) {
            printf(
"Sorry, you must specify a name when receiving a file with XMODEM protocol\n"
                   );
            wx = -9;
            goto xgetx;
        }
    }
#endif /* CK_XYZ */

#ifdef RECURSIVE
    if (pv[SND_REC].ival > 0) {         /* RECURSIVE */
        recursive = 1;
        pv[SND_PTH].ival = PATH_REL;    /* Implies relative pathnames too */
    }
#endif /* RECURSIVE */

    if (pv[SND_PIP].ival > -1) {
        g_usepipes = usepipes;
        usepipes = pv[SND_PIP].ival;
    }

    /* Save global protocol parameters */

    g_proto = protocol;
#ifdef CK_LABELED
    g_lf_opts = lf_opts;                /* Save labeled transfer options */
#endif /* CK_LABELED */
    g_urpsiz = urpsiz;                  /* Receive packet length */
    g_spsizf = spsizf;                  /* Send packet length flag */
    g_spsiz = spsiz;                    /* Send packet length */
    g_spsizr = spsizr;                  /* etc etc */
    g_spmax = spmax;
    g_wslotr = wslotr;
    g_prefixing = prefixing;
    g_fncact = fncact;
    g_fncnv = fncnv;
    g_fnspath = fnspath;
    g_fnrpath = fnrpath;
    g_xfrxla = xfrxla;

    if (pv[SND_PRO].ival > -1) {        /* Change according to switch */
        protocol = pv[SND_PRO].ival;
        if (ptab[protocol].rpktlen > -1)   /* copied from initproto() */
            urpsiz = ptab[protocol].rpktlen;
        if (ptab[protocol].spktflg > -1)
            spsizf = ptab[protocol].spktflg;
        if (ptab[protocol].spktlen > -1) {
            spsiz = ptab[protocol].spktlen;
            if (spsizf)
                spsizr = spmax = spsiz;
        }
        if (ptab[protocol].winsize > -1)
            wslotr = ptab[protocol].winsize;
        if (ptab[protocol].prefix > -1)
            prefixing = ptab[protocol].prefix;
        if (ptab[protocol].fnca > -1)
            fncact  = ptab[protocol].fnca;
        if (ptab[protocol].fncn > -1)
            fncnv   = ptab[protocol].fncn;
        if (ptab[protocol].fnsp > -1)
            fnspath = ptab[protocol].fnsp;
        if (ptab[protocol].fnrp > -1)
            fnrpath = ptab[protocol].fnrp;
    }
    debug(F101,"xget protocol","",protocol);
    debug(F111,"xget cmarg2",cmarg2,xfermode);

    g_xfermode = xfermode;
    g_binary = binary;
    if (pv[SND_BIN].ival > 0) {         /* Change according to switch */
        xfermode = XMODE_M;
        binary = XYFT_B;                /* FILE TYPE BINARY */
        omode = GMOD_BIN;               /* O-Packet mode */
        debug(F101,"doxget /BINARY xfermode","",xfermode);
    } else if (pv[SND_TXT].ival > 0) {  /* Ditto for /TEXT */
        xfermode = XMODE_M;
        binary = XYFT_T;
        omode = GMOD_TXT;
        debug(F101,"doxget /TEXT xfermode","",xfermode);
    } else if (pv[SND_IMG].ival > 0) {
        xfermode = XMODE_M;
#ifdef VMS
        binary = XYFT_I;
#else
        binary = XYFT_B;
#endif /* VMS */
        omode = GMOD_TXT;
        debug(F101,"doxget /IMAGE xfermode","",xfermode);
    }
#ifdef CK_LABELED
    else if (pv[SND_LBL].ival > 0) {
        xfermode = XMODE_M;
        binary = XYFT_L;
        omode = GMOD_LBL;
        debug(F101,"doxget /LABELED xfermode","",xfermode);
    }
#endif /* CK_LABELED */
    debug(F101,"xget binary","",binary);
    debug(F101,"xget omode","",omode);

    if (pv[SND_XPA].ival > 0)           /* /TRANSPARENT */
      xfrxla = 0;                       /* Don't translate character sets */

#ifdef PIPESEND
    if (pv[SND_FLT].ival > 0)
      makestr(&rcvfilter,pv[SND_FLT].sval);
#endif /* PIPESEND */

#ifdef CK_TMPDIR
    if (pv[SND_MOV].ival > 0) {
        int len;
        char * p = pv[SND_MOV].sval;
#ifdef CK_LOGIN
        if (isguest) {
            printf("?Sorry, /MOVE-TO not available to guests\n");
            wx = -9;
            goto xgetx;
        }
#endif /* CK_LOGIN */
        len = (int)strlen(p);
        if (!isdir(p)) {                /* Check directory */
#ifdef CK_MKDIR
            char * s = NULL;
            s = (char *)malloc(len + 4);
            if (s) {
                strcpy(s,p);            /* safe */
#ifdef datageneral
                if (s[len-1] != ':') { s[len++] = ':'; s[len] = NUL; }
#else
                if (s[len-1] != '/') { s[len++] = '/'; s[len] = NUL; }
#endif /* datageneral */
                s[len++] = 'X';
                s[len] = NUL;
                wx = zmkdir(s);
                free(s);
                if (wx < 0) {
                    printf("?Can't create \"%s\"\n",p);
                    wx = -9;
                    goto xgetx;
                }
            }
#else
            printf("?Directory \"%s\" not found\n",p);
            wx = -9;
            goto xgetx;
#endif /* CK_MKDIR */
        }
        zfnqfp(p,LINBUFSIZ,line);
        makestr(&rcv_move,line);
    }
#endif /* CK_TMPDIR */

    if (pv[SND_REN].ival > 0) {         /* /RENAME-TO:name */
        char * p = pv[SND_REN].sval;
#ifdef CK_LOGIN
        if (isguest) {
            printf("?Sorry, /RENAME-TO not available to guests\n");
            wx = -9;
            goto xgetx;
        }
#endif /* CK_LOGIN */
        if (!p) p = "";
        if (!*p) {
            printf("?New name required for /RENAME\n");
            wx = -9;
            goto xgetx;
        }
        p = brstrip(p);
        makestr(&rcv_rename,p);
        debug(F110,"xget rcv_rename","",0);
    }

#ifdef CALIBRATE
    if (pv[SND_CAL].ival > 0)
      calibrate = (CK_OFF_T)1;
#endif /* CALIBRATE */
    g_displa = fdispla;
    if (pv[SND_SHH].ival > 0)
      fdispla = 0;
    debug(F101,"xget display","",fdispla);

    if (pv[SND_NAM].ival > -1) {        /* /FILENAMES */
        g_fncnv = fncnv;                /* Save global value */
        fncnv = pv[SND_NAM].ival;
        debug(F101,"xsend fncnv","",fncnv);
        /* We should also handle O packet filename option here */
        /* but we don't really need to since WHATAMI already handles it */
    }
    if (pv[SND_PTH].ival > -1) {        /* PATHNAMES */
        g_rpath = fnrpath;              /* Save global values */
        fnrpath = pv[SND_PTH].ival;
        debug(F101,"xsend fnrpath","",fnrpath);
#ifndef NZLTOR
        if (fnrpath != PATH_OFF) {
            g_fncnv = fncnv;
            fncnv = XYFN_L;
            debug(F101,"xsend fncnv","",fncnv);
        }
        /* We should also handle O packet pathname option here */
        /* but we don't really need to since WHATAMI already handles it */
#endif /* NZLTOR */
    }

    /* Set protocol start state */

    if (opkt) {                         /* Extended GET Options*/
        sstate = (CHAR) 'o';
        oopts = 0;
        if (pv[SND_DEL].ival > 0) oopts |= GOPT_DEL; /* GET /DELETE */
        if (pv[SND_RES].ival > 0) oopts |= GOPT_RES; /* GET /RECOVER */
        if (pv[SND_REC].ival > 0) oopts |= GOPT_REC; /* GET /RECURSIVE */
    } else if (rcvcmd)
      sstate = (CHAR) 'v';              /* RECEIVE or CRECEIVE */
    else if (pv[SND_DEL].ival > 0)
      sstate = (CHAR) 'h';              /* GET /DELETE (= RETRIEVE) */
    else if (pv[SND_RES].ival > 0)
      sstate = (CHAR) 'j';              /* GET /RECOVER (= REGET) */
    else
      sstate = (CHAR) 'r';              /* Regular GET */
    getcmd = 1;
    debug(F000,"xget sstate","",sstate);
#ifdef MAC
    what = W_RECV;
    scrcreate();
#endif /* MAC */
    if (local) {
        if (pv[SND_SHH].ival != 0)
          displa = 1;
        if (protocol == PROTO_K)        /* fdc 20070108 */
          ttflui();
    }
    wx = 0;
#ifdef PIPESEND
    if (pipesend)
      goto xgetx;
#endif /* PIPESEND */

#ifdef CK_TMPDIR
/*
  cmarg2 is also allowed to be a device or directory name;
  even the name of a directory that doesn't exist.
*/
    wy = (int)strlen(cmarg2);
    debug(F111,"xget strlen(cmarg2)",cmarg2,wy);
    if ((wy > 0) &&
#ifdef OS2
        ((isalpha(cmarg2[0]) &&
         cmarg2[1] == ':' &&
         cmarg2[2] == NUL) ||
        (cmarg[wy-1] == '/' || cmarg[wy-1] == '\\') ||
        isdir(cmarg2))
#else
#ifdef UNIXOROSK
        (cmarg2[wy-1] == '/' || isdir(cmarg2))
#else
#ifdef VMS
        (cmarg2[wy-1] == ']' || cmarg2[wy-1] == '>' || isdir(cmarg2))
#else
#ifdef STRATUS
        (cmarg2[wy-1] == '>' || isdir(cmarg2))
#else
#ifdef datageneral
        (cmarg2[wy-1] == ':' || cmarg[0] == ':' || isdir(cmarg2))
#else
        isdir(cmarg2)
#endif /* datageneral */
#endif /* STRATUS */
#endif /* VMS */
#endif /* UNIXOROSK */
#endif /* OS2 */
        ) {
        debug(F110,"doxget RECEIVE cmarg2 disk or dir",cmarg2,0);
        if (!f_tmpdir) {
            ws = zgtdir();
            if (ws) {
                ckstrncpy(savdir,ws,TMPDIRLEN); /* remember old disk/dir */
                f_tmpdir = 1;   /* and that we did this */
            } else {
                printf("?Can't get current directory\n");
                cmarg2 = "";
                f_tmpdir = 0;
                wx = -9;
                goto xgetx;
            }
#ifdef CK_MKDIR
            /* wx is the return code, so these steps use locals */
            if (zchki(cmarg2) == -1) {   /* Does as-name exist? */
                char * p = NULL;        /* Try to create it */
                int len = (int)strlen(cmarg2);
                if ((p = (char *)malloc(len+4))) {
                    int rc;
                    sprintf(p,"%s%s",cmarg2,"x.x"); /* SAFE (prechecked) */
                    rc = zmkdir(p);
                    free(p);
                    if (rc < 0) {
                        printf("?Can't create %s\n",cmarg2);
                        wx = -9;
                        goto xgetx;
                    }
                }
            }
#endif /* CK_MKDIR */
            if (!zchdir(cmarg2)) {      /* change to given disk/directory, */
                printf("?Can't access %s\n",cmarg2);
                wx = -9;
                goto xgetx;
            }
            cmarg2 = "";
        }
    }
#endif /* CK_TMPDIR */

    rq_confirm_start(cmarg,rcvcmd,(pv[SND_REC].ival > 0),pv[SND_CFM].ival);
    rq_confirm_asname(cmarg2);

    ckstrncpy(fspec,cmarg,CKMAXPATH);   /* Note - this is a REMOTE filespec */
    debug(F111,"xget fspec",fspec,fspeclen);
    debug(F110,"xget cmarg2",cmarg2,0);

  xgetx:
    for (i = 0; i < SND_MAX; i++)
      if (pv[i].sval)
        free(pv[i].sval);
    return(wx);
}
#endif /* NOXFER */

#ifndef NOSPL

/*
  D O G T A  --  Do _GETARGS or _PUTARGS Command.

  Used by IF, FOR, WHILE, and SWITCH, each of which are implemented as
  2-level macros; the first level defines the macro, the second runs it.
  This routine hides the fact that they are macros by importing the
  macro arguments (if any) from two levels up, to make them available
  in the IF, FOR, SWITCH, and WHILE commands themselves; for example as
  loop indices, etc, and within the IF/FOR/WHILE/SWITCH body itself.
  _PUTARGS is in case we changed any of these variables or used SHIFT
  on them, so the new values won't be lost as we pop up the stack.
*/
int
#ifdef CK_ANSIC
dogta( int cx )
#else
dogta(cx) int cx;
#endif /* CK_ANSIC */
{
    int i;
    char c, *p,  gmbuf[4];
    extern int topargc, cmdint;
    extern char ** topxarg;

    debug(F100,"GETARGS: dogta entry cx","",cx);
    if ((wy = cmcfm()) < 0)
      return(wy);
    debug(F101," dogta maclvl","",maclvl);
    if (cx == XXGTA) {
        debug(F101," dogta _GETARGS maclvl","",maclvl);
    } else if (cx == XXPTA) {
        debug(F101," dogta _PUTARGS maclvl","",maclvl);
    } else {
        return(-2);
    }
    if (maclvl < 1)
      return(success = 0);

    /* Make new copies of macro arguments /%0..9 */

    gmbuf[0] = '%'; gmbuf[1] = '0'; gmbuf[2] = NUL; /* Argument name buf */

    if (cx == XXPTA) {                  /* Go NOINT because _PUTARGS */
        if (cmdint)                     /* temporarily changes maclvl. */
          connoi();                     /* Interrupts OFF. */
    }
    for (i = 0; i < 10; i++) {          /* For all args */
        c = (char) (i + '0');           /* Make name */
        gmbuf[1] = (char) c;             /* Insert digit */
        if (cx == XXGTA) {              /* Get arg from level-minus-2 */
            if (maclvl == 1)            /* At level 1, use globals 0..9 */
              p = g_var[(unsigned char)c];
            else p = m_arg[maclvl-2][i];   /* Otherwise they're on the stack */
            debug(F111," dogta _GETARGS m_arg addmac var i",gmbuf,i);
            debug(F111," dogta _GETARGS m_arg addmac def i",p,i);
            addmac(gmbuf,p);
#ifdef COMMENT
            if (maclvl > 1)
              makestr(&(m_line[maclvl]),m_line[maclvl-2]);
#endif /* COMMENT */
        } else if (cx == XXPTA) {       /* Put args level+2 */
            maclvl -= 2;                /* This is gross, it's because we're */
            addmac(gmbuf,m_arg[maclvl+2][i]); /* adding macros two levels up */
            maclvl += 2;                     /* and addmac() uses maclvl. */
            count[cmdlvl - 2]  = count[cmdlvl];
            intime[cmdlvl - 2] = intime[cmdlvl];
            inpcas[cmdlvl - 2] = inpcas[cmdlvl];
            takerr[cmdlvl - 2] = takerr[cmdlvl];
            merror[cmdlvl - 2] = merror[cmdlvl];
            xquiet[cmdlvl - 2] = xquiet[cmdlvl];
            xvarev[cmdlvl - 2] = xvarev[cmdlvl];
        } else return(success = 0);     /* Bad call to this routine */
    }
    if (cx == XXPTA) {                  /* Restore interrupts if we */
        if (cmdint)                     /* turned them off above. */
          conint(trap,stptrap);
    }
    /* Now take care of the argument vector array \&_[], \v(return), */
    /* and \v(argc) by just copying the pointers. */

    if (cx == XXGTA) {                  /* GETARGS from 2 levels up */
        debug(F101," dogta _GETARGS m_xarg maclvl","",maclvl);
        if (maclvl == 1) {
            debug(F100," dogta _GETARGS m_xarg top level","",0);
            a_ptr[0] = topxarg;         /* \&_[] array */
            a_dim[0] = topargc - 1;     /* Dimension doesn't include [0] */
            m_xarg[maclvl] = topxarg;
            n_xarg[maclvl] = topargc;   /* But \v(argc) does include \%0 */
            macargc[maclvl] = topargc;
            makestr(&(mrval[maclvl+1]),mrval[0]); /* (see vnlook()) */
        } else {
            debug(F100," dogta _GETARGS m_xarg in macro","",0);
            a_ptr[0] = m_xarg[maclvl-2];
            a_dim[0] = n_xarg[maclvl-2];
            m_xarg[maclvl] = m_xarg[maclvl-2];
            n_xarg[maclvl] = n_xarg[maclvl-2];
            macargc[maclvl] = n_xarg[maclvl-2];
            makestr(&(mrval[maclvl+1]),mrval[maclvl-1]); /* (see vnlook()) */
        }
    } else {                            /* PUTARGS 2 levels up */
        if (maclvl > 1) {
            a_ptr[0] = m_xarg[maclvl];
            m_xarg[maclvl-2] = m_xarg[maclvl];
            a_dim[0] = n_xarg[maclvl];
            n_xarg[maclvl-2] = n_xarg[maclvl];
            macargc[maclvl-2] = n_xarg[maclvl];
        }
    }
    return(1);                  /* Internal command - don't change success */
}
#endif /* NOSPL */

#ifndef NOSPL
/*
  Do the GOTO and [_]FORWARD commands.
  s = Label to search for, cx = function code: XXGOTO, XXFWD, or XXXFWD.
*/
int
#ifdef CK_ANSIC
dogoto( char *s, int cx )
#else
dogoto(s, cx) char *s; int cx;
#endif /* CK_ANSIC */
{
    int j, x, y, z, bc;
    int empty = 0, stopflg = 0;
    char * cmd;                         /* Name of this command */
    char tmplbl[LBLSIZ+1], *glp;         /* Current label from cmd stream */
    char tmp2[LBLSIZ+1];                /* SWITCH label conversion buffer */
    char tmp3[LBLSIZ+1];                /* Target label */

    stopflg = (cx == XXXFWD);           /* _FORWARD (used in SWITCH) */
    bc = 0;                             /* Brace counter */

    cmd = (cx == XXGOTO) ? "GOTO" : ((cx == XXFWD) ? "FORWARD" : "_FORWARD");
    if (!s) s = "";
    if (!*s) empty = 1;

#ifdef DEBUG
    if (deblog) {
        debug(F111,"GOTO command",cmd,cx);
        debug(F101,"GOTO cmdlvl","",cmdlvl);
        debug(F101,"GOTO maclvl","",maclvl);
        debug(F101,"GOTO tlevel","",tlevel);
        debug(F111,"GOTO target",s,empty);
    }
#endif /* DEBUG */
    debug(F110,cmd,s,0);
    x = ckstrncpy(tmp3+1,s,LBLSIZ);
    debug(F101,"GOTO target len","",x);
    debug(F101,"GOTO target at x","",s[x]);
    if (s[x]) {
        debug(F100,"GOTO target overflow","",0);
        printf("?GOTO target or SWITCH case label too long\n");
        if (stopflg) dostop();          /* If in SWITCH return to prompt */
        return(success = 0);
    }
    s = tmp3+1;
    if (*s != ':') {                    /* Make copy of label */
        tmp3[0] = ':';                  /* guaranteed to start with ":" */
        s--;
    }
    if (!stopflg && !empty) {
        if (s[1] == '.' || s[1] == SP || s[1] == NUL) {
            printf("?Bad label syntax - '%s'\n",s);
            if (stopflg) dostop();      /* If in SWITCH return to prompt */
            return(success = 0);
        }
    }
    if (cmdlvl == 0) {
        printf("?Sorry, %s only works in a command file or macro\n",cmd);
        return(success = 0);
    }
    y = (int)strlen(s);                      /* y = length of target label */
    debug(F111,cmd,s,y);

    while (cmdlvl > 0) {                /* As long as not at top level... */
        if (cmdstk[cmdlvl].src == CMD_MD) { /* GOTO inside macro */
            int i, m, flag;
            char *xp, *gtp;

            /* GOTO: rewind the macro; FORWARD: start at current position */

            glp = (cx == XXGOTO) ? macx[maclvl] : macp[maclvl];
            m = (int)strlen(glp);
            debug(F111,"GOTO in macro",glp,m);

            flag = 1;                   /* flag for valid label position */
            for (i = 0; i < m; i++,glp++) { /* search macro body for label */
                if (*glp == '{')         /* But only at this level */
                  bc++;                 /* Anything inside braces is off */
                else if (*glp == '}')    /* limits. */
                  bc--;
                if (stopflg && bc > 0)  /* This is good for SWITCH */
                  continue;             /* but interferes with WHILE, etc. */
                if (*glp == ',') {
                    flag = 1;
                    continue;
                }
                if (flag) {             /* If in valid label position */
                    if (*glp == SP)      /* eat leading spaces */
                      continue;
                    if (*glp != ':') {   /* Look for label introducer */
                        flag = 0;       /* this isn't it */
                        continue;       /* keep looking */
                    }
                }
                if (!flag)              /* We don't have a label */
                  continue;             /*  so keep looking... */
                xp = glp; gtp = tmplbl;   /* Copy the label from the macro */
                j = 0;                  /* to make it null-terminated */
                while ((*gtp = *xp)) {
                    if (j++ > LBLSIZ-1) { /* j = length of word from macro */
                        printf("?GOTO target or SWITCH case label too long\n");
                        if (stopflg) dostop(); /* Return to prompt */
                        return(success = 0);
                    }
                    if (!*gtp || *gtp == ',') /* Look for end of word */
                      break;
                    else gtp++, xp++;    /* Next character */
                }
                *gtp = NUL;              /* In case we stopped early */
                /* Now do caseless string comparison, using longest length */
                debug(F111,"macro GOTO label",s,y);
                debug(F111,"macro target label",tmplbl,j);
                if (stopflg) {          /* Allow variables as SWITCH labels */
                    int n = LBLSIZ - 1;
                    char * p = tmp2;
                    zzstring(tmplbl,&p,&n);
                    if (n < 0) {
                        printf("?GOTO target or SWITCH case label too long\n");
                        if (stopflg) dostop(); /* Return to prompt */
                        return(0);
                    }
                    ckstrncpy(tmplbl,tmp2,LBLSIZ);
                }
                debug(F111,"GOTO s",s,y);
                debug(F111,"GOTO tmplbl",tmplbl,j);
                debug(F111,"GOTO empty",ckitoa(stopflg),empty);

                if (empty) {               /* Empty target */
                    z = (!strcmp(s,":") && /* String is empty */
                         /* and Label is ":" or ":*"... */
                         (!strcmp(tmplbl,":") || !strcmp(tmplbl,":*")))
                        ? 0 : 1;
                    debug(F111,"GOTO","A",z);
                } else if (stopflg) {
                    z = ckmatch(tmplbl,s,inpcas[cmdlvl],1) ? 0 : 1;
                    debug(F111,"GOTO","B",z);
                } else {
                    z = (stopflg && inpcas[cmdlvl]) ?
                      strcmp(s,tmplbl) :
                        ckstrcmp(s,tmplbl,(y > j) ? y : j, 0);
                    debug(F111,"GOTO","C",z);
                }
                if (!z) {
                    break;
                } else if (stopflg &&
                         !ckstrcmp(":default",tmplbl,(8 > j) ? 8 : j, 0)) {
                    debug(F100,"GOTO DEFAULT","",0);
                    break;
                } else {
                    flag = 0;
                }
            }
            debug(F111,"GOTO macro i",cmd,i);
            debug(F111,"GOTO macro m",cmd,m);
            if (i >= m) {               /* Didn't find the label */
                debug(F101,"GOTO failed cmdlvl","",cmdlvl);
#ifdef COMMENT
                /* MOVED TO AFTER POPCLVL ABOUT 20 LINES DOWN 5 AUG 2002 */
                   if (stopflg)
                  return(0);
#endif /* COMMENT */
                if ((maclvl > 0) &&
                       (m_arg[maclvl-1][0]) &&
                       (cmdstk[cmdlvl].src == CMD_MD) &&
                       (!strncmp(m_arg[maclvl-1][0],"_xif",4) ||
                        !strncmp(m_arg[maclvl-1][0],"_for",4) ||
                        !strncmp(m_arg[maclvl-1][0],"_swi",4) ||
                        !strncmp(m_arg[maclvl-1][0],"_whi",4))) {
                    dogta(XXPTA);       /* Restore args */
                    debug(F101,"GOTO in XIF/FOR/WHI/SWI popping","",cmdlvl);
                    popclvl();          /* Pop an extra level */
                }
                debug(F101,"GOTO popping","",cmdlvl);
                if (!popclvl()) {       /* pop up to next higher level */
                    printf("?Label '%s' not found\n",s); /* if none */
                    return(0);          /* Quit */
                } else if (stopflg) {   /* SWITCH no case label match */
                    return(0);          /* and no DEFAULT lable. */
                } else {
                    continue;        /* otherwise look again */
                }
            }
            debug(F110,"GOTO found macro label",tmplbl,0);
            macp[maclvl] = glp;          /* set macro buffer pointer */
            return(1);
        } else if (cmdstk[cmdlvl].src == CMD_TF) {
            x = 0;                      /* GOTO issued in take file */
            debug(F111,"GOTO in TAKE file",cmd,cx);
            if (cx == XXGOTO) {         /* If GOTO, but not FORWARD, */
                rewind(tfile[tlevel]);  /* search file from beginning */
                tfline[tlevel] = 0;
            }
            while (! feof(tfile[tlevel])) {
#ifdef COMMENT
/* This is wrong - it lets us jump to labels inside inferior blocks */
                tfline[tlevel]++;
                if (fgets(line,LINBUFSIZ,tfile[tlevel]) == NULL) /* Get line */
#else
                if (getnct(line,LINBUFSIZ,tfile[tlevel],0) < 0)
#endif /* COMMENT */
                  break;                /* If no more, done, label not found */
                glp = line;              /* Got line */
                while (*glp == SP || *glp == HT)
                  glp++;                 /* Strip leading whitespace */
                if (*glp != ':') continue; /* Check for label introducer */
                while (*(glp+1) == SP) { /* Remove space between : and name */
                    *(glp+1) = ':';
                    glp++;               /* Strip leading whitespace */
                }
                tp = glp;                /* Get end of word */
                j = 0;
                while (*tp) {           /* And null-terminate it */
                    if (*tp < 33) {
                        *tp = NUL;
                        break;
                    } else tp++, j++;
                }
                if (!ckstrcmp(glp,s,(y > j) ? y : j,0)) { /* Caseless */
                    x = 1;              /* Got it */
                    break;              /* done. */
                } else if (stopflg &&
                           !ckstrcmp(":default",tmplbl,(8 > j) ? 8 : j,0)) {
                    x = 1;
                    break;
                }
            }
            if (x == 0) {               /* If not found, print message */
                debug(F101,"GOTO failed at cmdlvl","",cmdlvl);
                if (stopflg)
                  return(0);
                if (!popclvl()) {       /* pop up to next higher level */
                    printf("?Label '%s' not found\n",s); /* if none */
                    return(0);          /* quit */
                } else continue;        /* otherwise look again */
            }
            return(x);                  /* Send back return code */
        }
    }
    printf("?Stack problem in GOTO %s\n",s); /* Shouldn't see this */
    return(0);
}
#endif /* NOSPL */

/* Finish parsing and do the IF, XIF, and WHILE commands */

#ifndef NOSPL

/*  C H K V A R  --  Check (if it's a) Variable  */


#ifdef OLDCHKVAR
/*
  Crude and disgusting, but needed for OS/2, DOS, and Windows, where filenames
  have backslashes in them.  How do we know if a backslash in a filename is a
  directory separator, or if it's a Kermit backslash?  This routine does a
  rough syntax check of the next few characters and if it looks like it MIGHT
  be a variable, then it tries to evaluate it, and if the result is not empty,
  we say it's a variable, although sometimes it might not be -- some cases are
  truly ambiguous.  For example there might a DOS directory called \%a, and
  we also have a variable with the same name.  This is all for the sake of not
  having to tell PC users that they have to double all backslashes in file
  and directory names.
*/
#else
/*
  Somewhat less crude & disgusting.  The previous method was nondeterministic
  and (worse) it interfered with macro argument passing.  So now we only
  check the syntax of backslash-items to see if they are variables, but we
  do NOT check their values.
*/
#endif /* OLDCHKVAR */
/*
  Call with a string pointer pointing at the backslash of the purported
  variable.  Returns 1 if it has the syntax of a variable, 0 if not.
*/
int
#ifdef CK_ANSIC
chkvar( char *s )
#else
chkvar(s) char *s;
#endif /* CK_ANSIC */
{
    int z = 0;                          /* Return code - assume failure. */
    if (!s) s = "";                     /* Watch our for null pointers. */
    if (!*s) return(0);                 /* Empty arg so not a variable. */
    if (*s == CMDQ) {                   /* Object begins with backslash. */
        char c;
        c = s[1];                       /* Character following backslash. */
        if (c) {
            int t = 0;
            if (c == CMDQ)              /* Quoted backslash */
              return(1);
            c = (char) (islower(c) ? toupper(c) : c); /* Otherwise... */
            if (c == '%') {             /* Simple variable */
#ifdef OLDCHKVAR
                t = 1;
#else
                return(1);
#endif /* OLDCHKVAR */
            } else if (c == '&') {      /* Array */
                if (!s[2]) return(0);
                if (s[3] == '[')
                  t = ckindex("]",s,4,0,1);
#ifndef OLDCHKVAR
                return((t > 0) ? 1 : 0);
#endif /* OLDCHKVAR */
            } else if (c == '$' ||      /* Environment variable */
                       c == 'V' ||      /* Built-in variable */
                       c == 'M') {      /* Macro name */
                t = (s[2] == '(');
#ifndef OLDCHKVAR
                return((t > 0) ? 1 : 0);
#endif /* OLDCHKVAR */
            } else if (c == 'F') {      /* Function reference */
                /* Don't actually call it - it might have side effects */
                int x;
                if ((x = ckindex("(",s,3,0,1))) /* Just check syntax */
                  if ((x = ckindex(")",s,x,0,1)))
                    z = 1;
                /* Insert a better syntax check here if necessary */
            }
#ifdef OLDCHKVAR
            if (t) {
                t = 255;                /* This lets us test \v(xxx) */
                lp = line;              /* and even \f...(xxx) */
                zzstring(s,&lp,&t);     /* Evaluate it, whatever it is. */
                t = strlen(line);       /* Get its length. */
                debug(F111,"chkvar",line,t);
                z = t > 0;              /* If length > 0, it's defined */
            }
#endif /* OLDCHKVAR */
        }
    }
    return(z);
}

/*  B O O L E X P  --  Evaluate a Boolean expression  */

#define BOOLLEN 1024
static char boolval[BOOLLEN];

int
#ifdef CK_ANSIC
boolexp( int cx )
#else
boolexp(cx) int cx;
#endif /* CK_ANSIC */
{
    int x, y, z; char *s, *p;
    int parens = 0, pcount = 0, ecount = 0;
    char *q, *bx;
    struct FDB kw, nu;
#ifdef FNFLOAT
    struct FDB fl;
    CKFLOAT f1 = 0.0, f2 = 0.0;
    int f1flag = 0, f2flag = 0;
#endif /* FNFLOAT */
#ifdef OS2
    extern int keymac;
#endif /* OS2 */
    char varnam[VNAML+1];

    not = 0;                            /* Flag for whether "NOT" was seen */
    z = 0;                              /* Initial IF condition */
    ifargs = 0;                         /* Count of IF condition words */
    bx = boolval;                       /* Initialize boolean value */
    *bx = NUL;

  ifagain:
    cmfdbi(&kw,                         /* First FDB - command switches */
           _CMKEY,                      /* fcode */
           "Number, numeric-valued variable, Boolean expression, or keyword",
           "",                          /* default */
           "",                          /* addtl string data */
           nif,                         /* addtl numeric data 1: tbl size */
           0,                           /* addtl numeric data 2: 4 = silent */
           xxstring,                    /* Processing function */
           iftab,                       /* Keyword table */
           &nu                          /* Pointer to next FDB */
           );
    cmfdbi(&nu,                         /* 2nd FDB - An integer */
           _CMNUM,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* Default */
           "",                          /* addtl string data */
           0,
           0,
           xxstring,
           NULL,
#ifdef FNFLOAT
           &fl
#else
           NULL
#endif /* FNFLOAT */
           );
#ifdef FNFLOAT
    cmfdbi(&fl,                         /* A floating-point number */
           _CMFLD,                      /* fcode */
           "",                          /* hlpmsg */
           "",                          /* default */
           "",                          /* addtl string data */
           0,                           /* addtl numeric data 1 */
           0,                           /* addtl numeric data 2 */
           xxstring,
           NULL,
           NULL
           );
#endif /* FNFLOAT */
    x = cmfdb(&kw);                     /* Parse a keyword or a number */
    debug(F111,"boolval cmfdb","",x);
    if (x < 0) {
        if (x == -3)
          x = -2;
        return(x);
    }
    debug(F111,"boolval switch","",cmresult.fcode);
    switch (cmresult.fcode) {           /* What did we get? */
      case _CMFLD: {                    /* A "field" */
          int i;
          char * s9;
          s9 = cmresult.sresult;

/* fdc 2013/12/06 - Remember the variable name for error messages */
          varnam[0] = NUL;
          i = ckindex("if ",cmdbuf,0,0,0);
          if (i) {
              i += 2;
              while (cmdbuf[i] == ' ') i++;
              if (cmdbuf[i]) {
                  int j, k;
                  j = i;
                  k = 0;
                  while (cmdbuf[j] && (cmdbuf[j] != ' ')) {
                      varnam[k++] = cmdbuf[j++];
                  }
                  varnam[k] = NUL;
              }
          }
/*
  C-Kermit 9.0: This allows a macro name to serve as an
  IF condition without having to enclose it in \m(...).
*/
          if (
#ifdef FNFLOAT
              !isfloat(cmresult.sresult,0) /* Not a number */
#else
              !chknum(cmresult.sresult) /* Not a number */
#endif  /* FNFLOAT */
              ) {
              i = mlook(mactab,cmresult.sresult,nmac); /* Look it up */
              if (i > -1)               /* in the macro table */
                s9 = mactab[x].mval;     /* and get its value */
              else                      /* Otherwise if no such macro */
#ifdef COMMENT
                s9 = "0";                /* evaluate as FALSE (bad idea) */
#else
              {
                  if (varnam[0])
                    printf("?Variable %s does not have a numeric value\n",
                           varnam);
                  else
                    printf("?Not an IF condition, macro name or number: %s\n",
                           cmresult.sresult);
                  return(-9);
              }
#endif /* COMMENT */
          }
#ifdef FNFLOAT
        if (isfloat(s9,0)) {             /* A floating-point number? */
            f1 = floatval;              /* Yes, get its value */
            f1flag = 1;                 /* remember we did this */
            ifc = 9999;                 /* Set special "if-code" */
        }
#else
        if (chknum(s9)) {
            cmresult.nresult = atoi(s9);
            ifc = 9999;
            break;
        }
#endif /* FNFLOAT */
        else
          return(-2);
      }
      /* FNFLOAT: isfloat() true case shares ifc=9999 with _CMNUM */
      /* Fall through */
      case _CMNUM:                      /* A number... */
        ifc = 9999;                     /* Set special "if-code" */
        break;
      case _CMKEY:                      /* A keyword */
        ifc = cmresult.nresult;         /* Get if-code */
        break;
      default:
        return(-2);
    }
    switch (ifc) {                      /* set z = 1 for true, 0 for false */
      case 9999:                        /* Number */
#ifdef FNFLOAT
        if (f1flag) {
            z = (f1 == 0.0) ? 0 : 1;
        } else
#endif /* FNFLOAT */
        z = (cmresult.nresult == 0) ? 0 : 1;
        break;
      case XXIFLP:                      /* Left paren */
        if (pcount == 0 && ifargs > 0)
          return(-2);
        parens = 1;
        pcount++;
        ifargs++;
        *bx++ = '(';
        goto ifagain;
      case XXIFRP:                      /* Right paren */
        if (!parens)
          return(-2);
        if (--pcount < 0)
          return(-2);
        ifargs++;
        *bx++ = ')';
        *bx = NUL;
        if (pcount == 0)
          goto ifend;
        goto ifagain;
      case XXIFAN:                      /* AND (&&) */
        ifargs++;
        if (!ecount)
          return(-2);
        *bx++ = '&';
        goto ifagain;
      case XXIFOR:                      /* OR (||) */
        ifargs++;
        if (!ecount)
          return(-2);
        *bx++ = '|';
        goto ifagain;
      case XXIFNO:                      /* IF NOT [ NOT [ NOT ... ] ] */
        if (bx > boolval) {             /* evala() doesn't like cascaded */
            if (*(bx-1) == '!') {       /* unary operators... */
                *(bx-1) = NUL;          /* So here, two wrongs make a right. */
                bx--;
            } else {
                *bx++ = '!';
            }
        } else {
            *bx++ = '!';
        }
        ifargs++;
        goto ifagain;
      case XXIFTR:                      /* IF TRUE */
        z = 1;
        debug(F101,"if true","",z);
        ifargs += 1;
        break;
      case XXIFNT:                      /* IF FALSE */
        z = 0;
        debug(F101,"if true","",z);
        ifargs += 1;
        break;
      case XXIFSU:                      /* IF SUCCESS */
        z = ( success != 0 ) ? 1 : 0;
        debug(F101,"if success","",z);
        ifargs += 1;
        break;
      case XXIFFA:                      /* IF FAILURE */
        z = ( success == 0 ) ? 1 : 0;
        debug(F101,"if failure","",z);
        ifargs += 1;
        break;

      case XXIFDE:                      /* IF DEFINED */
        if ((x = cmfld("Macro or variable name","",&s,NULL)) < 0)
          return((x == -3) ? -2 : x);

        if (*s == CMDQ) {
            char * lp9;
            char line9[256];
            int t, x9;
            if (*(s+1) == 'f' || *(s+1) == 'F') { /* Built-in function */
                extern struct keytab fnctab[];
                extern int nfuncs;
                ckstrncpy(line9,s+2,256);
                if (line9[0]) {
                    lp9 = ckstrchr(line9,'(');
                    if (lp9) *lp9 = NUL;
                    x9 = lookup(fnctab,line9,nfuncs,&t);
                    z = x9 > -1;
                }
                debug(F111,"if defined function",line9,z);
            } else if (*(s+1) == 'v' || *(s+1) == 'V') { /* 8.0.200 */
                extern struct keytab vartab[];
                extern int nvars;
                z = 0;
                if (*(s+2) == '(') {
                    ckstrncpy(line9,s+3,256);
                    if (line9[0]) {
                        lp9 = ckstrchr(line9,')');
                        if (lp9) *lp9 = NUL;
                        x9 = lookup(vartab,line9,nvars,&t);
                        z = x9 > -1;
                        if (z) {        /* 8.0.203 */
                            int t9;      /* It must have a value to succeed */
                            t9 = 255;    /* as in C-Kermit 6.0 and 7.0 */
                            lp9 = line9;  /* (broken in 8.0.200-201) */
                            zzstring(s,&lp9,&t9);
                            t9 = (int)strlen(line9);
                            z = line9[0] ? 1 : 0;
                        }
                    }
                }
                debug(F111,"if defined variable",line9,z);
            } else {
                z = chkvar(s);          /* Starts with backslash */
                if (z > 0) {            /* Yes... */
                    t = 255;            /* than buffer so if zzstring fails  */
                    lp9 = line9;        /* check for that -- overflow means */
                    line9[0] = NUL;      /* the quantity is defined. */
                    x9 = zzstring(s,&lp9,&t);
                    if ((x9 < 0 && t != 255) || !line9[0])
                      z = 0;
                    debug(F111,"if defined zzstring",line9,z);
                    debug(F101,"if defined zzstring t","",t);
                }
            }
        } else {
            z = (mxlook(mactab,s,nmac) > -1); /* Look for exact match */
        }
        debug(F111,"if defined final",s,z);
        ifargs += 2;
        break;

      case XXIFDC: {                    /* IF DECLARED */
          char * lp9;
          char line9[32];
          int j, k, t, x9;
          if ((x9 = cmfld("Array name","",&s,NULL)) < 0)
            return((x9 == -3) ? -2 : x9);
          if (*s == CMDQ) {
              if (*(s+1) != '&') {
                  t = 31;
                  lp9 = line9;
                  line9[0] = NUL;
                  x9 = zzstring(s,&lp9,&t);
                  s = line9;
              }
          }
          z = 0;
          if ((x9 = arraybounds(s,&j,&k)) > -1) {
              if (a_ptr[x9]) {
                  if (j < 1)
                    z = 1;
                  else if (j <= a_dim[x9])
                    z = 1;
                  if (z == 1 && k > a_dim[x9])
                    z = 0;
              }
          }
          break;
      }
      case XXIFBG:                      /* IF BACKGROUND */
      case XXIFFG:                      /* IF FOREGROUND */
        bgchk();                        /* Check background status */
        if (ifc == XXIFFG)              /* Foreground */
          z = pflag ? 1 : 0;
        else z = pflag ? 0 : 1;         /* Background */
        ifargs += 1;
        break;

      case XXIFCO:                      /* IF COUNT */
        z = ( --count[cmdlvl] > 0 );
        if (cx == XXWHI) count[cmdlvl] += 2; /* Don't ask... */
        debug(F101,"if count","",z);
        ifargs += 1;
        break;

      case XXIFEX:                      /* IF EXIST */
#ifdef CK_TMPDIR
      case XXIFDI:                      /* IF DIRECTORY */
#endif /* CK_TMPDIR */
      case XXIFAB:                      /* IF ABSOLUTE */
      case XXIFLN:                      /* IF LINK */
        if ((x = cmfld(
                       ((ifc == XXIFDI) ? "Directory name" : "File"),
                       "",&s,
#ifdef OS2
                       NULL             /* This allows \'s in filenames */
#else
                       xxstring
#endif /* OS2 */
                       )) < 0) {
            if (x == -3) {
                extern int cmflgs;
                if (cmflgs == 1) {
                    printf("?File or directory name required\n");
                    return(-9);
                }
            } else return(x);
        }
        s = brstrip(s);
#ifdef UNIX
        if (ifc == XXIFLN) {
            z = isalink(s);
        } else
#endif  /* UNIX */
        if (ifc == XXIFAB) {
            z = isabsolute(s);
        } else if (ifc == XXIFEX) {
            z = (zgetfs(s) > -1L);
            debug(F101,"if exist 1","",z);
#ifdef OS2
            if (!z) {                   /* File not found. */
                int t;                  /* Try expanding variables */
                t = LINBUFSIZ-1;        /* and looking again. */
                lp = line;
                zzstring(s,&lp,&t);
                s = line;
                z = ( zchki(s) > -1L );
                debug(F101,"if exist 2","",z);
            }
#endif /* OS2 */
#ifdef CK_TMPDIR
        } else {
#ifdef VMS
            z = (zchki(s) == -2)
#else
/* Because this doesn't catch $DISK1:[FOO]BLAH.DIR;1 */
            z = isdir(s)
#ifdef OS2
              || (isalpha(s[0]) && s[1] == ':' && s[2] == NUL)
#endif /* OS2 */
#endif /* VMS */
              ;
            debug(F101,"if directory 1","",z);

            if (!z) {                   /* File not found. */
                int t;                  /* Try expanding variables */
                t = LINBUFSIZ-1;        /* and looking again. */
                lp = line;
                zzstring(s,&lp,&t);
                s = line;
                z = isdir(s)
#ifdef OS2
                  || (isalpha(s[0]) && s[1] == ':' && s[2] == NUL)
#endif /* OS2 */
                    ;
                debug(F101,"if directory 2","",z);
            }
#endif /* CK_TMPDIR */
        }
        ifargs += 2;
        break;

      case XXIFEQ:                      /* IF EQUAL (string comparison) */
      case XXIFLL:                      /* IF Lexically Less Than */
      case XXIFLLE:                     /* IF Lexically Less Than or Equal */
      case XXIFLG:                      /* If Lexically Greater Than */
      case XXIFLGE:                     /* If Lexically Greater Than or Equal*/
      case XXIFNN:                      /* If Lexically No Equal */
        if ((x = cmfld("first word or variable name","",&s,xxstring)) < 0) {
            if (x == -3) {
                printf("?Text required\n");
                return(-9);
            } else return(x);
        }
        s = brstrip(s);                 /* Strip braces */
        x = (int)strlen(s);
        if (x > LINBUFSIZ-1) {
            printf("?IF: strings too long\n");
            return(-2);
        }
        lp = line;                      /* lp points to first string */
        ckstrncpy(line,s,LINBUFSIZ);
        if ((y = cmfld("second word or variable name","",&s,xxstring)) < 0) {
            if (y == -3) {
                printf("?Text required\n");
                return(-9);
            } else return(y);
        }
        s = brstrip(s);
        y = (int)strlen(s);
        if (x + y + 2 > LINBUFSIZ) {
            printf("?IF: strings too long\n");
            return(-2);
        }
#ifdef COMMENT
        tp = lp + x + 2;                /* tp points to second string */
        strncpy(tp,s,LINBUFSIZ-x-3);
#else
        tp = s;
#endif /* COMMENT */
      /*lexical:*/
        x = ckstrcmp(lp,tp,-1,inpcas[cmdlvl]); /* Use longest length */
        switch (ifc) {
          case XXIFEQ:                  /* EQUAL (string comparison) */
            z = (x == 0);
            break;
          case XXIFLL:                  /* Lexically Less Than */
            z = (x < 0);
            break;
          case XXIFLLE:                 /* Lexically Less Than or Equal */
            z = (x <= 0);
            break;
          case XXIFLG:                  /* Lexically Greater Than */
            z = (x > 0);
            break;
          case XXIFLGE:                 /* Lexically Greater Than or Equal */
            z = (x >= 0);
            break;
          case XXIFNN:                  /* Lexically Not Equal */
            z = (x != 0);
            break;
        }
        debug(F101,"IF EQ result","",z);
        ifargs += 3;
        break;

      case XXIFVE:                      /* IF VERSION */
      case XXIFAE:                      /* IF (arithmetically) = */
      case XXIFNQ:                      /* IF != (not arithmetically equal) */
      case XXIFLT:                      /* IF <  */
      case XXIFLE:                      /* IF <= */
      case XXIFGE:                      /* IF >= */
      case XXIFGT: {                    /* IF >  */
          /* July 2006 - converted to use CK_OFF_T rather than int to */
          /* allow long integers on platforms that have ck_off_t > 32 bits */
          int xx;
          CK_OFF_T n1 = (CK_OFF_T)0, n2 = (CK_OFF_T)0;
        if (ifc == XXIFVE) {
            n1 = (CK_OFF_T) vernum;
        } else {
            x = cmfld("first number or variable name","",&s,xxstring);
            if (x == -3) {
                printf("?Quantity required\n");
                return(-9);
            }
            if (x < 0) return(x);
            debug(F101,"xxifgt cmfld","",x);
            ckstrncpy(line,s,LINBUFSIZ);
            lp = brstrip(line);
            debug(F110,"xxifgt exp1",lp,0);

/* The following bit is for compatibility with old versions of MS-DOS Kermit */

            if (!ckstrcmp(lp,"count",5,0)) {
                n1 = (CK_OFF_T)count[cmdlvl];
            } else if (!ckstrcmp(lp,"version",7,0)) {
                n1 = (CK_OFF_T) vernum;
            } else if (!ckstrcmp(lp,"argc",4,0)) {
                n1 = (CK_OFF_T) macargc[maclvl];
            } else {

/* End of compatibility bit */

#ifdef FNFLOAT
                if (isfloat(lp,0) > 1) { /* Allow floating-point comparisons */
                    f1 = floatval;
                    f1flag = 1;
                } else
#endif /* FNFLOAT */
                  if (chknum(lp)) {
                      n1 = ckatofs(lp);
                  } else {              /* Check for arithmetic expression */
                      q = evala(lp);    /* cmnum() does this but ... */
                      if (chknum(q)) {  /* we're not using cmnum(). */
                          n1 = ckatofs(q);
                      } else {
                          printf("?Value not numeric - %s", lp);
                          return(-9);
                      }
                  }
            }
        }
        y = cmfld("number or variable name","",&s,xxstring);
        if (y == -3) {
            printf("?Quantity required\n");
            return(-9);
        }
        if (y < 0) return(y);
        s = brstrip(s);
        if (!*s) return(-2);
        if (ifc == XXIFVE) {
            tp = line;
        } else {
            x = (int)strlen(lp);
            tp = line + x + 2;
        }
        ckstrncpy(tp,s,LINBUFSIZ-x-2);
        debug(F110,"xxifgt exp2",tp,0);

        if (!ckstrcmp(tp,"count",5,0)) {
            n2 = (CK_OFF_T) count[cmdlvl];
        } else if (!ckstrcmp(tp,"version",7,0)) {
            n2 = (CK_OFF_T) vernum;
        } else if (!ckstrcmp(tp,"argc",4,0)) {
            n2 = (CK_OFF_T) macargc[maclvl];
        } else {
#ifdef FNFLOAT
            if (isfloat(tp,0) > 1) {
                f2 = floatval;
                f2flag = 1;
            } else
#endif /* FNFLOAT */
            if (chknum(tp)) {
                n2 = ckatofs(tp);
            } else {
                q = evala(tp);
                if (chknum(q)) {        /* we're not using cmnum(). */
                    n2 = ckatofs(q);
                } else {
                    printf("?Value not numeric - %s", tp);
                    return(-9);
                }
            }
        }
        xx = (ifc == XXIFVE) ? XXIFGE : ifc;

#ifdef FNFLOAT
        if (f1flag && !f2flag) {
            f2 = (CKFLOAT)n2;
            f2flag = 1;
        }
        if (f2flag && !f1flag)
          f1 = (CKFLOAT)n1;
        if (f1flag)
          z = ((f1 <  f2 && xx == XXIFLT)
               || (f1 != f2 && xx == XXIFNQ)
               || (f1 <= f2 && xx == XXIFLE)
               || (f1 == f2 && xx == XXIFAE)
               || (f1 >= f2 && xx == XXIFGE)
               || (f1 >  f2 && xx == XXIFGT));
        else
#endif /* FNFLOAT */
          z = ((n1 <  n2 && xx == XXIFLT)
               || (n1 != n2 && xx == XXIFNQ)
               || (n1 <= n2 && xx == XXIFLE)
               || (n1 == n2 && xx == XXIFAE)
               || (n1 >= n2 && xx == XXIFGE)
               || (n1 >  n2 && xx == XXIFGT));
        debug(F101,"xxifge z","",z);
        if (ifc == XXIFVE)
          ifargs += 2;
        else
          ifargs += 3;
        break;
      }

      case XXIFNU:                      /* IF NUMERIC */
        x = cmfld("variable name or constant","",&s,NULL);
        if (x == -3) {
            extern int cmflgs;
            if (cmflgs == 1) {
                printf("?Quantity required\n");
                return(-9);
            }
        } else if (x < 0)
          return(x);
        x = LINBUFSIZ-1;
        lp = line;
        zzstring(s,&lp,&x);
        lp = line;
        debug(F110,"xxifnu quantity",lp,0);
        z = chknum(lp);
#ifdef COMMENT
/*
  This works, but it's not wise -- IF NUMERIC is mostly used to see if a
  string really does contain only numeric characters.  If they want to force
  evaluation, they can use \feval() on the argument string.
*/
        if (!z) {                       /* Not a number */
            x_ifnum = 1;                /* Avoid "eval" error messages */
            q = evala(lp);              /* Maybe it's an expression */
            z = chknum(q);              /* that evaluates to a number */
            x_ifnum = 0;                /* Put eval messages back to normal */
            if (z) debug(F110,"xxifnu exp",lp,0);
        }
#endif /* COMMENT */
        debug(F101,"xxifnu chknum","",z);
        ifargs += 2;
        break;

#ifdef ZFCDAT
      case XXIFNE: {                    /* IF NEWER */
        char d1[20], * d2;              /* Buffers for 2 dates */
        if ((z = cmifi("First file","",&s,&y,xxstring)) < 0)
          return(z);
        ckstrncpy(d1,zfcdat(s),20);
        if ((z = cmifi("Second file","",&s,&y,xxstring)) < 0)
          return(z);
        d2 = zfcdat(s);
        if ((int)strlen(d1) != 17 || (int)strlen(d2) != 17) {
            printf("?Failure to get file date\n");
            return(-9);
        }
        debug(F110,"xxifnewer d1",d1,0);
        debug(F110,"xxifnewer d2",d2,0);
        z = (strcmp(d1,d2) > 0) ? 1 : 0;
        debug(F101,"xxifnewer","",z);
        ifargs += 2;
        break;
      }
#endif /* ZFCDAT */

#ifdef CK_IFRO
      case XXIFRO:                      /* REMOTE-ONLY advisory */
        ifargs++;
#ifdef NOLOCAL
        z = 1;
#else
        z = remonly;
#endif /* NOLOCAL */
        break;
#endif /* CK_IFRO */

      case XXIFAL:                      /* ALARM */
        ifargs++;
        debug(F101,"IF ALARM ck_alarm","",ck_alarm);
        debug(F110,"IF ALARM alrm_date",alrm_date,0);
        debug(F110,"IF ALARM alrm_time",alrm_time,0);

        if (ck_alarm < 1L || alrm_date[0] < '0' || alrm_time[0] < '0') {
            z = 0;                      /* ALARM not SET */
            break;                      /* so IF ALARM fails */
        }
        /* Get current date and time */
        ckstrncpy(tmpbuf,ckcvtdate("",1),TMPBUFSIZ);
        s = tmpbuf;
        s[8] = NUL;
        z = (int) strncmp(tmpbuf,alrm_date,8); /* Compare dates */
        debug(F101,"IF ALARM date z","",z);
        if (z == 0) {                   /* Dates are the same */
            /* Compare times */
            z = (tod2sec(tmpbuf+9) >= atol(alrm_time)) ? 1 : -1;
            debug(F101,"IF ALARM time z","",z);
        }
        tmpbuf[0] = NUL;                /* z >= 0 if alarm is passed */
        z = ((z >= 0) ? 1 : 0);         /* z <  0 otherwise */
        debug(F101,"IF ALARM final z","",z);
        break;

      case XXIFOP:                      /* IF OPEN */
        if ((x = cmkey(iotab,niot,"file or log","",xxstring)) < 0)
          return(x);
        if (x == 9999 || x == ZSTDIO) {
            bgchk();                    /* Check background status */
            z = pflag ? 1 : 0;
        } else if (x == 8888) {
            z = local ? ttchk() > -1 : 0;
#ifdef CKLOGDIAL
        } else if (x == 7777) {
            extern int dialog;
            z = dialog ? 1 : 0;
#endif /* CKLOGDIAL */
        } else
          z = (chkfn(x) > 0) ? 1 : 0;
        ifargs += 1;
        break;

      case XXIFSD:                      /* Started-From-Dialer */
#ifdef OS2
        z = StartedFromDialer;
#else
        z = 0;
#endif /* OS2 */
        break;

      case XXIFTM:                      /* Terminal-Macro */
#ifdef OS2
        z = cmdstk[cmdlvl].ccflgs & CF_KMAC;
#else
        z = 0;
#endif /* OS2 */
        break;

      case XXIFEM:                      /* Emulation is active */
#ifdef OS2
        z = 1;
#else
        z = 0;
#endif /* OS2 */
        break;

      case XXIFIK:                      /* Running as IKSD? */
        z = inserver;
        break;

      case XXIFTA:                      /* Connection is TAPI */
        z = 0;
#ifndef NODIAL
#ifdef CK_TAPI
        if (local && !network && tttapi)
          z = 1;
#endif /* CK_TAPI */
#endif /* NODIAL */
        break;

      case XXIFMA:                      /* IF MATCH */
        x = cmfld("String or variable","",&s,xxstring);
        if (x == -3) {
            extern int cmflgs;
            if (cmflgs == 1) {
                printf("?String required\n");
                return(-9);
            }
        } else if (x < 0)
          return(x);
        ckstrncpy(line,s,LINBUFSIZ);
        s = brstrip(line);
        debug(F110,"xxifma string",line,0);
        x = cmfld("Pattern","",&p,xxstring);
        if (x == -3) {
            extern int cmflgs;
            if (cmflgs == 1) {
                printf("?Pattern required\n");
                return(-9);
            }
        } else if (x < 0)
          return(x);
        ckstrncpy(tmpbuf,p,TMPBUFSIZ);
        p = brstrip(tmpbuf);
        debug(F110,"xxifma pattern",tmpbuf,0);
        z = ckmatch(p,s,inpcas[cmdlvl],1);
        break;

      case XXIFFL: {                    /* IF FLAG */
          extern int ooflag;
          z = ooflag;
          break;
      }
      case XXIFAV: {                    /* IF AVAILABLE */
          if ((x = cmkey(availtab,availtabn,"","",xxstring)) < 0)
            return(x);
          switch (x) {
            case AV_KRB4:
              z = ck_krb4_is_installed();
              break;
            case AV_KRB5:
              z = ck_krb5_is_installed();
              break;
            case AV_SRP:
              z = ck_srp_is_installed();
              break;
            case AV_SSL:
              z = ck_ssleay_is_installed();
              break;
            case AV_NTLM:
              z = ck_ntlm_is_installed();
              break;
            case AV_CRYPTO:
              z = ck_crypt_is_installed();
              break;
            case AV_SSH:
              z = ck_ssh_is_installed();
              break;
            default:
              z = 0;
          }
          break;
      }
      case XXIFAT:                      /* IF ASKTIMEOUT */
        z = asktimedout;
        break;

      case XXIFRD:                      /* IF READABLE */
      case XXIFWR:                      /* IF WRITEABLE */
        if ((x = cmfld("File or directory name",
                       "",
                       &s,
#ifdef OS2
                       NULL             /* This allows \'s in filenames */
#else
                       xxstring
#endif /* OS2 */
                       )) < 0) {
            if (x == -3) {
                extern int cmflgs;
                if (cmflgs == 1) {
                    printf("?File or directory name required\n");
                    return(-9);
                }
            } else return(x);
        }
        s = brstrip(s);
/*
  zchk[io]() do not do what we want here for directories, so we set
  a global flag telling it to behave specially in this case.  Othewise
  we'd have to change the API and change all ck?fio.c modules accordingly.
*/
        y = 0;                          /* Try-again control */
#ifdef OS2
  ifrdagain:
#endif /* OS2 */
        if (ifc == XXIFRD) {            /* IF READABLE */
            zchkid = 1;
            z = zchki(s) > -1;
            zchkid = 0;
        } else if (ifc == XXIFWR) {     /* IF WRITEABLE */
            zchkod = 1;
            z = zchko(s) > -1;
            zchkod = 0;
        }
#ifdef OS2
        if (!z && !y) {                 /* File not found. */
            int t;                      /* Try expanding variables */
            t = LINBUFSIZ-1;            /* and looking again. */
            lp = line;
            zzstring(s,&lp,&t);
            s = line;
            z = zchko(s) > -1;
            y++;
            goto ifrdagain;
        }
#endif /* OS2 */
        ifargs += 2;
        break;
      case XXIFQU:                      /* IF QUIET */
        z = quiet ? 1 : 0;
        debug(F101,"if quiet","",z);
        ifargs += 1;
        break;

      case XXIFWI:                      /* WILD */
        if ((x = cmfld("File specification","",&s,xxstring)) < 0) return(x);
        z = iswild(s);
        break;

      case XXIFCK:                      /* C-KERMIT */
#ifdef OS2
        z = 0;
#else
        z = 1;
#endif /* OS2 */
        break;

      case XXIFK9:                      /* K-95 */
#ifdef OS2
        z = 1;
#else
        z = 0;
#endif /* OS2 */
        break;

      case XXIFGU:                      /* GUI */
#ifdef KUI
        z = 1;
#else
        z = 0;
#endif /* KUI */
        break;

      case XXIFMS:                      /* MS-KERMIT */
        z = 0;
        break;

      case XXIFLO:                      /* IF LOCAL */
        z = local ? 1 : 0;
        break;

      case XXIFCM: {                    /* IF COMMAND */
          extern struct keytab cmdtab[];
          extern int ncmd;
          if ((x = cmfld("Word","",&s,xxstring)) < 0)
            return(x);
          z = lookup(cmdtab,s,ncmd,&y);
          z = (z == -2 || z > -1) ? 1 : 0;
          break;
      }
#ifdef CKFLOAT
      case XXIFFP:                      /* IF FLOAT */
        if ((x = cmfld("Number","",&s,xxstring)) < 0)
          if (x != -3)                  /* e.g. empty variable */
            return(x);
        z = isfloat(s,0);
        break;
#endif /* CKFLOAT */

      case XXIFKB:                      /* KBHIT */
        z = conchk();
        if (z < 0) z = 0;
        if (z > 1) z = 1;
        break;

      case XXIFKG: {                    /* KERBANG */
          extern int cfilef;
#ifdef COMMENT
          z = (xcmdsrc == 0) ? 0 : (cfilef && cmdlvl == 1);
#else
          z = (xcmdsrc == 0) ? 0 : (cfilef && tlevel == 0);
#endif  /* COMMENT */
          break;
      }

      case XXIFDB: {                    /* IF DEBUG - 2010/03/16 */
          extern int debmsg;
          z = debmsg;
          break;
      }
      case XXIFFU: {                    /* IF FUNCTION - 2013/04/15 */
          extern struct keytab fnctab[];
          extern int nfuncs;
          int y9;

          y9 = cmkeyx(fnctab,nfuncs,"Name of function","",NULL);
          if (y9 == -1)                  /* Reparse needed */
            return(y9);
          if (y9 < 0) {                  /* Something given but didn't match */
              int dummy;
              char * p9;
              for (p9 = atmbuf; *p9; p9++) { /* Chop trailing parens */
                  if (*p9 == '(') {
                      *p9 = NUL;
                      break;
                  }
              }
              /* Chop off leading "\\f" or "\f" or "f" */
              p9 = atmbuf;
              if (*p9 == CMDQ)           /* Allow for \\f... */
                p9++;
              if (*p9 == CMDQ &&
                  (*(p9+1) == 'f' || *(p9+1) == 'F')) { /* or \f */
                  p9 += 2;
              } else if (*p9 == 'f' || *p9 == 'F') { /* or just f */
                  p9++;
              }
              y9 = lookup(fnctab,p9,nfuncs,&dummy); /* Look up the result */
          }
          z = (y9 < 1) ? 0 : 1;
          break;
      }
      case XXIFTXT:                     /* IF TEXT - 2013/04/17 */
      case XXIFBIN: {                   /* IF BINARY - 2013/04/17 */
          if ((x = cmifi("Filename","",&s,&y,xxstring)) < 0)
            return(x);
          if (y) {
              printf("?Please enter the name of a single file\n");
              return(-9);
          }
          if (isdir(s)) {               /* Is the file a directory? */
              z = 0;
          } else {
              x = scanfile(s,NULL,nscanfile);
              if (x < 0) {
                  printf("?Problem scanning %s\n",s);
                  return(-9);
              }
              switch (x) {
                case FT_BIN:            /* Binary */
                  z = (ifc == XXIFBIN) ? 1 : 0;
                  break;
                case FT_7BIT:           /* Different text encodings */
                case FT_8BIT:
                case FT_UTF8:
                case FT_UCS2:
                case FT_TEXT:
                  z = (ifc == XXIFTXT) ? 1 : 0;
                  break;
                default:
                  printf("?Problem scanning %s\n",s);
                  return(-9);
              }
          }
          break;
      }
      default:                          /* Shouldn't happen */
        return(-2);
    } /* end of switch */

    if (z)
      *bx++ = '1';
    else
      *bx++ = '0';
    *bx = NUL;
    if (bx > boolval + BOOLLEN - 2) {
        printf("?Boolean expression too long");
        return(-9);
    }
    ecount++;                           /* Expression counter */
    debug(F101,"boolexp parens","",parens);
    debug(F101,"boolexp pcount","",pcount);
    if (parens && pcount > 0)
      goto ifagain;

  ifend:                                /* No more - done */
    *bx = NUL;
    z = atoi(evalx(boolval));
    debug(F111,"boolexp boolval",boolval,z);
    return(z);
}

/*  D O I F  --  Do the IF command  */

int
#ifdef CK_ANSIC
doif( int cx )
#else
doif(cx) int cx;
#endif /* CK_ANSIC */
{
    int x, y, z; char *s, *p;
#ifdef OS2
    extern int keymac;
#endif /* OS2 */

    debug(F101,"doif cx","",cx);

/* Boolexp() calls the parsing functions: cmkey, cmnum, cmfld */

    z = boolexp(cx);                    /* Evaluate the condition(s) */
    debug(F010,"doif cmdbuf",cmdbuf,0);
    debug(F101,"doif boolexp","",z);
    if (z < 0)
      return(z);

    if (cx == XXIF) {                   /* Allow IF to have XIF semantics. */
        char * p9;
        p9 = cmpeek();
        if (!p9) p9 = "";
        while (*p9) {
            if (*p9 == SP || *p9 == HT)
              p9++;
            else
              break;
        }
        if (*p9 == '{')
          cx = XXIFX;
    }
    switch (cx) {                       /* Separate handling for IF and XIF */

      case XXASSER:                     /* And ASSERT */
        if ((x = cmcfm()) < 0)
          return(x);
        return(success = z);

      case XXIF:                        /* This is IF... */
        ifcmd[cmdlvl] = 1;              /* We just completed an IF command */
        debug(F101,"doif condition","",z);
        if (z) {                        /* Condition is true */
            iftest[cmdlvl] = 1;         /* Remember that IF succeeded */
            if (maclvl > -1) {          /* In macro, */
                pushcmd(NULL);          /* save rest of command. */
            } else if (tlevel > -1) {   /* In take file, */
                debug(F100, "doif: pushing command", "", 0);
                pushcmd(NULL);          /* save rest of command. */
            } else {                    /* If interactive, */
                cmini(ckxech);          /* just start a new command */
                printf("\n");           /* (like in MS-DOS Kermit) */
                if (pflag) prompt(xxstring);
            }
        } else {                        /* Condition is false */
            iftest[cmdlvl] = 0;         /* Remember command failed. */
            if ((y = cmtxt("command to be ignored","",&s,NULL)) < 0)
              return(y);                /* Gobble up rest of line */
        }
        return(0);

      case XXIFX: {                     /* This is XIF (Extended IF) */
          char *p8;
          char e[5];
          int i;
          if ((y = cmtxt("Object command","",&s,NULL)) < 0)
            return(y);                  /* Get object command. */
          p8 = s;
          lp = line;
          debug(F110,"doif THEN part",s,-54);
          if (litcmd(&p8,&lp,LINBUFSIZ - 1) < 0) { /* Quote THEN-part */
              return(-2);
          }
          debug(F111,"doif THEN part 2",line,z);

          while (*p8 == SP) p8++;         /* Strip trailing spaces */
          ifcmd[cmdlvl] = 0;            /* Assume ELSE part in same line */
          iftest[cmdlvl] = z ? 1 : 0;
          if (*p8) {                     /* At end? */
              if (!z) {                 /* No, use ELSE-part, if any */
                  for (i = 0; i < 4; i++) e[i] = *p8++;
                  if (ckstrcmp(e,"else",4,0)) /* See if we have an ELSE */
                    return(-2);         /* Something else - error. */
                  debug(F010,"doif ELSE line 1",p8,0);
                  while (*p8 == SP) p8++; /* Skip spaces */
                  if (*p8 != '{') {      /* Brace ELSE part if necessary */
                      ckmakmsg(tmpbuf,TMPBUFSIZ,"{",p8," }",NULL);
                      p8 = tmpbuf;
                      debug(F010,"doif ELSE line 2",p8,0);
                  }
                  lp = line;            /* Write over THEN part... */
                  *lp = NUL;            /* with ELSE part. */
                  if (litcmd(&p8,&lp,LINBUFSIZ - 2) < 0) {
                      return(-2);
                  }
                  while (*p8 == SP) p8++; /* Strip trailing spaces */
                  if (*p8) return(-2);   /* Should be nothing here. */
                  debug(F010,"doif ELSE line 3",line,0);
              }
          } else {                      /* At end, treat like an IF command */
              if (!z) line[0] = NUL;    /* Condition not true and no ELSE */
              ifcmd[cmdlvl] = 1;        /* Allow ELSE on next line */
              debug(F101,"IF condition","",z);
          }
          if (line[0]) {
              x = mlook(mactab,"_xif",nmac); /* Get index of "_xif" macro. */
              if (x < 0) {                      /* Not there? */
                  addmmac("_xif",xif_def);      /* Put it back. */
                  if (mlook(mactab,"_xif",nmac) < 0) { /* Look it up again. */
                      printf("?XIF macro gone!\n");
                      return(success = 0);
                  }
              }
              dodo(x,line,cmdstk[cmdlvl].ccflgs | CF_IMAC);
          }
          return(0);
      }
      case XXWHI: {                     /* WHILE Command */
/*
  The command parser sets cmbptr to the spot where it left off parsing in
  the command buffer.  The condition is the text from the end of the
  WHILE keyword to there.  It is copied before cmtxt() parses the object
  command.
*/
          extern char * cmbptr;
          static char whilepre[] = "{ \\flit(if ( not ";
          static char whilepost[] = " ) goto _..bot) } ";
          char * cond, * p7;
          int condlen, len;

          p = cmdbuf;
          while (*p == SP) p++;
          while (*p != SP) p++;
          if (!cmbptr) {
              printf("?Internal error parsing WHILE condition\n");
              return(-9);
          }
          for (condlen = 0; p + condlen < cmbptr && p[condlen]; condlen++)
            ;
          if (!(cond = malloc(condlen + 1))) {
              printf("?Can't allocate storage for WHILE command\n");
              return(success = 0);
          }
          memcpy(cond,p,condlen);
          cond[condlen] = NUL;
          debug(F110,"WHILE cond",cond,0);

          if ((y = cmtxt("Object command","",&s,NULL)) < 0) {
              free(cond);
              return(y);                /* Get object command. */
          }
          p = s;
          lp = line;
          if (litcmd(&p,&lp,LINBUFSIZ - 2) < 0) { /* Quote object command */
              free(cond);
              return(-2);
          }
          debug(F111,"WHILE body",line,-54);
          if (line[0]) {
              x = mlook(mactab,"_while",nmac); /* index of "_while" macro. */
              if (x < 0) {              /* Not there? */
                  addmmac("_while",whil_def); /* Put it back. */
                  /* Look it up again */
                  if ((x = mlook(mactab,"_while",nmac)) < 0) {
                      printf("?WHILE macro definition gone!\n");
                      free(cond);
                      return(success = 0);
                  }
              }
              len = (int)strlen(whilepre) + condlen + (int)strlen(whilepost)
                + (int)strlen(line) + 1;
              if (!(p7 = malloc(len))) {
                  printf("?Can't allocate storage for WHILE command\n");
                  free(cond);
                  return(success = 0);
              }
              ckmakmsg(p7,len,whilepre,cond,whilepost,line);
              debug(F110,"WHILE dodo",p7,0);
              dodo(x,p7,cmdstk[cmdlvl].ccflgs | CF_IMAC);
              free(p7);
          }
          free(cond);
          return(0);
      }
      default:
        return(-2);
    }
}
#endif /* NOSPL */

/* Set up a TAKE command file */

int
#ifdef CK_ANSIC
dotake( char *s )
#else
dotake(s) char *s;
#endif /* CK_ANSIC */
{
    extern char lasttakeline[];         /* Last TAKE-file line */
#ifndef NOSPL
    extern int tra_cmd;
#endif /* NOSPL */
#ifndef NOLOCAL
#ifdef OS2
    extern int term_io;
    int term_io_sav = term_io;
#endif /* OS2 */
#endif /* NOLOCAL */
    int slen;

    debug(F110,"dotake",s,0);
    if (!s) s = "";
    if (!*s) return(success = 0);
    slen = (int)strlen(s);
    debug(F101,"dotake len","",slen);

    if ((tfile[++tlevel] = fopen(s,"r")) == NULL) {
        perror(s);
        debug(F110,"dotake fail",s,0);
        tlevel--;
        return(success = 0);
    } else {
        lasttakeline[0] = NUL;
        tfline[tlevel] = 0;             /* Line counter */
#ifdef VMS
        conres();                       /* So Ctrl-C will work */
#endif /* VMS */
#ifndef NOLOCAL
#ifdef OS2
        term_io = 0;                    /* Disable Terminal Emulator I/O */
#endif /* OS2 */
#endif /* NOLOCAL */
#ifndef NOSPL
        cmdlvl++;                       /* Entering a new command level */
        debug(F111,"CMD +F",s,cmdlvl);
        debug(F101,"dotake cmdlvl","",cmdlvl);
        debug(F101,"dotake tlevel","",tlevel);
        if (cmdlvl > CMDSTKL) {
            debug(F100,"dotake stack overflow","",0);
            cmdlvl--;
            debug(F111,"CMD*-F",s,cmdlvl);
            fclose(tfile[tlevel--]);
            printf("?TAKE files and/or DO commands nested too deeply\n");
            return(success = 0);
        }
        if (tfnam[tlevel]) {            /* Copy the filename */
            free(tfnam[tlevel]);
            tfnam[tlevel] = NULL;
        }
        if ((tfnam[tlevel] = malloc(strlen(s) + 1))) {
            strcpy(tfnam[tlevel],s);    /* safe */
        } else {
            printf("?Memory allocation failure\n");
            return(success = 0);
        }
        ifcmd[cmdlvl] = 0;              /* Set variables for this cmd file */
        iftest[cmdlvl] = 0;
        count[cmdlvl]  = count[cmdlvl-1];  /* Inherit this */
        intime[cmdlvl] = intime[cmdlvl-1]; /* Inherit this */
        inpcas[cmdlvl] = inpcas[cmdlvl-1]; /* Inherit this */
        takerr[cmdlvl] = takerr[cmdlvl-1]; /* Inherit this */
        merror[cmdlvl] = merror[cmdlvl-1]; /* Inherit this */
        xquiet[cmdlvl] = quiet;
        xvarev[cmdlvl] = vareval;
        xcmdsrc = CMD_TF;
        cmdstk[cmdlvl].src = CMD_TF;    /* Say we're in a TAKE file */
        cmdstk[cmdlvl].lvl = tlevel;    /* nested at this level */
        cmdstk[cmdlvl].ccflgs = cmdstk[cmdlvl-1].ccflgs;
#else
        takerr[tlevel] = takerr[tlevel-1]; /* Inherit this */
#endif /* NOSPL */
    }
#ifndef NOSPL
    if (tra_cmd)
      printf("[%d] +F: \"%s\"\n",cmdlvl,s);
#endif /* NOSPL */
#ifndef NOLOCAL
#ifdef OS2
    term_io = term_io_sav;
#endif /* OS2 */
#endif /* NOLOCAL */
    return(1);
}
#endif /* NOICP */
