/****************************************************************************
 * WiiMC
 *
 * tls.h
 *
 * HTTPS: a secure connection (Mbed TLS) on top of an open socket, used by
 * MPlayer (stream/network.h sends every send/recv/close through here) and
 * by utils/http.cpp. A socket without TLS goes straight to net_send /
 * net_recv / net_close, as before.
 ***************************************************************************/

#ifndef _TLS_H_
#define _TLS_H_

#ifdef __cplusplus
extern "C" {
#endif

// what tls_connect() returns
#define TLS_OK            0
#define TLS_ERR_SETUP    -1 // out of memory, or the library did not start
#define TLS_ERR_HANDSHAKE -2 // the server refused, or the connection broke
#define TLS_ERR_CERT     -3 // certificate not valid and tls_check_certs is on
#define TLS_ERR_CANCEL   -4 // cancelled() said stop (B, leaving, closing)
#define TLS_ERR_TIMEOUT  -5 // no answer in time

// setting "Check certificates" (Settings - Online Media and Radio): 0 opens
// a site with a certificate that is not valid anyway (and writes why in the
// log), 1 refuses it. Set by the menu (SetMPlayerSettings).
extern int tls_check_certs;

// the file with the certificates of the authorities (cacert.pem in the
// WiiMC folder): read once, at the first secure connection
void tls_set_ca_file(const char *path);

// makes the open socket fd secure for the server "host" (name checked in
// its certificate). The socket may be blocking or not: during the
// handshake it is made non-blocking and put back as it was. cancelled() is
// asked every few ms and may be NULL. On failure the socket is NOT closed.
int tls_connect(int fd, const char *host, int (*cancelled)(void));

// 1 if fd has a secure connection
int tls_active(int fd);

// like net_send / net_recv / net_close, through TLS when fd has it.
// On a non-blocking socket they return -EAGAIN when nothing can be done yet.
int wii_sock_send(int fd, const void *buf, int len, int flags);
int wii_sock_recv(int fd, void *buf, int len, int flags);
int wii_sock_close(int fd);

// AES-128 in CBC mode, to decrypt the pieces of an encrypted TV channel
// (HLS #EXT-X-KEY:METHOD=AES-128, stream_hls.c, fix268). new: NULL if out
// of memory. decrypt: len a multiple of 16, iv updated for the next call
// (the pieces are decrypted a part at a time); 0 ok
void *tls_aes128_new(const unsigned char key[16]);
int tls_aes128_cbc_decrypt(void *ctx, unsigned char iv[16], const unsigned char *in, unsigned char *out, int len);
void tls_aes128_free(void *ctx);

#ifdef __cplusplus
}
#endif

#endif
