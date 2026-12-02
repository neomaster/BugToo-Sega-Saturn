#include "platform/host_audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    OUT_RATE = 44100,
    ENV_LEN = 32,
    MAX_VOICES = 8,
    PCM_SCALE = 180
};

static int fail(const char *msg) {
    fprintf(stderr, "test_audio_mixer: FAIL (%s)\n", msg);
    return 1;
}

static void fill_const(int8_t *pcm, size_t n, int8_t v) {
    for (size_t i = 0; i < n; ++i) pcm[i] = v;
}

static unsigned drain_frames(bt_sfx_mixer *m, unsigned vol, int muted, int stereo_on,
                             unsigned max_frames, int *saw_nonzero) {
    int16_t buf[2];
    unsigned total = 0u;
    if (saw_nonzero) *saw_nonzero = 0;
    while (bt_sfx_mixer_active_count(m) > 0 && total < max_frames) {
        buf[0] = 0;
        buf[1] = 0;
        bt_sfx_mixer_render(m, buf, 1u, vol, muted, stereo_on);
        if (saw_nonzero && (buf[0] != 0 || buf[1] != 0)) *saw_nonzero = 1;
        total++;
    }
    return total;
}

/* 1) Linear 16.16 resample: 11025→4x, 22050→2x, non-null interpolation. */
static int test_resample_ratio(void) {
    bt_sfx_mixer *m = bt_sfx_mixer_create();
    if (!m) return fail("resample: create");

    enum { N = 100 };
    int8_t pcm[N];
    fill_const(pcm, (size_t)N, 64);

    if (bt_sfx_mixer_play_pcm8(m, pcm, (size_t)N, 11025u) != 0) {
        bt_sfx_mixer_destroy(m);
        return fail("resample: play 11025");
    }
    {
        int nz = 0;
        unsigned frames_4x = drain_frames(m, 15u, 0, 1, 2000u, &nz);
        if (frames_4x != (unsigned)N * 4u) {
            bt_sfx_mixer_destroy(m);
            return fail("resample: 11025 length not ~4x");
        }
        if (!nz) {
            bt_sfx_mixer_destroy(m);
            return fail("resample: 11025 silent");
        }
    }

    if (bt_sfx_mixer_play_pcm8(m, pcm, (size_t)N, 22050u) != 0) {
        bt_sfx_mixer_destroy(m);
        return fail("resample: play 22050");
    }
    {
        int nz = 0;
        unsigned frames_2x = drain_frames(m, 15u, 0, 1, 2000u, &nz);
        if (frames_2x != (unsigned)N * 2u) {
            bt_sfx_mixer_destroy(m);
            return fail("resample: 22050 length not ~2x");
        }
        if (!nz) {
            bt_sfx_mixer_destroy(m);
            return fail("resample: 22050 silent");
        }
    }

    /* Adjacent samples 0 → 100 at half-rate → mid-frame must interpolate. */
    {
        int8_t step[4];
        step[0] = 0;
        step[1] = 100;
        step[2] = 0;
        step[3] = 0;
        if (bt_sfx_mixer_play_pcm8(m, step, 4u, 22050u) != 0) {
            bt_sfx_mixer_destroy(m);
            return fail("resample: play step");
        }
        int16_t out[16 * 2];
        memset(out, 0, sizeof(out));
        bt_sfx_mixer_render(m, out, 16u, 15u, 0, 1);
        int found_interp = 0;
        const int16_t peak = (int16_t)(100 * PCM_SCALE);
        for (unsigned f = 1u; f < 16u; ++f) {
            const int16_t s = out[f * 2u];
            if (s != 0 && s != peak && s > 0) {
                found_interp = 1;
                break;
            }
        }
        bt_sfx_mixer_destroy(m);
        if (!found_interp) return fail("resample: linear interp null");
    }
    return 0;
}

