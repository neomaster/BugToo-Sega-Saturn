#ifndef BT_HOST_AUDIO_H
#define BT_HOST_AUDIO_H

#include "core/cdimage.h"
#include <stddef.h>
#include <stdint.h>

typedef struct bt_host_audio bt_host_audio;

bt_host_audio *bt_audio_start_cdda(cdimage *cd, int track);
bt_host_audio *bt_audio_start_pcm16(const int16_t *pcm, size_t samples, unsigned rate, unsigned channels);
void bt_audio_stop(bt_host_audio *audio);
void bt_audio_set_volume(unsigned level);
void bt_audio_set_muted(int muted);
void bt_audio_set_stereo(int on);
int  bt_audio_play_pcm8(const int8_t *pcm, size_t length, unsigned rate);
void bt_audio_clear_sfx(void);
void bt_audio_shutdown_sfx(void);

/* Pure SCSP-style 8-voice PCM8 mixer core (no device / no threads). */
typedef struct bt_sfx_mixer bt_sfx_mixer;
bt_sfx_mixer *bt_sfx_mixer_create(void);
void          bt_sfx_mixer_destroy(bt_sfx_mixer *m);
void          bt_sfx_mixer_clear(bt_sfx_mixer *m);
int           bt_sfx_mixer_play_pcm8(bt_sfx_mixer *m, const int8_t *pcm, size_t length, unsigned rate);
void          bt_sfx_mixer_render(bt_sfx_mixer *m, int16_t *dst_stereo, unsigned nframes,
                                  unsigned vol_0_15, int muted, int stereo_on);
int           bt_sfx_mixer_active_count(const bt_sfx_mixer *m);

#endif
