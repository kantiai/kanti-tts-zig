/* Thread-safe C99 shared library wrapper around Kanti Tiny (kt.h). */
#include "kanti.h"
#include "kt.h"
#include "g2p.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(KANTI_NO_THREADS)
  static void kanti_lock(void) {}
  static void kanti_unlock(void) {}
#elif defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  static SRWLOCK g_kanti_lock = SRWLOCK_INIT;
  static void kanti_lock(void) { AcquireSRWLockExclusive(&g_kanti_lock); }
  static void kanti_unlock(void) { ReleaseSRWLockExclusive(&g_kanti_lock); }
#else
  #include <pthread.h>
  static pthread_mutex_t g_kanti_lock = PTHREAD_MUTEX_INITIALIZER;
  static void kanti_lock(void) { pthread_mutex_lock(&g_kanti_lock); }
  static void kanti_unlock(void) { pthread_mutex_unlock(&g_kanti_lock); }
#endif

static int kanti_is_blank(const char *s) {
    if (!s) return 1;
    while (*s) {
        unsigned char c = (unsigned char)*s;
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != '\v' && c != '\f') {
            return 0;
        }
        s++;
    }
    return 1;
}

static void put_le16(uint8_t *dst, uint16_t v) {
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put_le32(uint8_t *dst, uint32_t v) {
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
    dst[2] = (uint8_t)((v >> 16) & 0xFFu);
    dst[3] = (uint8_t)((v >> 24) & 0xFFu);
}

const char *kanti_version(void) {
    return KANTI_VERSION_STRING;
}

int kanti_abi_version(void) {
    return KANTI_ABI_VERSION;
}

int kanti_sample_rate(void) {
    return KANTI_SAMPLE_RATE;
}

uint32_t kanti_default_seed(void) {
    return KANTI_DEFAULT_SEED;
}

const char *kanti_strerror(int err) {
    switch (err) {
        case KANTI_OK:              return "ok";
        case KANTI_ERR_INVALID_ARG: return "invalid argument";
        case KANTI_ERR_EMPTY_TEXT:  return "text must not be empty";
        case KANTI_ERR_UNSPEAKABLE: return "text produced no speakable phonemes";
        case KANTI_ERR_OOM:         return "out of memory";
        case KANTI_ERR_ABORTED:     return "stream aborted by callback";
        case KANTI_ERR_IO:          return "i/o error";
        case KANTI_ERR_INTERNAL:    return "internal error";
        default:                    return "unknown error";
    }
}

int kanti_init(void) {
    kanti_lock();
    kt_init();
    kanti_unlock();
    return KANTI_OK;
}

typedef struct {
    kanti_stream_cb cb;
    void *user;
    int aborted;
    int emitted;
} stream_ctx;

static void stream_trampoline(const int16_t *pcm, int n, void *user) {
    stream_ctx *ctx = (stream_ctx *)user;
    if (ctx->aborted || n <= 0) return;
    if (ctx->cb(pcm, (size_t)n, ctx->user) != 0) {
        ctx->aborted = 1;
        return;
    }
    ctx->emitted += n;
}

/* kt_say() refuses more than 1,023 phonemes. A longer text is cut after a sentence,
   or else at a space. */
static size_t split_boundary(const char *s, size_t end) {
    size_t space = 0;
    for (size_t i = end; i > end / 2; --i) {
        if ((unsigned char)s[i] <= ' ') {
            if (s[i - 1] == '.' || s[i - 1] == '?' || s[i - 1] == '!') return i;
            if (!space) space = i;
        }
    }
    if (space) return space;
    while (end && ((unsigned char)s[end] & 0xC0u) == 0x80u) --end;
    return end;
}

static int say_any_length(const char *s, uint32_t seed, stream_ctx *ctx) {
    char piece[4096 + 16];
    uint8_t ids[1040];
    for (size_t left = strlen(s); left && !ctx->aborted;) {
        size_t n = left > 4096 ? split_boundary(s, 4096) : left;
        int count;
        for (;;) {
            if (!n) return -1;
            memcpy(piece, s, n);
            memset(piece + n, 0, 16);
            count = esp_g2p_text_to_ids(piece, ids, (int)sizeof ids, NULL);
            if (count < 1024) break;
            n = split_boundary(s, n / 2);
        }
        if (count >= 3 && kt_say(piece, seed, stream_trampoline, ctx) <= 0) return -1;
        s += n;
        left -= n;
    }
    return ctx->emitted;
}

int kanti_stream(const char *text, uint32_t seed, kanti_stream_cb cb, void *user) {
    if (!text || !cb) return KANTI_ERR_INVALID_ARG;
    if (kanti_is_blank(text)) return KANTI_ERR_EMPTY_TEXT;

    uint32_t eff_seed = seed ? seed : KANTI_DEFAULT_SEED;
    stream_ctx ctx;
    ctx.cb = cb;
    ctx.user = user;
    ctx.aborted = 0;
    ctx.emitted = 0;

    kanti_lock();
    kt_init();
    int r = say_any_length(text, eff_seed, &ctx);
    kanti_unlock();

    if (ctx.aborted) return KANTI_ERR_ABORTED;
    if (r <= 0) return KANTI_ERR_UNSPEAKABLE;
    return ctx.emitted;
}

typedef struct {
    int16_t *data;
    size_t len;
    size_t cap;
    int oom;
} pcm_vec;

static int collect_pcm_cb(const int16_t *pcm, size_t count, void *user) {
    pcm_vec *v = (pcm_vec *)user;
    if (count == 0) return 0;
    if (v->len + count > v->cap) {
        size_t next = v->cap ? v->cap : 48000u;
        while (next < v->len + count) {
            if (next > ((size_t)-1) / 2u / sizeof(int16_t)) {
                v->oom = 1;
                return 1;
            }
            next *= 2u;
        }
        int16_t *p = (int16_t *)realloc(v->data, next * sizeof(int16_t));
        if (!p) {
            v->oom = 1;
            return 1;
        }
        v->data = p;
        v->cap = next;
    }
    memcpy(v->data + v->len, pcm, count * sizeof(int16_t));
    v->len += count;
    return 0;
}

int kanti_say(const char *text, uint32_t seed, int16_t **out_pcm, size_t *out_len) {
    if (!out_pcm || !out_len) return KANTI_ERR_INVALID_ARG;
    *out_pcm = NULL;
    *out_len = 0;
    if (!text) return KANTI_ERR_INVALID_ARG;
    if (kanti_is_blank(text)) return KANTI_ERR_EMPTY_TEXT;

    pcm_vec v;
    v.data = NULL;
    v.len = 0;
    v.cap = 0;
    v.oom = 0;

    int r = kanti_stream(text, seed, collect_pcm_cb, &v);
    if (v.oom) {
        free(v.data);
        return KANTI_ERR_OOM;
    }
    if (r < 0) {
        free(v.data);
        return r;
    }
    *out_pcm = v.data;
    *out_len = v.len;
    return KANTI_OK;
}

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
    int oom;
} wav_vec;

