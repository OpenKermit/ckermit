/*
  fakerdns.c: LD_PRELOAD library that gives every address one reverse-DNS
  name.

  FAKERDNS_NAME is the name.  When FAKERDNS_NAME is unset or empty, every
  function calls the C library unchanged.

  gethostbyaddr() returns a host entry with h_name set to FAKERDNS_NAME
  and h_addr_list[0] set to the caller's addr argument.  getnameinfo()
  stores FAKERDNS_NAME as the host name.  A call with NI_NUMERICHOST, or
  with no host buffer, goes to the C library.  getnameinfo() returns
  EAI_OVERFLOW when the name does not fit in the host buffer.

  The service part of a getnameinfo() call goes to the C library.

  Build: cc -shared -fPIC -o fakerdns.so fakerdns.c -ldl
  (-ldl only where dlsym() lives in libdl)
*/
#define _GNU_SOURCE
#include <dlfcn.h>
#include <netdb.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>

#ifndef EAI_OVERFLOW
#define EAI_OVERFLOW EAI_FAIL
#endif

static const char *
fake_name(void)
{
    const char *s = getenv("FAKERDNS_NAME");

    return (s && *s) ? s : NULL;
}

struct hostent *
gethostbyaddr(const void *addr, socklen_t len, int type)
{
    static struct hostent he;
    static char name[256];
    static char abuf[16];
    static char *aliases[1];
    static char *addrs[2];
    struct hostent *(*real)(const void *, socklen_t, int);
    const char *fake = fake_name();

    if (!fake || !addr || len == 0 || (size_t)len > sizeof(abuf)
        || strlen(fake) >= sizeof(name)) {
        real = (struct hostent *(*)(const void *, socklen_t, int))
            dlsym(RTLD_NEXT, "gethostbyaddr");
        return real ? real(addr, len, type) : NULL;
    }
    memcpy(name, fake, strlen(fake) + 1);
    memcpy(abuf, addr, (size_t)len);
    aliases[0] = NULL;
    addrs[0] = abuf;
    addrs[1] = NULL;
    he.h_name = name;
    he.h_aliases = aliases;
    he.h_addrtype = type;
    he.h_length = (int)len;
    he.h_addr_list = addrs;
    return &he;
}

int
getnameinfo(const struct sockaddr *sa, socklen_t salen, char *host,
            socklen_t hostlen, char *serv, socklen_t servlen, int flags)
{
    int (*real)(const struct sockaddr *, socklen_t, char *, socklen_t,
                char *, socklen_t, int);
    const char *fake = fake_name();
    size_t n;
    int rc;

    real = (int (*)(const struct sockaddr *, socklen_t, char *, socklen_t,
                    char *, socklen_t, int))
        dlsym(RTLD_NEXT, "getnameinfo");
    if (!real)
        return EAI_FAIL;
    if (!fake || !host || hostlen == 0 || (flags & NI_NUMERICHOST))
        return real(sa, salen, host, hostlen, serv, servlen, flags);
    if (serv && servlen > 0) {
        rc = real(sa, salen, NULL, 0, serv, servlen, flags);
        if (rc != 0)
            return rc;
    }
    n = strlen(fake);
    if (n >= (size_t)hostlen)
        return EAI_OVERFLOW;
    memcpy(host, fake, n + 1);
    return 0;
}
