#pragma once
/* Bliep's face: an A8 image recoloured with the mood colour, with fades, blinks and transforms. */

#include <stdbool.h>
#include <stdint.h>

#include "faces.h"
#include "lvgl.h"

typedef struct face face_t;

/* Sizes with generated images (tools/gen_faces.py); any other size falls back to the smallest. */
#define FACE_SIZE_BORED 270
#define FACE_SIZE_REST 150
#define FACE_SIZE_ALERT 116
#define FACE_SIZE_TILE 104
#define FACE_SIZE_USAGE 60
#define FACE_SIZE_TINY 30

face_t *face_create(lv_obj_t *parent, int size);
lv_obj_t *face_obj(face_t *face);
/* Deletes the face objects and frees the face. */
void face_destroy(face_t *face);
void face_set(face_t *face, face_id_t mood, uint32_t color);
void face_blink(face_t *face);
/* dx/dy in px, rotation in 0.1 degree, scale 256 = 100 %. Animated with a springy easing. */
void face_move(face_t *face, int dx, int dy, int rotation, int scale);
/* Straight away, without animation, around the centre (256 = 100 %): for the caller's own animation. */
void face_zoom(face_t *face, int scale);
face_id_t face_id_from_name(const char *name);
#define FACE_ACC_SLOTS 2 /* accessories worn at once, drawn in slot order (e.g. a sombrero and a moustache) */
/* An accessory over the face in its own colour ("cap", "crown", ... as in ACC_NAMES) in slot 0..FACE_ACC_SLOTS-1;
 * NULL or "" takes it off. */
void face_wear(face_t *face, int slot, const char *accessory, uint32_t color);
