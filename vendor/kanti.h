#ifndef KANTI_H
#define KANTI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KANTI_VERSION_MAJOR 1
#define KANTI_VERSION_MINOR 1
#define KANTI_VERSION_PATCH 0
#define KANTI_VERSION_STRING "1.1.0"
#define KANTI_ABI_VERSION 1

#define KANTI_SAMPLE_RATE 24000
#define KANTI_DEFAULT_SEED 0x5EED1234u
#define KANTI_HOP 192

#if defined(_WIN32) || defined(__CYGWIN__)
  #if defined(KANTI_BUILDING_DLL)
    #define KANTI_API __declspec(dllexport)
  #elif defined(KANTI_USE_DLL)
    #define KANTI_API __declspec(dllimport)
  #else
    #define KANTI_API
  #endif
#elif defined(__GNUC__) || defined(__clang__)
  #define KANTI_API __attribute__((visibility("default")))
#else
  #define KANTI_API
#endif

typedef enum kanti_error {
    KANTI_OK = 0,
    KANTI_ERR_INVALID_ARG = -1,
    KANTI_ERR_EMPTY_TEXT = -2,
    KANTI_ERR_UNSPEAKABLE = -3,
    KANTI_ERR_OOM = -4,
    KANTI_ERR_ABORTED = -5,
    KANTI_ERR_IO = -6,
    KANTI_ERR_INTERNAL = -7
} kanti_error;

/* Streaming callback invoked with up to KANTI_HOP (192) mono 16-bit PCM samples.
 * Return 0 to continue synthesis, or non-zero to stop early (kanti_stream returns KANTI_ERR_ABORTED). */
typedef int (*kanti_stream_cb)(const int16_t *pcm, size_t count, void *user);

/* Library metadata. */
KANTI_API const char *kanti_version(void);
KANTI_API int kanti_abi_version(void);
KANTI_API int kanti_sample_rate(void);
KANTI_API uint32_t kanti_default_seed(void);
KANTI_API const char *kanti_strerror(int err);

/* Optional warm-up: unpacks voice tables once behind the internal lock. Thread-safe. */
KANTI_API int kanti_init(void);

/* Stream 24 kHz mono signed 16-bit PCM chunks for text.
 * Pass seed = 0 to use KANTI_DEFAULT_SEED (0x5EED1234).
 * Returns total samples emitted (>= 0) on success, or a negative kanti_error code.
 * Thread-safe: concurrent calls are serialised behind an internal lock. */
KANTI_API int kanti_stream(const char *text, uint32_t seed, kanti_stream_cb cb, void *user);

/* Synthesize full 24 kHz mono signed 16-bit PCM buffer for text.
 * On success returns KANTI_OK, sets *out_pcm and *out_len (sample count).
 * Caller must free *out_pcm with kanti_free().
 * Thread-safe. */
KANTI_API int kanti_say(const char *text, uint32_t seed, int16_t **out_pcm, size_t *out_len);

/* Synthesize a complete 24 kHz mono 16-bit little-endian WAV byte buffer for text.
 * On success returns KANTI_OK, sets *out_wav and *out_len (byte count).
 * Caller must free *out_wav with kanti_free().
 * Thread-safe. */
KANTI_API int kanti_wav(const char *text, uint32_t seed, uint8_t **out_wav, size_t *out_len);

/* Synthesize speech and write a WAV file atomically via a .part file.
 * Returns KANTI_OK on success or a negative kanti_error code.
 * Thread-safe. */
KANTI_API int kanti_wav_to_file(const char *text, uint32_t seed, const char *path);

/* Free a buffer returned by kanti_say() or kanti_wav(). Safe to pass NULL. */
KANTI_API void kanti_free(void *ptr);

#ifdef __cplusplus
}
#endif

#endif /* KANTI_H */
