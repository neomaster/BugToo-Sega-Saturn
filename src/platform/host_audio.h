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
void bt_audio_shutdown_sfx(void);

#endif
