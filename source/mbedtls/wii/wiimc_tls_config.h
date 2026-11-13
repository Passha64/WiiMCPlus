/****************************************************************************
 * WiiMC - Mbed TLS settings for the Wii
 *
 * Added on top of ../include/mbedtls/mbedtls_config.h (the library's own
 * defaults) with -DMBEDTLS_USER_CONFIG_FILE: only the differences are here.
 * Used to build the library (Makefile.wii) and by every file that includes
 * a Mbed TLS header (the same -D is in the main Makefile).
 ***************************************************************************/

#ifndef WIIMC_TLS_CONFIG_H
#define WIIMC_TLS_CONFIG_H

/* the Wii has no /dev/urandom and no POSIX sockets or timers: the entropy
 * comes from mbedtls_hardware_poll() and the connection from our own send /
 * receive functions (both in source/utils/tls.c) */
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT
#undef  MBEDTLS_NET_C
#undef  MBEDTLS_TIMING_C
#define MBEDTLS_PLATFORM_MS_TIME_ALT     /* mbedtls_ms_time() in tls.c */

/* connections are opened by the cache thread, MPlayer's thread and the menu
 * at the same time: the shared parts (random generator, PSA keys) are locked
 * with libogc mutexes (threading_alt.h, set up in tls.c) */
#define MBEDTLS_THREADING_C
#define MBEDTLS_THREADING_ALT

/* no key files on the SD: nothing is stored */
#undef  MBEDTLS_PSA_CRYPTO_STORAGE_C
#undef  MBEDTLS_PSA_ITS_FILE_C

/* a client only: no server, no DTLS (datagrams) */
#undef  MBEDTLS_SSL_SRV_C
#undef  MBEDTLS_SSL_COOKIE_C
#undef  MBEDTLS_SSL_TICKET_C
#undef  MBEDTLS_SSL_PROTO_DTLS
#undef  MBEDTLS_SSL_DTLS_ANTI_REPLAY
#undef  MBEDTLS_SSL_DTLS_HELLO_VERIFY
#undef  MBEDTLS_SSL_DTLS_CLIENT_PORT_REUSE
#undef  MBEDTLS_SSL_DTLS_CONNECTION_ID
#undef  MBEDTLS_SSL_DTLS_SRTP

/* memory: a server may send records of 16 KB (the size can't be lowered on
 * our side without its agreement), we only send short requests */
#define MBEDTLS_SSL_IN_CONTENT_LEN  16384
#define MBEDTLS_SSL_OUT_CONTENT_LEN 4096

/* the Wii's C library has no inet_pton(): x509_crt.c uses its own (for
 * certificates of sites reached by IP address). The name says "test", it is
 * the library's switch for that, see x509_crt.c */
#define MBEDTLS_TEST_SW_INET_PTON

/* smaller program */
#undef  MBEDTLS_SELF_TEST
#undef  MBEDTLS_VERSION_FEATURES

#endif
