#pragma once
/* Sounds through the ES8311 codec and the speaker; the volume is kept across restarts. */

#include "ui.h"

#define AUDIO_VOLUME_MAX UI_VOLUME_STEPS /* 0 is silent */

void audio_init(void);
/* Plays in the background. Warnings queue up behind each other; a volume blip cuts off an earlier blip and is
 * skipped while a warning plays. Silent at volume 0. */
void audio_play(ui_sound_t sound);
int audio_volume(void);
/* Moves the volume up or down by steps (clamped), saves it and returns the new level. */
int audio_step_volume(int steps);