/* 2) Attack/release envelope of 32 frames. */
static int test_envelope(void) {
    bt_sfx_mixer *m = bt_sfx_mixer_create();
    if (!m) return fail("envelope: create");

    enum { N = 200 };
    int8_t pcm[N];
    fill_const(pcm, (size_t)N, 100);
    if (bt_sfx_mixer_play_pcm8(m, pcm, (size_t)N, (unsigned)OUT_RATE) != 0) {
        bt_sfx_mixer_destroy(m);
        return fail("envelope: play");
    }

    int16_t one[2];
    int32_t prev = -1;
    for (unsigned f = 0u; f < (unsigned)ENV_LEN; ++f) {
        bt_sfx_mixer_render(m, one, 1u, 15u, 0, 1);
        const int32_t a = (int32_t)one[0];
        if (f == 0u) {
            if (a != 0) {
                bt_sfx_mixer_destroy(m);
                return fail("envelope: frame 0 not null");
            }
        } else if (a <= prev) {
            bt_sfx_mixer_destroy(m);
            return fail("envelope: attack not monotonic");
        }
        prev = a;
        if (one[0] != one[1]) {
            bt_sfx_mixer_destroy(m);
            return fail("envelope: dual-mono mismatch");
        }
    }

    /* Seek into release: frames_total == 200, release when remain < 32. */
    {
        int16_t chunk[128 * 2];
        unsigned advanced = (unsigned)ENV_LEN;
        while (advanced < 168u) {
            unsigned n = 128u;
            if (advanced + n > 168u) n = 168u - advanced;
            bt_sfx_mixer_render(m, chunk, n, 15u, 0, 1);
            advanced += n;
        }
    }

    {
        int32_t prev_abs = 0x7FFFFFFF;
        int saw_decay = 0;
        for (unsigned f = 0u; f < 40u && bt_sfx_mixer_active_count(m) > 0; ++f) {
            bt_sfx_mixer_render(m, one, 1u, 15u, 0, 1);
            const int32_t a = (one[0] < 0) ? -(int32_t)one[0] : (int32_t)one[0];
            if (a < prev_abs) saw_decay = 1;
            prev_abs = a;
        }
        bt_sfx_mixer_destroy(m);
        if (!saw_decay) return fail("envelope: release not decaying");
    }
    return 0;
}

/* 3) 8-voice polyphony + strict saturation to [-32767, 32767]. */
static int test_polyphony_saturation(void) {
    bt_sfx_mixer *m = bt_sfx_mixer_create();
    if (!m) return fail("poly: create");

    enum { N = 256, FRAMES = 128 };
    int8_t pos[N];
    int8_t neg[N];
    fill_const(pos, (size_t)N, (int8_t)127);
    fill_const(neg, (size_t)N, (int8_t)-128);

    for (int i = 0; i < MAX_VOICES; ++i) {
        if (bt_sfx_mixer_play_pcm8(m, pos, (size_t)N, (unsigned)OUT_RATE) != 0) {
            bt_sfx_mixer_destroy(m);
            return fail("poly: play +127");
        }
    }
    if (bt_sfx_mixer_active_count(m) != MAX_VOICES) {
        bt_sfx_mixer_destroy(m);
        return fail("poly: expected 8 active");
    }

    {
        int16_t *out = (int16_t *)malloc((size_t)FRAMES * 2u * sizeof(int16_t));
        if (!out) {
            bt_sfx_mixer_destroy(m);
            return fail("poly: alloc");
        }
        bt_sfx_mixer_render(m, out, (unsigned)FRAMES, 15u, 0, 1);
        for (unsigned f = 0u; f < (unsigned)FRAMES; ++f) {
            const int16_t L = out[f * 2u];
            const int16_t R = out[f * 2u + 1u];
            if (L < -32767 || L > 32767 || R < -32767 || R > 32767) {
                free(out);
                bt_sfx_mixer_destroy(m);
                return fail("poly: overflow/wrap");
            }
            if (f >= (unsigned)ENV_LEN) {
                if (L != 32767 || R != 32767) {
                    free(out);
                    bt_sfx_mixer_destroy(m);
                    return fail("poly: +sat not clamped to 32767");
                }
            }
        }
        free(out);
    }

    (void)drain_frames(m, 15u, 0, 1, 10000u, NULL);

    for (int i = 0; i < MAX_VOICES; ++i) {
        if (bt_sfx_mixer_play_pcm8(m, neg, (size_t)N, (unsigned)OUT_RATE) != 0) {
            bt_sfx_mixer_destroy(m);
            return fail("poly: play -128");
        }
    }
    {
        int16_t *out = (int16_t *)malloc((size_t)FRAMES * 2u * sizeof(int16_t));
        if (!out) {
            bt_sfx_mixer_destroy(m);
            return fail("poly: alloc neg");
        }
        bt_sfx_mixer_render(m, out, (unsigned)FRAMES, 15u, 0, 1);
        for (unsigned f = (unsigned)ENV_LEN; f < (unsigned)FRAMES; ++f) {
            if (out[f * 2u] != -32767 || out[f * 2u + 1u] != -32767) {
                free(out);
                bt_sfx_mixer_destroy(m);
                return fail("poly: -sat not clamped to -32767");
            }
        }
        free(out);
    }

    bt_sfx_mixer_destroy(m);
    return 0;
}

