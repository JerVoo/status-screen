#include "face.h"

#include <stdlib.h>
#include <string.h>

#define FADE_MS 70
#define BLINK_MS 140
#define MOVE_MS 350
#define DROP_COLOR 0x7CC4FF
#define GLOW_OPA 190 /* neon glow behind the face, in the face colour */

struct face {
    lv_obj_t *box;
    int size;
    lv_obj_t *glow;
    lv_obj_t *img;
    lv_obj_t *drop;
    lv_obj_t *acc[FACE_ACC_SLOTS];
    lv_obj_t *acc_glow[FACE_ACC_SLOTS];
    const face_image_t *const *images;
    const face_image_t *const *accs;
    const lv_image_dsc_t *const *acc_glows;
    acc_id_t worn[FACE_ACC_SLOTS];
    uint32_t acc_color[FACE_ACC_SLOTS];
    const lv_image_dsc_t *const *glows;
    const face_image_t *drop_image;
    lv_timer_t *blink_timer;
    face_id_t mood;
    face_id_t shown;
    uint32_t color;
    bool fading;
};

static const char *const NAMES[FACE_COUNT] = FACE_NAMES;
static const char *const ACCESSORIES[ACC_COUNT] = ACC_NAMES;

face_id_t face_id_from_name(const char *name)
{
    for (int i = 0; i < FACE_COUNT; i++) {
        if (strcmp(NAMES[i], name) == 0) {
            return (face_id_t)i;
        }
    }
    return FACE_IDLE;
}

/* Faces are stored cropped to their pixels: put one back where it sat in the full square, turning around the
 * square's centre. */
static void set_image(lv_obj_t *img, const face_image_t *image, int size)
{
    lv_image_set_src(img, &image->dsc); /* also sizes the object to the image */
    lv_image_set_pivot(img, size / 2 - image->x, size / 2 - image->y);
    lv_obj_set_pos(img, image->x, image->y);
}

static void show(face_t *face, face_id_t id)
{
    face->shown = id;
    set_image(face->img, face->images[id], face->size);
    lv_obj_set_style_image_recolor(face->img, lv_color_hex(face->color), 0);
    lv_image_set_src(face->glow, face->glows[id]);
    lv_obj_set_style_image_recolor(face->glow, lv_color_hex(face->color), 0);
    if (id == FACE_SWEAT) {
        lv_obj_set_hidden(face->drop, false);
        return;
    }
    lv_obj_set_hidden(face->drop, true);
}

static lv_obj_t *make_image(lv_obj_t *parent)
{
    lv_obj_t *img = lv_image_create(parent);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
    lv_obj_set_clickable(img, false);
    return img;
}

