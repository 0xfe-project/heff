// TLS sessions, std.tls's, for the C backend: done by OpenSSL's libssl
// (3.0 or later).  No provider written by hand: the module describes
// each operation's function, and the compiler makes the provider; these
// are the functions.
//
// A session reads and writes no socket.  Its SSL has two memory BIOs:
// what the other side sent is put into one (`tls_received`), what is to
// be sent it is taken out of the other (`tls_to_send`); between them
// OpenSSL shakes hands, and turns what is sealed into records and
// records into what was sent.  So whoever has the socket keeps its own
// way of reading and writing it, and its own time limits.
//
// A session may be read by one thread while another writes it, which an
// SSL does not allow: every function takes the session's lock.

#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/err.h>
#include <openssl/ssl.h>

typedef struct {
  SSL_CTX *ctx;
  char why[256];
} TlsOutcome;

typedef struct {
  SSL *ssl;
  pthread_mutex_t lock;
  bool ended;
  char why[256];
} TlsSession;

static void tls_said(char *why, const char *otherwise) {
  unsigned long e = ERR_peek_error();
  if (e) ERR_error_string_n(e, why, 256);
  else {
    strncpy(why, otherwise, 255);
    why[255] = 0;
  }
  ERR_clear_error();
}

static void tls_outcome_free(TlsOutcome *o) {
  if (o->ctx) SSL_CTX_free(o->ctx);
  free(o);
}

static void tls_session_free(TlsSession *s) {
  SSL_free(s->ssl);
  pthread_mutex_destroy(&s->lock);
  free(s);
}

static const unsigned char tls_http11[] = {8, 'h', 't', 't', 'p', '/', '1', '.', '1'};

// (of the protocols a client offers, `http/1.1`, where it is among them)
static int tls_alpn(SSL *ssl, const unsigned char **out, unsigned char *outlen,
                    const unsigned char *in, unsigned int inlen, void *arg) {
  (void)ssl;
  (void)arg;
  for (unsigned int i = 0; i + 1 <= inlen; i += 1 + in[i]) {
    if (in[i] == 8 && i + 9 <= inlen && !memcmp(in + i + 1, "http/1.1", 8)) {
      *out = in + i + 1;
      *outlen = 8;
      return SSL_TLSEXT_ERR_OK;
    }
  }
  return SSL_TLSEXT_ERR_NOACK;
}

// (a server's context of the PEM's certificates, its own first, and the
// PEM's private key; or why none)
static TlsOutcome *tls_server_context(const unsigned char *chain, size_t chain_n,
                                      const unsigned char *key, size_t key_n) {
  TlsOutcome *o = calloc(1, sizeof *o);
  ERR_clear_error();
  SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
  BIO *cb = BIO_new_mem_buf(chain, (int)chain_n);
  BIO *kb = BIO_new_mem_buf(key, (int)key_n);
  X509 *leaf = cb ? PEM_read_bio_X509(cb, NULL, NULL, NULL) : NULL;
  EVP_PKEY *pkey = NULL;
  bool ok = ctx && cb && kb && SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
  if (ok && !leaf) {
    tls_said(o->why, "no certificate in the PEM");
    ok = false;
  }
  if (ok && SSL_CTX_use_certificate(ctx, leaf) != 1) {
    tls_said(o->why, "the certificate is not usable");
    ok = false;
  }
  while (ok) {
    X509 *more = PEM_read_bio_X509(cb, NULL, NULL, NULL);
    if (!more) {
      ERR_clear_error();
      break;
    }
    if (SSL_CTX_add_extra_chain_cert(ctx, more) != 1) {
      X509_free(more);
      tls_said(o->why, "a certificate of the chain is not usable");
      ok = false;
    }
  }
  if (ok) {
    pkey = PEM_read_bio_PrivateKey(kb, NULL, NULL, "");
    if (!pkey) {
      tls_said(o->why, "no private key in the PEM");
      ok = false;
    }
  }
  if (ok && SSL_CTX_use_PrivateKey(ctx, pkey) != 1) {
    tls_said(o->why, "the private key is not usable");
    ok = false;
  }
  if (ok && SSL_CTX_check_private_key(ctx) != 1) {
    tls_said(o->why, "the private key is not the certificate's");
    ok = false;
  }
  if (!ok && !o->why[0]) tls_said(o->why, "no context made");
  if (ok) {
    SSL_CTX_set_alpn_select_cb(ctx, tls_alpn, NULL);
    SSL_CTX_set_mode(ctx, SSL_MODE_RELEASE_BUFFERS);
    o->ctx = ctx;
  } else if (ctx) SSL_CTX_free(ctx);
  if (leaf) X509_free(leaf);
  if (pkey) EVP_PKEY_free(pkey);
  if (cb) BIO_free(cb);
  if (kb) BIO_free(kb);
  ERR_clear_error();
  return o;
}

