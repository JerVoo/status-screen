#pragma once
/* Sounds through the ES8311 codec and the speaker; the volume is kept across restarts. */

#include "ui.h"

#define AUDIO_VOLUME_MAX 5 /* 0 is silent */

void audio_init(void);
/* Plays in the background; a newer sound cuts the one playing off. Silent at volume 0. */
void audio_play(ui_sound_t sound);
int audio_volume(void);
/* Moves the volume up or down by steps (clamped), saves it and returns the new level. */
int audio_step_volume(int steps);
