/*
 * Local build configuration for the vendored AOSP libcups subset (CUPS 2.2.9).
 * This is the ONLY file we own — the .c/.h sources under cups/ and tools/ are
 * unmodified copies from external/libcups (Android 12 tree, see the module
 * plan). Linux/glibc target, TLS disabled (plain ipp:// on the LAN only).
 */
#ifndef _CUPS_CONFIG_H_
#define _CUPS_CONFIG_H_

#define CUPS_SVERSION "CUPS v2.2.9"
#define CUPS_MINIMAL "CUPS/2.2.9"
#define CUPS_DEFAULT_PRINTOPERATOR_AUTH "@SYSTEM"
#define CUPS_DEFAULT_LOG_LEVEL "warn"
#define CUPS_DEFAULT_BROWSE_LOCAL_PROTOCOLS "dnssd"
#define CUPS_DEFAULT_IPP_PORT 631
#define CUPS_DEFAULT_DOMAINSOCKET "/var/run/cupsd"
#define CUPS_DATADIR "/usr/share/cups"
#define CUPS_LOCALEDIR "/usr/share/locale"
#define CUPS_SERVERBIN "/usr/lib/cups"
#define CUPS_SERVERROOT "/etc/cups"
#define CUPS_STATEDIR "/var/run/cups"
#define CUPS_DEFAULT_GSSSERVICENAME "host"

/* No TLS: tls.c compiles to stubs, http.c skips its TLS call sites. */
#undef HAVE_SSL
#undef HAVE_GNUTLS
#undef HAVE_CDSASSL
#undef HAVE_SSPISSL

#define HAVE_LIBZ 1
#define HAVE_STDINT_H 1
#define HAVE_STRING_H 1
#define HAVE_STRINGS_H 1
#define HAVE_LONG_LONG 1
#ifdef HAVE_LONG_LONG
#  define CUPS_LLFMT "%lld"
#  define CUPS_LLCAST (long long)
#else
#  define CUPS_LLFMT "%ld"
#  define CUPS_LLCAST (long)
#endif /* HAVE_LONG_LONG */
#define HAVE_STRDUP 1
#define HAVE_GETEUID 1
#define HAVE_SNPRINTF 1
#define HAVE_VSNPRINTF 1
#define HAVE_SIGACTION 1
#define HAVE_GETADDRINFO 1
#define HAVE_GETNAMEINFO 1
#define HAVE_HSTRERROR 1
#define HAVE_RESOLV_H 1
#undef HAVE_RES_INIT
#define HAVE_PTHREAD_H 1
#define HAVE_POLL 1
#define HAVE_GETIFADDRS 1
#define HAVE_MALLOC_H 1

#define CUPS_RAND() random()
#define CUPS_SRAND(v) srandom(v)

#endif /* !_CUPS_CONFIG_H_ */