static SSL_CTX *tls_outcome_context(TlsOutcome *o) {
  if (!o->ctx) {
    errno = EINVAL;
    return NULL;
  }
  SSL_CTX_up_ref(o->ctx);
  return o->ctx;
}

static const char *tls_outcome_why(TlsOutcome *o) { return o->why; }

// (a session of the context, the server's side of a connection not yet
// shaken hands on)
static TlsSession *tls_accepting(SSL_CTX *ctx) {
  TlsSession *s = calloc(1, sizeof *s);
  s->ssl = SSL_new(ctx);
  BIO *in = BIO_new(BIO_s_mem()), *out = BIO_new(BIO_s_mem());
  if (!s->ssl || !in || !out) abort();
  SSL_set_bio(s->ssl, in, out);
  SSL_set_accept_state(s->ssl);
  pthread_mutex_init(&s->lock, NULL);
  return s;
}

// (what the other side sent, given the session; then what it comes to,
// not sealed, malloc'd -- no bytes, where the hands are still shaken or
// a record is not all there; NULL, errno EPROTO, where it is not TLS, or
// not what the session takes, and why kept)
static unsigned char *tls_received(TlsSession *s, const unsigned char *p, size_t n, size_t *out) {
  pthread_mutex_lock(&s->lock);
  ERR_clear_error();
  if (n) BIO_write(SSL_get_rbio(s->ssl), p, (int)n);
  size_t cap = 16384, len = 0;
  unsigned char *r = malloc(cap);
  bool failed = false;
  for (;;) {
    if (cap - len < 16384) {
      cap *= 2;
      r = realloc(r, cap);
    }
    size_t got = 0;
    if (SSL_read_ex(s->ssl, r + len, cap - len, &got) == 1) {
      len += got;
      continue;
    }
    int e = SSL_get_error(s->ssl, 0);
    if (e == SSL_ERROR_ZERO_RETURN) s->ended = true;
    else if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) {
      tls_said(s->why, "the connection is not TLS's");
      failed = true;
    }
    break;
  }
  ERR_clear_error();
  pthread_mutex_unlock(&s->lock);
  if (failed) {
    free(r);
    errno = EPROTO;
    return NULL;
  }
  *out = len;
  return r;
}

// (the bytes sealed, for `tls_to_send` to give; -1, errno EPROTO, where
// the hands are not shaken yet or the session is over, and why kept)
static int tls_sealed(TlsSession *s, const unsigned char *p, size_t n) {
  pthread_mutex_lock(&s->lock);
  ERR_clear_error();
  int result = 0;
  size_t done = 0;
  if (n && SSL_write_ex(s->ssl, p, n, &done) != 1) {
    tls_said(s->why, "nothing is sealed before the handshake is done");
    result = -1;
  }
  ERR_clear_error();
  pthread_mutex_unlock(&s->lock);
  if (result) errno = EPROTO;
  return result;
}

// (what the session has for the other side, taken out of it, malloc'd)
static unsigned char *tls_to_send(TlsSession *s, size_t *out) {
  pthread_mutex_lock(&s->lock);
  BIO *b = SSL_get_wbio(s->ssl);
  size_t n = BIO_ctrl_pending(b);
  unsigned char *r = malloc(n ? n : 1);
  int got = n ? BIO_read(b, r, (int)n) : 0;
  pthread_mutex_unlock(&s->lock);
  *out = got > 0 ? (size_t)got : 0;
  return r;
}

// (the session's end said to the other side, for `tls_to_send` to give)
static void tls_closing(TlsSession *s) {
  pthread_mutex_lock(&s->lock);
  ERR_clear_error();
  if (SSL_is_init_finished(s->ssl)) SSL_shutdown(s->ssl);
  ERR_clear_error();
  pthread_mutex_unlock(&s->lock);
}

static bool tls_established(TlsSession *s) {
  pthread_mutex_lock(&s->lock);
  bool r = SSL_is_init_finished(s->ssl);
  pthread_mutex_unlock(&s->lock);
  return r;
}

static bool tls_ended(TlsSession *s) {
  pthread_mutex_lock(&s->lock);
  bool r = s->ended;
  pthread_mutex_unlock(&s->lock);
  return r;
}

static const char *tls_why(TlsSession *s) { return s->why; }