static int collect_wav_cb(const int16_t *pcm, size_t count, void *user) {
    wav_vec *v = (wav_vec *)user;
    if (count == 0) return 0;
    size_t add = count * 2u;
    if (v->len + add > v->cap) {
        size_t next = v->cap ? v->cap : (44u + 96000u);
        while (next < v->len + add) {
            if (next > ((size_t)-1) / 2u) {
                v->oom = 1;
                return 1;
            }
            next *= 2u;
        }
        uint8_t *p = (uint8_t *)realloc(v->data, next);
        if (!p) {
            v->oom = 1;
            return 1;
        }
        v->data = p;
        v->cap = next;
    }
    uint8_t *dst = v->data + v->len;
    for (size_t i = 0; i < count; i++) {
        put_le16(dst + i * 2u, (uint16_t)pcm[i]);
    }
    v->len += add;
    return 0;
}

int kanti_wav(const char *text, uint32_t seed, uint8_t **out_wav, size_t *out_len) {
    if (!out_wav || !out_len) return KANTI_ERR_INVALID_ARG;
    *out_wav = NULL;
    *out_len = 0;
    if (!text) return KANTI_ERR_INVALID_ARG;
    if (kanti_is_blank(text)) return KANTI_ERR_EMPTY_TEXT;

    wav_vec v;
    v.cap = 44u + 96000u;
    v.data = (uint8_t *)malloc(v.cap);
    if (!v.data) return KANTI_ERR_OOM;
    v.len = 44u;
    v.oom = 0;

    int r = kanti_stream(text, seed, collect_wav_cb, &v);
    if (v.oom) {
        free(v.data);
        return KANTI_ERR_OOM;
    }
    if (r < 0) {
        free(v.data);
        return r;
    }

    uint32_t data_bytes = (uint32_t)(v.len - 44u);
    memcpy(v.data + 0, "RIFF", 4);
    put_le32(v.data + 4, 36u + data_bytes);
    memcpy(v.data + 8, "WAVEfmt ", 8);
    put_le32(v.data + 16, 16u);
    put_le16(v.data + 20, 1u);
    put_le16(v.data + 22, 1u);
    put_le32(v.data + 24, (uint32_t)KANTI_SAMPLE_RATE);
    put_le32(v.data + 28, (uint32_t)(KANTI_SAMPLE_RATE * 2));
    put_le16(v.data + 32, 2u);
    put_le16(v.data + 34, 16u);
    memcpy(v.data + 36, "data", 4);
    put_le32(v.data + 40, data_bytes);

    *out_wav = v.data;
    *out_len = v.len;
    return KANTI_OK;
}

int kanti_wav_to_file(const char *text, uint32_t seed, const char *path) {
    if (!path || !*path) return KANTI_ERR_INVALID_ARG;

    uint8_t *wav = NULL;
    size_t len = 0;
    int r = kanti_wav(text, seed, &wav, &len);
    if (r != KANTI_OK) return r;

    size_t plen = strlen(path);
    char *part = (char *)malloc(plen + 6u);
    if (!part) {
        free(wav);
        return KANTI_ERR_OOM;
    }
    memcpy(part, path, plen);
    memcpy(part + plen, ".part", 6u);

    FILE *fp = fopen(part, "wb");
    if (!fp) {
        free(part);
        free(wav);
        return KANTI_ERR_IO;
    }
    size_t wrote = fwrite(wav, 1, len, fp);
    int ferr = ferror(fp);
    int cerr = fclose(fp);
    free(wav);

    if (wrote != len || ferr || cerr || rename(part, path) != 0) {
        remove(part);
        free(part);
        return KANTI_ERR_IO;
    }
    free(part);
    return KANTI_OK;
}

void kanti_free(void *ptr) {
    free(ptr);
}
