/****************************************************************************
 * WiiMC - Mbed TLS mutexes on the Wii (MBEDTLS_THREADING_ALT)
 *
 * NOT libogc mutexes: libogc2 has 64 mutexes for the whole program
 * (LWP_MAX_MUTEXES) and Mbed TLS makes one for every RSA key, so reading
 * cacert.pem used them all (fix225): every site with an RSA certificate
 * failed, and any other mutex made later in WiiMC would have failed too.
 * A flag tested and set with the interrupts off instead (fix226); the functions are in source/utils/tls.c,
 * given to Mbed TLS by mbedtls_threading_set_alt().
 ***************************************************************************/

#ifndef WIIMC_THREADING_ALT_H
#define WIIMC_THREADING_ALT_H

typedef struct mbedtls_threading_mutex_t {
	volatile int locked;
	char is_valid;
} mbedtls_threading_mutex_t;

#endif
