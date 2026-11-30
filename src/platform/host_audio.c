#include "host_audio.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

static volatile LONG g_muted = 0;
static volatile LONG g_stereo = 1;
static volatile LONG g_vol_level = 15;

static DWORD vol_word(void) {
    if (g_muted) return 0u;
    LONG lvl = g_vol_level;
    if (lvl < 0) lvl = 0;
    if (lvl > 15) lvl = 15;
    DWORD w = (DWORD)((lvl * 0xFFFF) / 15);
    return w | (w << 16);
}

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
        waveOutSetVolume(a->hwo, vol_word());
        int queued_any = 0;
        for (int i = 0; i < NBUFS && !a->stop_flag; ++i) {
            if ((hdrs[i].dwFlags & WHDR_INQUEUE) != 0) continue;
            for (int s = 0; s < SECS_PER_BUF; ++s) {
                if (cur >= total_frames) cur = 0;
                if (cd_read_audio(a->cd, a->track, cur, bufs[i] + (size_t)s * CD_RAW_SECTOR) != 0) {
                    memset(bufs[i] + (size_t)s * CD_RAW_SECTOR, 0, CD_RAW_SECTOR);
                }
                cur++;
            }
            if (!g_stereo) {
                int16_t *samples = (int16_t *)(void *)bufs[i];
                size_t nframes = BUF_BYTES / 4u;
                for (size_t f = 0; f < nframes; ++f) {
                    int16_t m = (int16_t)(((int)samples[f * 2u] + (int)samples[f * 2u + 1u]) / 2);
                    samples[f * 2u] = m;
                    samples[f * 2u + 1u] = m;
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
    WAVEHDR hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.lpData = (LPSTR)a->pcm_copy;
    hdr.dwBufferLength = (DWORD)(a->pcm_samples * sizeof(int16_t));
    waveOutPrepareHeader(a->hwo, &hdr, sizeof(WAVEHDR));
    waveOutSetVolume(a->hwo, vol_word());
    waveOutWrite(a->hwo, &hdr, sizeof(WAVEHDR));
    while (!a->stop_flag && (hdr.dwFlags & WHDR_DONE) == 0) {
        waveOutSetVolume(a->hwo, vol_word());
        Sleep(15);
    }
    waveOutReset(a->hwo);
    waveOutUnprepareHeader(a->hwo, &hdr, sizeof(WAVEHDR));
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

typedef struct {
    int16_t *pcm;
    size_t samples;
    unsigned rate;
} sfx_job;

static DWORD WINAPI sfx_thread_proc(LPVOID arg) {
    sfx_job *job = (sfx_job *)arg;
    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 1;
    wf.nSamplesPerSec = job->rate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2;
    wf.nAvgBytesPerSec = job->rate * 2u;

    HWAVEOUT hwo = NULL;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
        WAVEHDR hdr;
        memset(&hdr, 0, sizeof(hdr));
        hdr.lpData = (LPSTR)job->pcm;
        hdr.dwBufferLength = (DWORD)(job->samples * sizeof(int16_t));
        waveOutPrepareHeader(hwo, &hdr, sizeof(hdr));
        waveOutSetVolume(hwo, vol_word());
        waveOutWrite(hwo, &hdr, sizeof(hdr));
        DWORD ms = (DWORD)((job->samples * 1000u) / (job->rate ? job->rate : 11025u)) + 40u;
        if (ms > 1500u) ms = 1500u;
        Sleep(ms);
        waveOutReset(hwo);
        waveOutUnprepareHeader(hwo, &hdr, sizeof(hdr));
        waveOutClose(hwo);
    }
    free(job->pcm);
    free(job);
    return 0;
}

int bt_audio_play_pcm8(const int8_t *pcm, size_t length, unsigned rate) {
    if (!pcm || length == 0 || g_muted) return 0;
    if (length > 16384u) length = 16384u;
    sfx_job *job = (sfx_job *)malloc(sizeof(sfx_job));
    if (!job) return -1;
    job->pcm = (int16_t *)malloc(length * sizeof(int16_t));
    if (!job->pcm) { free(job); return -1; }
    for (size_t i = 0; i < length; ++i) {
        job->pcm[i] = (int16_t)((int)pcm[i] * 180);
    }
    job->samples = length;
    job->rate = rate ? rate : 11025u;
    HANDLE h = CreateThread(NULL, 0, sfx_thread_proc, job, 0, NULL);
    if (!h) { free(job->pcm); free(job); return -1; }
    CloseHandle(h);
    return 0;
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
#endif