/* 4) Voice-steal: 9th voice keeps active_count == 8, frees oldest cleanly. */
static int test_voice_steal(void) {
    bt_sfx_mixer *m = bt_sfx_mixer_create();
    if (!m) return fail("steal: create");

    enum { N = 4096 };
    int8_t pcm[N];
    fill_const(pcm, (size_t)N, 40);

    for (int i = 0; i < MAX_VOICES; ++i) {
        if (bt_sfx_mixer_play_pcm8(m, pcm, (size_t)N, (unsigned)OUT_RATE) != 0) {
            bt_sfx_mixer_destroy(m);
            return fail("steal: fill 8");
        }
    }
    if (bt_sfx_mixer_active_count(m) != MAX_VOICES) {
        bt_sfx_mixer_destroy(m);
        return fail("steal: not 8 before");
    }

    if (bt_sfx_mixer_play_pcm8(m, pcm, (size_t)N, (unsigned)OUT_RATE) != 0) {
        bt_sfx_mixer_destroy(m);
        return fail("steal: 9th play");
    }
    if (bt_sfx_mixer_active_count(m) != MAX_VOICES) {
        bt_sfx_mixer_destroy(m);
        return fail("steal: count != 8 after steal");
    }

    bt_sfx_mixer_destroy(m);
    return 0;
}

/* 5) muted / vol==0 silence + advance; long clip 32768 plays past 16384. */
static int test_mute_vol_long(void) {
    bt_sfx_mixer *m = bt_sfx_mixer_create();
    if (!m) return fail("mute: create");

    enum { N = 512, CHUNK = 64 };
    int8_t pcm[N];
    fill_const(pcm, (size_t)N, 80);
    int16_t buf[CHUNK * 2];

    if (bt_sfx_mixer_play_pcm8(m, pcm, (size_t)N, (unsigned)OUT_RATE) != 0) {
        bt_sfx_mixer_destroy(m);
        return fail("mute: play");
    }
    {
        int all_zero = 1;
        while (bt_sfx_mixer_active_count(m) > 0) {
            bt_sfx_mixer_render(m, buf, (unsigned)CHUNK, 15u, 1, 1);
            for (unsigned i = 0u; i < (unsigned)CHUNK * 2u; ++i) {
                if (buf[i] != 0) all_zero = 0;
            }
        }
        if (!all_zero) {
            bt_sfx_mixer_destroy(m);
            return fail("mute: non-zero while muted");
        }
        if (bt_sfx_mixer_active_count(m) != 0) {
            bt_sfx_mixer_destroy(m);
            return fail("mute: voices not drained");
        }
    }

    if (bt_sfx_mixer_play_pcm8(m, pcm, (size_t)N, (unsigned)OUT_RATE) != 0) {
        bt_sfx_mixer_destroy(m);
        return fail("vol0: play");
    }
    {
        int all_zero = 1;
        while (bt_sfx_mixer_active_count(m) > 0) {
            bt_sfx_mixer_render(m, buf, (unsigned)CHUNK, 0u, 0, 1);
            for (unsigned i = 0u; i < (unsigned)CHUNK * 2u; ++i) {
                if (buf[i] != 0) all_zero = 0;
            }
        }
        if (!all_zero) {
            bt_sfx_mixer_destroy(m);
            return fail("vol0: non-zero output");
        }
    }

    {
        enum { LONG_N = 32768 };
        int8_t *long_pcm = (int8_t *)malloc((size_t)LONG_N);
        if (!long_pcm) {
            bt_sfx_mixer_destroy(m);
            return fail("long: alloc");
        }
        fill_const(long_pcm, (size_t)LONG_N, 50);
        if (bt_sfx_mixer_play_pcm8(m, long_pcm, (size_t)LONG_N, (unsigned)OUT_RATE) != 0) {
            free(long_pcm);
            bt_sfx_mixer_destroy(m);
            return fail("long: play");
        }
        free(long_pcm);

        unsigned rendered = 0u;
        while (rendered < 16384u && bt_sfx_mixer_active_count(m) > 0) {
            bt_sfx_mixer_render(m, buf, (unsigned)CHUNK, 15u, 0, 1);
            rendered += (unsigned)CHUNK;
        }
        if (bt_sfx_mixer_active_count(m) == 0) {
            bt_sfx_mixer_destroy(m);
            return fail("long: truncated before 16384");
        }
        while (bt_sfx_mixer_active_count(m) > 0 && rendered < (unsigned)LONG_N + 64u) {
            bt_sfx_mixer_render(m, buf, (unsigned)CHUNK, 15u, 0, 1);
            rendered += (unsigned)CHUNK;
        }
        if (bt_sfx_mixer_active_count(m) != 0) {
            bt_sfx_mixer_destroy(m);
            return fail("long: did not finish");
        }
        if (rendered < (unsigned)LONG_N) {
            bt_sfx_mixer_destroy(m);
            return fail("long: ended early");
        }
    }

    bt_sfx_mixer_destroy(m);
    return 0;
}

int main(void) {
    if (test_resample_ratio() != 0) return 1;
    if (test_envelope() != 0) return 1;
    if (test_polyphony_saturation() != 0) return 1;
    if (test_voice_steal() != 0) return 1;
    if (test_mute_vol_long() != 0) return 1;

    printf("test_audio_mixer: PASS (resample 16.16, envelope 32, polyphony/sat, "
           "voice-steal, mute/vol0/long-clip)\n");
    return 0;
}
