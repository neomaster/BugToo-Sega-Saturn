#include "host_audio.h"
#include <stdlib.h>
#include <string.h>

/* ---- Pure 8-voice SCSP-style PCM8 mixer (44.1 kHz stereo, no device) ---- */

enum {
    SFX_VOICES = 8,
    SFX_MAX_SAMPLES = 262144,
    SFX_OUT_RATE = 44100,
    SFX_ENV_LEN = 32,
    SFX_PCM_SCALE = 180
};

typedef struct {
    int16_t *pcm;           /* owned, scaled PCM16 mono */
    size_t length;          /* input samples */
    uint32_t phase;         /* 16.16 playback phase */
    uint32_t phase_inc;     /* rate/44100 in 16.16 */
    uint32_t frames_out;    /* output frames already mixed */
    uint32_t frames_total;  /* estimated total output frames */
    uint32_t age;           /* monotonic start stamp for voice-steal */
    int active;
} sfx_voice;

struct bt_sfx_mixer {
    sfx_voice voices[SFX_VOICES];
    uint32_t age_seq;
};

static int32_t sfx_clamp_i16(int32_t v) {
    if (v > 32767) return 32767;
    if (v < -32767) return -32767;
    return v;
}

static void sfx_voice_clear(sfx_voice *v) {
    free(v->pcm);
    memset(v, 0, sizeof(*v));
}

bt_sfx_mixer *bt_sfx_mixer_create(void) {
    bt_sfx_mixer *m = (bt_sfx_mixer *)calloc(1u, sizeof(*m));
    if (!m) return NULL;
    m->age_seq = 1u;
    return m;
}

void bt_sfx_mixer_clear(bt_sfx_mixer *m) {
    if (!m) return;
    for (int i = 0; i < SFX_VOICES; ++i) {
        sfx_voice_clear(&m->voices[i]);
    }
}

void bt_sfx_mixer_destroy(bt_sfx_mixer *m) {
    if (!m) return;
    bt_sfx_mixer_clear(m);
    free(m);
}

int bt_sfx_mixer_active_count(const bt_sfx_mixer *m) {
    if (!m) return 0;
    int n = 0;
    for (int i = 0; i < SFX_VOICES; ++i) {
        if (m->voices[i].active) n++;
    }
    return n;
}