/* The glow is stored small: stretched to the face size it is a soft halo behind the pixels. */
static lv_obj_t *make_glow(lv_obj_t *parent, int size)
{
    lv_obj_t *glow = make_image(parent);
    lv_obj_set_size(glow, size, size);
    lv_obj_center(glow);
    lv_image_set_inner_align(glow, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_set_style_image_opa(glow, GLOW_OPA, 0);
    return glow;
}

typedef struct {
    int size;
    const face_image_t *const *images;
    const lv_image_dsc_t *const *glows;
    const face_image_t *drop;
    const face_image_t *const *accs;
    const lv_image_dsc_t *const *acc_glows;
} face_variant_t;

static const face_variant_t VARIANTS[] = {
    {FACE_SIZE_BORED, face_images_270, face_glows_270, &face_drop_270, acc_images_270, acc_glows_270},
    {FACE_SIZE_REST, face_images_150, face_glows_150, &face_drop_150, acc_images_150, acc_glows_150},
    {FACE_SIZE_ALERT, face_images_116, face_glows_116, &face_drop_116, acc_images_116, acc_glows_116},
    {FACE_SIZE_TILE, face_images_104, face_glows_104, &face_drop_104, acc_images_104, acc_glows_104},
    {FACE_SIZE_USAGE, face_images_60, face_glows_60, &face_drop_60, acc_images_60, acc_glows_60},
};

static void face_variant(face_t *face, int size)
{
    const face_variant_t *pick = &VARIANTS[sizeof(VARIANTS) / sizeof(VARIANTS[0]) - 1];
    for (size_t i = 0; i < sizeof(VARIANTS) / sizeof(VARIANTS[0]); i++) {
        if (VARIANTS[i].size == size) {
            pick = &VARIANTS[i];
        }
    }
    face->images = pick->images;
    face->glows = pick->glows;
    face->drop_image = pick->drop;
    face->accs = pick->accs;
    face->acc_glows = pick->acc_glows;
}

face_t *face_create(lv_obj_t *parent, int size)
{
    face_t *face = calloc(1, sizeof(face_t));
    if (face == NULL) {
        LV_LOG_ERROR("no memory for a face");
        abort(); /* a few hundred bytes while a view is built: out of heap is a bug, not a state to draw */
    }
    face_variant(face, size);
    face->size = size;
    face->box = lv_obj_create(parent);
    lv_obj_remove_style_all(face->box);
    lv_obj_set_size(face->box, size, size);
    lv_obj_set_clickable(face->box, false);
    lv_obj_set_scrollable(face->box, false);
    face->glow = make_glow(face->box, size);
    for (int slot = 0; slot < FACE_ACC_SLOTS; slot++) { /* the accessories glow in their own colour, like the face */
        face->acc_glow[slot] = make_glow(face->box, size);
        lv_obj_set_hidden(face->acc_glow[slot], true);
    }
    face->img = make_image(face->box);
    face->drop = make_image(face->box);
    set_image(face->drop, face->drop_image, size);
    lv_obj_set_style_image_recolor(face->drop, lv_color_hex(DROP_COLOR), 0);
    for (int slot = 0; slot < FACE_ACC_SLOTS; slot++) {
        face->acc[slot] = make_image(face->box);
        lv_obj_set_hidden(face->acc[slot], true);
        face->worn[slot] = ACC_NONE;
    }
    face->color = 0xE6E6E6;
    face->mood = FACE_IDLE;
    show(face, FACE_IDLE);
    return face;
}

void face_wear(face_t *face, int slot, const char *accessory, uint32_t color)
{
    if (slot < 0 || slot >= FACE_ACC_SLOTS) {
        return;
    }
    acc_id_t id = ACC_NONE;
    for (int i = 0; accessory != NULL && i < ACC_COUNT; i++) {
        if (strcmp(ACCESSORIES[i], accessory) == 0) {
            id = (acc_id_t)i;
        }
    }
    if (id == face->worn[slot] && color == face->acc_color[slot]) {
        return;
    }
    face->worn[slot] = id;
    face->acc_color[slot] = color;
    lv_obj_set_hidden(face->acc[slot], id == ACC_NONE);
    lv_obj_set_hidden(face->acc_glow[slot], id == ACC_NONE);
    if (id == ACC_NONE) {
        return;
    }
    set_image(face->acc[slot], face->accs[id], face->size);
    lv_obj_set_style_image_recolor(face->acc[slot], lv_color_hex(color), 0);
    lv_image_set_src(face->acc_glow[slot], face->acc_glows[id]);
    lv_obj_set_style_image_recolor(face->acc_glow[slot], lv_color_hex(color), 0);
}

lv_obj_t *face_obj(face_t *face)
{
    return face->box;
}

static void opa_cb(void *obj, int32_t value)
{
    lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)value, 0);
}

static void fade(face_t *face, int32_t from, int32_t to, lv_anim_completed_cb_t done)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, face->box);
    lv_anim_set_user_data(&anim, face);
    lv_anim_set_exec_cb(&anim, opa_cb);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, FADE_MS);
    lv_anim_set_completed_cb(&anim, done);
    lv_anim_start(&anim);
}

static void fade_in_done(lv_anim_t *anim)
{
    face_t *face = lv_anim_get_user_data(anim);
    face->fading = false;
    if (face->shown != face->mood) {
        show(face, face->mood);
    }
}

static void fade_out_done(lv_anim_t *anim)
{
    face_t *face = lv_anim_get_user_data(anim);
    show(face, face->mood);
    fade(face, LV_OPA_TRANSP, LV_OPA_COVER, fade_in_done);
}

