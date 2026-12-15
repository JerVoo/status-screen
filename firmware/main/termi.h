#pragma once
/* Termi, the mascot: his body as one image with his face on its screen (a lime mask per mood) on top, so the face
 * can blink and change without redrawing the body. Moves, turns and scales as a whole. */

#include <stdint.h>

#include "lvgl.h"
#include "termi_images.h"

typedef struct termi termi_t;

/* Sizes with generated images (tools/gen_termi.py, as in the screen designs); any other size falls back
 * to the smallest. The sticker edge and shadow reach a little outside the size x size square. */
#define TERMI_SIZE_BORED 270
#define TERMI_SIZE_FAILED 212
#define TERMI_SIZE_REST 150
#define TERMI_SIZE_DONE 145
#define TERMI_SIZE_OVERVIEW 116
#define TERMI_SIZE_ALERT 103
#define TERMI_SIZE_USAGE 67

termi_t *termi_create(lv_obj_t *parent, int size);
/* The size x size box to place him by. */
lv_obj_t *termi_obj(termi_t *termi);
/* Deletes his objects and frees him. */
void termi_destroy(termi_t *termi);
/* A new mood: his screen flickers over to the new face. */
void termi_set(termi_t *termi, termi_mood_t mood);
void termi_blink(termi_t *termi);
/* dx/dy in px, rotation in 0.1 degree, scale 256 = 100 %, around his centre. Animated with a springy easing. */
void termi_move(termi_t *termi, int dx, int dy, int rotation, int scale);
/* Straight away, without animation, around his centre (256 = 100 %): for the caller's own animation. */
void termi_zoom(termi_t *termi, int scale);
/* "idle", "look_left", ... as the bridge sends them; unknown names are idle. */
termi_mood_t termi_mood_from_name(const char *name);