int bt_sfx_mixer_play_pcm8(bt_sfx_mixer *m, const int8_t *pcm, size_t length, unsigned rate) {
    if (!m || !pcm || length == 0u) return -1;
    if (length > (size_t)SFX_MAX_SAMPLES) length = (size_t)SFX_MAX_SAMPLES;

    unsigned src_rate = rate ? rate : 11025u;
    if (src_rate < 8000u) src_rate = 8000u;
    if (src_rate > 44100u) src_rate = 44100u;

    int16_t *copy = (int16_t *)malloc(length * sizeof(int16_t));
    if (!copy) return -1;
    for (size_t i = 0; i < length; ++i) {
        copy[i] = (int16_t)((int)pcm[i] * SFX_PCM_SCALE);
    }

    const uint32_t phase_inc = ((uint32_t)src_rate << 16) / (uint32_t)SFX_OUT_RATE;
    uint32_t frames_total = 1u;
    if (phase_inc > 0u) {
        frames_total = (uint32_t)(((uint64_t)length << 16) / (uint64_t)phase_inc);
        if (frames_total == 0u) frames_total = 1u;
    }

    int slot = -1;
    for (int i = 0; i < SFX_VOICES; ++i) {
        if (!m->voices[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        /* Voice-steal oldest active slot. */
        uint32_t oldest = 0xFFFFFFFFu;
        for (int i = 0; i < SFX_VOICES; ++i) {
            if (m->voices[i].age < oldest) {
                oldest = m->voices[i].age;
                slot = i;
            }
        }
    }

    sfx_voice *v = &m->voices[slot];
    sfx_voice_clear(v);
    v->pcm = copy;
    v->length = length;
    v->phase = 0u;
    v->phase_inc = phase_inc ? phase_inc : 1u;
    v->frames_out = 0u;
    v->frames_total = frames_total;
    v->age = m->age_seq++;
    if (m->age_seq == 0u) m->age_seq = 1u;
    v->active = 1;
    return 0;
}

void bt_sfx_mixer_render(bt_sfx_mixer *m, int16_t *dst_stereo, unsigned nframes,
                         unsigned vol_0_15, int muted, int stereo_on) {
    if (!dst_stereo || nframes == 0u) return;
    if (!m) {
        memset(dst_stereo, 0, (size_t)nframes * 2u * sizeof(int16_t));
        return;
    }

    unsigned vol = vol_0_15;
    if (vol > 15u) vol = 15u;
    const int do_mix = (!muted && vol > 0u);

    for (unsigned f = 0; f < nframes; ++f) {
        int32_t sum = 0;
        if (do_mix) {
            for (int vi = 0; vi < SFX_VOICES; ++vi) {
                sfx_voice *v = &m->voices[vi];
                if (!v->active || !v->pcm || v->length == 0u) continue;

                const uint32_t idx = v->phase >> 16;
                if (idx >= v->length) {
                    sfx_voice_clear(v);
                    continue;
                }

                int32_t s;
                if (idx + 1u >= v->length) {
                    s = (int32_t)v->pcm[idx];
                } else {
                    /* Linear resample: interpolate between adjacent PCM16 samples. */
                    const int32_t s0 = (int32_t)v->pcm[idx];
                    const int32_t s1 = (int32_t)v->pcm[idx + 1u];
                    const int32_t frac = (int32_t)(v->phase & 0xFFFFu);
                    s = s0 + (int32_t)(((int64_t)(s1 - s0) * frac) >> 16);
                }

                /* Linear attack / release envelope (32 output frames). */
                int32_t env = 256;
                if (v->frames_out < (uint32_t)SFX_ENV_LEN) {
                    env = (int32_t)((v->frames_out * 256u) / (uint32_t)SFX_ENV_LEN);
                }
                if (v->frames_total > 0u) {
                    const uint32_t remain =
                        (v->frames_out < v->frames_total) ? (v->frames_total - v->frames_out) : 0u;
                    if (remain < (uint32_t)SFX_ENV_LEN) {
                        const int32_t rel = (int32_t)((remain * 256u) / (uint32_t)SFX_ENV_LEN);
                        if (rel < env) env = rel;
                    }
                }

                s = (int32_t)(((int64_t)s * env * (int64_t)vol) / (256 * 15));
                sum += s;

                v->phase += v->phase_inc;
                v->frames_out++;
                if ((v->phase >> 16) >= v->length ||
                    (v->frames_total > 0u && v->frames_out >= v->frames_total)) {
                    sfx_voice_clear(v);
                }
            }
        } else {
            /* Keep phase advancing while muted / vol==0 so clips still expire. */
            for (int vi = 0; vi < SFX_VOICES; ++vi) {
                sfx_voice *v = &m->voices[vi];
                if (!v->active) continue;
                v->phase += v->phase_inc;
                v->frames_out++;
                if ((v->phase >> 16) >= v->length ||
                    (v->frames_total > 0u && v->frames_out >= v->frames_total)) {
                    sfx_voice_clear(v);
                }
            }
        }

        const int16_t out = (int16_t)sfx_clamp_i16(sum);
        /* Mono PCM8 → dual-mono; stereo_on off keeps L==R fold (same as CD-DA mono). */
        dst_stereo[f * 2u] = out;
        dst_stereo[f * 2u + 1u] = out;
        if (!stereo_on) {
            dst_stereo[f * 2u + 1u] = dst_stereo[f * 2u];
        }
    }
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

static volatile LONG g_muted = 0;
static volatile LONG g_stereo = 1;
static volatile LONG g_vol_level = 15;

struct bt_host_audio {
    HWAVEOUT hwo;
    HANDLE thread;
    volatile LONG stop_flag;
    cdimage *cd;
    int track;
    int16_t *pcm_copy;
    size_t pcm_samples;
    unsigned rate;
    unsigned channels;
};

static DWORD WINAPI cdda_thread_proc(LPVOID arg) {
    bt_host_audio *a = (bt_host_audio *)arg;
    const cd_track *t = cd_track_get(a->cd, a->track);
    if (!t || !t->available || t->sectors <= t->index01_frame) return 0;

    enum { NBUFS = 4, SECS_PER_BUF = 8 };
    enum { BUF_BYTES = SECS_PER_BUF * CD_RAW_SECTOR };
    uint8_t *bufs[NBUFS];
    WAVEHDR hdrs[NBUFS];
    memset(hdrs, 0, sizeof(hdrs));

    for (int i = 0; i < NBUFS; ++i) {
        bufs[i] = (uint8_t *)calloc(BUF_BYTES, 1u);
        hdrs[i].lpData = (LPSTR)bufs[i];
        hdrs[i].dwBufferLength = BUF_BYTES;
        waveOutPrepareHeader(a->hwo, &hdrs[i], sizeof(WAVEHDR));
    }

    uint32_t total_frames = t->sectors - t->index01_frame;
    uint32_t cur = 0;

    while (!a->stop_flag) {
        int queued_any = 0;
        LONG lvl = g_muted ? 0 : g_vol_level;
        if (lvl < 0) lvl = 0;
        if (lvl > 15) lvl = 15;
        for (int i = 0; i < NBUFS && !a->stop_flag; ++i) {
            if ((hdrs[i].dwFlags & WHDR_INQUEUE) != 0) continue;
            for (int s = 0; s < SECS_PER_BUF; ++s) {
                if (cur >= total_frames) cur = 0;
                if (cd_read_audio(a->cd, a->track, cur, bufs[i] + (size_t)s * CD_RAW_SECTOR) != 0) {
                    memset(bufs[i] + (size_t)s * CD_RAW_SECTOR, 0, CD_RAW_SECTOR);
                }
                cur++;
            }
            int16_t *samples = (int16_t *)(void *)bufs[i];
            size_t nframes = BUF_BYTES / 4u;
            if (!g_stereo) {
                for (size_t f = 0; f < nframes; ++f) {
                    int16_t m = (int16_t)(((int)samples[f * 2u] + (int)samples[f * 2u + 1u]) / 2);
                    samples[f * 2u] = m;
                    samples[f * 2u + 1u] = m;
                }
            }
            if (lvl < 15) {
                for (size_t k = 0; k < nframes * 2u; ++k) {
                    samples[k] = (int16_t)(((int32_t)samples[k] * (int32_t)lvl) / 15);
                }
            }
            waveOutWrite(a->hwo, &hdrs[i], sizeof(WAVEHDR));
            queued_any = 1;
        }
        Sleep(queued_any ? 10 : 20);
    }

    waveOutReset(a->hwo);
    for (int i = 0; i < NBUFS; ++i) {
        waveOutUnprepareHeader(a->hwo, &hdrs[i], sizeof(WAVEHDR));
        free(bufs[i]);
    }
    return 0;
}

static DWORD WINAPI pcm16_thread_proc(LPVOID arg) {
    bt_host_audio *a = (bt_host_audio *)arg;
    enum { NBUFS = 4, CHUNK_SAMPLES = 4096 };
    int16_t *bufs[NBUFS];
    WAVEHDR hdrs[NBUFS];
    memset(hdrs, 0, sizeof(hdrs));

    for (int i = 0; i < NBUFS; ++i) {
        bufs[i] = (int16_t *)calloc(CHUNK_SAMPLES, sizeof(int16_t));
        if (!bufs[i]) {
            for (int j = 0; j < i; ++j) {
                waveOutUnprepareHeader(a->hwo, &hdrs[j], sizeof(WAVEHDR));
                free(bufs[j]);
            }
            return 1;
        }
        hdrs[i].lpData = (LPSTR)bufs[i];
        hdrs[i].dwBufferLength = (DWORD)(CHUNK_SAMPLES * sizeof(int16_t));
        waveOutPrepareHeader(a->hwo, &hdrs[i], sizeof(WAVEHDR));
    }

    size_t pos = 0;
    while (!a->stop_flag) {
        int any_in_queue = 0;
        int queued_any = 0;
        LONG lvl = g_muted ? 0 : g_vol_level;
        if (lvl < 0) lvl = 0;
        if (lvl > 15) lvl = 15;

        for (int i = 0; i < NBUFS && !a->stop_flag; ++i) {
            if ((hdrs[i].dwFlags & WHDR_INQUEUE) != 0) {
                any_in_queue = 1;
                continue;
            }
            if (pos >= a->pcm_samples) continue;
            size_t take = a->pcm_samples - pos;
            if (take > (size_t)CHUNK_SAMPLES) take = (size_t)CHUNK_SAMPLES;
            memcpy(bufs[i], a->pcm_copy + pos, take * sizeof(int16_t));
            pos += take;

            if (!g_stereo && a->channels == 2u) {
                for (size_t f = 0; f + 1u < take; f += 2u) {
                    int16_t m = (int16_t)(((int)bufs[i][f] + (int)bufs[i][f + 1u]) / 2);
                    bufs[i][f] = m;
                    bufs[i][f + 1u] = m;
                }
            }
            if (lvl < 15) {
                for (size_t k = 0; k < take; ++k) {
                    bufs[i][k] = (int16_t)(((int32_t)bufs[i][k] * (int32_t)lvl) / 15);
                }
            }
            hdrs[i].dwBufferLength = (DWORD)(take * sizeof(int16_t));
            waveOutWrite(a->hwo, &hdrs[i], sizeof(WAVEHDR));
            queued_any = 1;
            any_in_queue = 1;
        }
        if (pos >= a->pcm_samples && !any_in_queue) break;
        Sleep(queued_any ? 8 : 15);
    }

    waveOutReset(a->hwo);
    for (int i = 0; i < NBUFS; ++i) {
        waveOutUnprepareHeader(a->hwo, &hdrs[i], sizeof(WAVEHDR));
        free(bufs[i]);
    }
    return 0;
}

bt_host_audio *bt_audio_start_cdda(cdimage *cd, int track) {
    if (!cd || g_muted) return NULL;
    const cd_track *t = cd_track_get(cd, track);
    if (!t || !t->available) return NULL;

    bt_host_audio *a = (bt_host_audio *)calloc(1u, sizeof(*a));
    if (!a) return NULL;
    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = 44100;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = 44100 * 4;
    if (waveOutOpen(&a->hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        free(a);
        return NULL;
    }
    a->cd = cd;
    a->track = track;
    a->thread = CreateThread(NULL, 0, cdda_thread_proc, a, 0, NULL);
    return a;
}

bt_host_audio *bt_audio_start_pcm16(const int16_t *pcm, size_t samples, unsigned rate, unsigned channels) {
    if (!pcm || samples == 0 || g_muted) return NULL;
    bt_host_audio *a = (bt_host_audio *)calloc(1u, sizeof(*a));
    if (!a) return NULL;
    a->pcm_copy = (int16_t *)malloc(samples * sizeof(int16_t));
    if (!a->pcm_copy) { free(a); return NULL; }
    memcpy(a->pcm_copy, pcm, samples * sizeof(int16_t));
    a->pcm_samples = samples;
    a->rate = rate ? rate : 44100u;
    a->channels = (channels == 1u || channels == 2u) ? channels : 2u;

    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = (WORD)a->channels;
    wf.nSamplesPerSec = a->rate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = (WORD)(a->channels * 2u);
    wf.nAvgBytesPerSec = a->rate * wf.nBlockAlign;
    if (waveOutOpen(&a->hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        free(a->pcm_copy);
        free(a);
        return NULL;
    }
    a->thread = CreateThread(NULL, 0, pcm16_thread_proc, a, 0, NULL);
    return a;
}

void bt_audio_stop(bt_host_audio *audio) {
    if (!audio) return;
    InterlockedExchange(&audio->stop_flag, 1);
    if (audio->thread) {
        WaitForSingleObject(audio->thread, 1500);
        CloseHandle(audio->thread);
    }
    if (audio->hwo) {
        waveOutReset(audio->hwo);
        waveOutClose(audio->hwo);
    }
    free(audio->pcm_copy);
    free(audio);
}

void bt_audio_set_volume(unsigned level) {
    if (level > 15u) level = 15u;
    InterlockedExchange(&g_vol_level, (LONG)level);
}

void bt_audio_set_muted(int muted) {
    InterlockedExchange(&g_muted, muted ? 1 : 0);
}

void bt_audio_set_stereo(int on) {
    InterlockedExchange(&g_stereo, on ? 1 : 0);
}

/* ---- Persistent WinMM backend reusing bt_sfx_mixer ---- */

enum {
    SFX_NBUFS = 4,
    SFX_BUF_FRAMES = 1024
};

enum {
    SFX_STATE_UNINIT = 0,
    SFX_STATE_INITING = 1,
    SFX_STATE_READY = 2,
    SFX_STATE_DEAD = 3
};

static CRITICAL_SECTION g_sfx_cs;
static HWAVEOUT g_sfx_hwo = NULL;
static HANDLE g_sfx_thread = NULL;
static volatile LONG g_sfx_stop = 0;
static volatile LONG g_sfx_state = SFX_STATE_UNINIT;
static volatile LONG g_sfx_play_users = 0;
static bt_sfx_mixer *g_sfx = NULL;

static void sfx_mix_frames(int16_t *dst, unsigned nframes) {
    LONG vol = g_vol_level;
    if (vol < 0) vol = 0;
    if (vol > 15) vol = 15;
    const int muted = (g_muted != 0);
    const int stereo_on = (g_stereo != 0);

    EnterCriticalSection(&g_sfx_cs);
    bt_sfx_mixer_render(g_sfx, dst, nframes, (unsigned)vol, muted, stereo_on);
    LeaveCriticalSection(&g_sfx_cs);
}

static DWORD WINAPI sfx_mixer_thread_proc(LPVOID arg) {
    (void)arg;
    enum { BUF_BYTES = SFX_BUF_FRAMES * 4 };
    int16_t *bufs[SFX_NBUFS];
    WAVEHDR hdrs[SFX_NBUFS];
    memset(hdrs, 0, sizeof(hdrs));

    for (int i = 0; i < SFX_NBUFS; ++i) {
        bufs[i] = (int16_t *)calloc(1u, (size_t)BUF_BYTES);
        if (!bufs[i]) {
            for (int j = 0; j < i; ++j) {
                waveOutUnprepareHeader(g_sfx_hwo, &hdrs[j], sizeof(WAVEHDR));
                free(bufs[j]);
            }
            return 1;
        }
        hdrs[i].lpData = (LPSTR)bufs[i];
        hdrs[i].dwBufferLength = (DWORD)BUF_BYTES;
        waveOutPrepareHeader(g_sfx_hwo, &hdrs[i], sizeof(WAVEHDR));
    }

    while (!g_sfx_stop) {
        int queued_any = 0;
        for (int i = 0; i < SFX_NBUFS && !g_sfx_stop; ++i) {
            if ((hdrs[i].dwFlags & WHDR_INQUEUE) != 0) continue;
            sfx_mix_frames(bufs[i], (unsigned)SFX_BUF_FRAMES);
            waveOutWrite(g_sfx_hwo, &hdrs[i], sizeof(WAVEHDR));
            queued_any = 1;
        }
        Sleep(queued_any ? 5 : 10);
    }

    waveOutReset(g_sfx_hwo);
    for (int i = 0; i < SFX_NBUFS; ++i) {
        waveOutUnprepareHeader(g_sfx_hwo, &hdrs[i], sizeof(WAVEHDR));
        free(bufs[i]);
    }
    return 0;
}

static int sfx_lazy_init(void) {
    LONG prev = InterlockedCompareExchange(&g_sfx_state, SFX_STATE_INITING, SFX_STATE_UNINIT);
    if (prev == SFX_STATE_READY) return 1;
    if (prev == SFX_STATE_DEAD) return 0;
    if (prev == SFX_STATE_INITING) {
        for (;;) {
            const LONG st = InterlockedCompareExchange(&g_sfx_state, SFX_STATE_READY, SFX_STATE_READY);
            if (st == SFX_STATE_READY) return 1;
            if (st == SFX_STATE_DEAD || st == SFX_STATE_UNINIT) return 0;
            Sleep(1);
        }
    }

    /* We own initialization. */
    g_sfx = bt_sfx_mixer_create();
    if (!g_sfx) {
        InterlockedExchange(&g_sfx_state, SFX_STATE_UNINIT);
        return 0;
    }
    InterlockedExchange(&g_sfx_stop, 0);
    InitializeCriticalSection(&g_sfx_cs);

    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = SFX_OUT_RATE;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = SFX_OUT_RATE * 4;

    if (waveOutOpen(&g_sfx_hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        DeleteCriticalSection(&g_sfx_cs);
        bt_sfx_mixer_destroy(g_sfx);
        g_sfx = NULL;
        g_sfx_hwo = NULL;
        InterlockedExchange(&g_sfx_state, SFX_STATE_UNINIT);
        return 0;
    }

    g_sfx_thread = CreateThread(NULL, 0, sfx_mixer_thread_proc, NULL, 0, NULL);
    if (!g_sfx_thread) {
        waveOutClose(g_sfx_hwo);
        g_sfx_hwo = NULL;
        DeleteCriticalSection(&g_sfx_cs);
        bt_sfx_mixer_destroy(g_sfx);
        g_sfx = NULL;
        InterlockedExchange(&g_sfx_state, SFX_STATE_UNINIT);
        return 0;
    }

    InterlockedExchange(&g_sfx_state, SFX_STATE_READY);
    return 1;
}

int bt_audio_play_pcm8(const int8_t *pcm, size_t length, unsigned rate) {
    if (!pcm || length == 0u || g_muted) return 0;

    if (!sfx_lazy_init()) return -1;

    /* Hold a user ref so shutdown cannot DeleteCriticalSection under us. */
    InterlockedIncrement(&g_sfx_play_users);
    if (InterlockedCompareExchange(&g_sfx_state, SFX_STATE_READY, SFX_STATE_READY) != SFX_STATE_READY) {
        InterlockedDecrement(&g_sfx_play_users);
        return -1;
    }

    EnterCriticalSection(&g_sfx_cs);
    const int rc = bt_sfx_mixer_play_pcm8(g_sfx, pcm, length, rate);
    LeaveCriticalSection(&g_sfx_cs);
    InterlockedDecrement(&g_sfx_play_users);
    return rc;
}

void bt_audio_clear_sfx(void) {
    if (InterlockedCompareExchange(&g_sfx_state, SFX_STATE_READY, SFX_STATE_READY) != SFX_STATE_READY) {
        return;
    }
    InterlockedIncrement(&g_sfx_play_users);
    if (InterlockedCompareExchange(&g_sfx_state, SFX_STATE_READY, SFX_STATE_READY) == SFX_STATE_READY) {
        EnterCriticalSection(&g_sfx_cs);
        bt_sfx_mixer_clear(g_sfx);
        LeaveCriticalSection(&g_sfx_cs);
    }
    InterlockedDecrement(&g_sfx_play_users);
}

void bt_audio_shutdown_sfx(void) {
    LONG st = InterlockedCompareExchange(&g_sfx_state, SFX_STATE_DEAD, SFX_STATE_READY);
    if (st != SFX_STATE_READY) {
        /* Wait out a concurrent lazy-init, then try once more. */
        if (st == SFX_STATE_INITING) {
            while (InterlockedCompareExchange(&g_sfx_state, SFX_STATE_UNINIT, SFX_STATE_UNINIT) ==
                   SFX_STATE_INITING) {
                Sleep(1);
            }
            st = InterlockedCompareExchange(&g_sfx_state, SFX_STATE_DEAD, SFX_STATE_READY);
            if (st != SFX_STATE_READY) return;
        } else {
            return;
        }
    }

    InterlockedExchange(&g_sfx_stop, 1);
    if (g_sfx_thread) {
        WaitForSingleObject(g_sfx_thread, 3000);
        CloseHandle(g_sfx_thread);
        g_sfx_thread = NULL;
    }
    if (g_sfx_hwo) {
        waveOutReset(g_sfx_hwo);
        waveOutClose(g_sfx_hwo);
        g_sfx_hwo = NULL;
    }

    while (InterlockedCompareExchange(&g_sfx_play_users, 0, 0) != 0) {
        Sleep(1);
    }

    EnterCriticalSection(&g_sfx_cs);
    bt_sfx_mixer_destroy(g_sfx);
    g_sfx = NULL;
    LeaveCriticalSection(&g_sfx_cs);
    DeleteCriticalSection(&g_sfx_cs);

    InterlockedExchange(&g_sfx_state, SFX_STATE_UNINIT);
}

#else
bt_host_audio *bt_audio_start_cdda(cdimage *cd, int track) { (void)cd; (void)track; return NULL; }
bt_host_audio *bt_audio_start_pcm16(const int16_t *p, size_t s, unsigned r, unsigned c) {
    (void)p; (void)s; (void)r; (void)c; return NULL;
}
void bt_audio_stop(bt_host_audio *audio) { (void)audio; }
void bt_audio_set_volume(unsigned level) { (void)level; }
void bt_audio_set_muted(int muted) { (void)muted; }
void bt_audio_set_stereo(int on) { (void)on; }
int  bt_audio_play_pcm8(const int8_t *p, size_t l, unsigned r) { (void)p; (void)l; (void)r; return 0; }
void bt_audio_clear_sfx(void) {}
void bt_audio_shutdown_sfx(void) {}
#endif