void face_set(face_t *face, face_id_t mood, uint32_t color)
{
    bool same_mood = mood == face->mood;
    bool same_color = color == face->color;
    face->mood = mood;
    face->color = color;
    if (same_mood && same_color) {
        return;
    }
    if (same_mood || lv_obj_is_hidden(face->box) || face->fading) {
        show(face, face->fading ? face->shown : mood);
        return;
    }
    face->fading = true;
    fade(face, LV_OPA_COVER, LV_OPA_TRANSP, fade_out_done);
}

static bool eyes_open(face_id_t id)
{
    return id != FACE_HAPPY && id != FACE_PARTY && id != FACE_FAILED && id != FACE_SLEEP && id != FACE_BLINK
        && id != FACE_YAWN && id != FACE_WINK;
}

static void unblink(lv_timer_t *timer)
{
    face_t *face = lv_timer_get_user_data(timer);
    face->blink_timer = NULL;
    if (face->shown == FACE_BLINK) {
        show(face, face->mood);
    }
}

void face_blink(face_t *face)
{
    if (face->fading || !eyes_open(face->shown)) {
        return;
    }
    if (face->blink_timer != NULL) {
        return;
    }
    show(face, FACE_BLINK);
    face->blink_timer = lv_timer_create(unblink, BLINK_MS, face);
    lv_timer_set_repeat_count(face->blink_timer, 1);
}

static void translate_x_cb(void *obj, int32_t value)
{
    lv_obj_set_style_translate_x((lv_obj_t *)obj, value, 0);
}

static void translate_y_cb(void *obj, int32_t value)
{
    lv_obj_set_style_translate_y((lv_obj_t *)obj, value, 0);
}

static void rotation_cb(void *obj, int32_t value)
{
    lv_image_set_rotation((lv_obj_t *)obj, value);
}

static void scale_cb(void *obj, int32_t value)
{
    lv_image_set_scale((lv_obj_t *)obj, (uint32_t)value);
}

static void animate(void *var, lv_anim_exec_xcb_t cb, int32_t from, int32_t to)
{
    if (from == to) {
        return;
    }
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, var);
    lv_anim_set_exec_cb(&anim, cb);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, MOVE_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_overshoot);
    lv_anim_start(&anim);
}

void face_move(face_t *face, int dx, int dy, int rotation, int scale)
{
    animate(face->box, translate_x_cb, lv_obj_get_style_translate_x(face->box, 0), dx);
    animate(face->box, translate_y_cb, lv_obj_get_style_translate_y(face->box, 0), dy);
    animate(face->img, rotation_cb, lv_image_get_rotation(face->img), rotation);
    animate(face->img, scale_cb, (int32_t)lv_image_get_scale(face->img), scale);
    for (int slot = 0; slot < FACE_ACC_SLOTS; slot++) { /* the accessories stay on */
        animate(face->acc[slot], rotation_cb, lv_image_get_rotation(face->acc[slot]), rotation);
        animate(face->acc[slot], scale_cb, (int32_t)lv_image_get_scale(face->acc[slot]), scale);
    }
}

static void zoom_glow(lv_obj_t *glow, int size)
{
    lv_obj_set_size(glow, size, size); /* stretched to its size: a scale would be undone */
    lv_obj_center(glow);
}

void face_zoom(face_t *face, int scale)
{
    scale = scale < 1 ? 1 : scale;
    int size = face->size * scale / 256;
    lv_image_set_scale(face->img, (uint32_t)scale);
    lv_image_set_scale(face->drop, (uint32_t)scale);
    zoom_glow(face->glow, size);
    for (int slot = 0; slot < FACE_ACC_SLOTS; slot++) {
        lv_image_set_scale(face->acc[slot], (uint32_t)scale);
        zoom_glow(face->acc_glow[slot], size);
    }
}

void face_destroy(face_t *face)
{
    if (face == NULL) {
        return;
    }
    if (face->blink_timer != NULL) {
        lv_timer_delete(face->blink_timer);
    }
    lv_obj_delete(face->box); /* also stops the animations on it */
    free(face);
}
