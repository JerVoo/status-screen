#include "termi.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define FLICKER_MS 70 /* half of a mood change: the face fades out, then the new one in */
#define BLINK_MS 140
#define MOVE_MS 350
#define FACE_COLOR 0xC6F432
#define DROP_COLOR 0x7CC4FF

struct termi {
    lv_obj_t *box;
    int size;
    lv_obj_t *body;
    lv_obj_t *screen; /* the face and the sweat drop, which fade together */
    lv_obj_t *face;
    lv_obj_t *drop;
    const termi_image_t *const *faces;
    lv_timer_t *blink_timer;
    termi_mood_t mood;
    termi_mood_t shown;
    bool flickering;
};

static const char *const NAMES[TERMI_COUNT] = TERMI_MOOD_NAMES;

typedef struct {
    int size;
    const termi_image_t *body;
    const termi_image_t *const *faces;
    const termi_image_t *drop;
} termi_variant_t;

static const termi_variant_t VARIANTS[] = {
    {270, &termi_body_270, termi_faces_270, &termi_drop_270},
    {212, &termi_body_212, termi_faces_212, &termi_drop_212},
    {150, &termi_body_150, termi_faces_150, &termi_drop_150},
    {145, &termi_body_145, termi_faces_145, &termi_drop_145},
    {116, &termi_body_116, termi_faces_116, &termi_drop_116},
    {103, &termi_body_103, termi_faces_103, &termi_drop_103},
    {67, &termi_body_67, termi_faces_67, &termi_drop_67},
};
#define VARIANT_COUNT (sizeof(VARIANTS) / sizeof(VARIANTS[0]))

termi_mood_t termi_mood_from_name(const char *name)
{
    for (int i = 0; name != NULL && i < TERMI_COUNT; i++) {
        if (strcmp(NAMES[i], name) == 0) {
            return (termi_mood_t)i;
        }
    }
    return TERMI_IDLE;
}

/* The images are cropped to their pixels: put one back where it sits in the size x size square, turning around the
 * square's centre. */
static void set_image(lv_obj_t *img, const termi_image_t *image, int size)
{
    lv_image_set_src(img, &image->dsc); /* also sizes the object to the image */
    lv_image_set_pivot(img, size / 2 - image->x, size / 2 - image->y);
    lv_obj_set_pos(img, image->x, image->y);
}

static lv_obj_t *make_image(lv_obj_t *parent, const termi_image_t *image, int size, uint32_t color)
{
    lv_obj_t *img = lv_image_create(parent);
    lv_obj_set_clickable(img, false);
    if (color != 0) { /* the masks take their colour from the recolour */
        lv_obj_set_style_image_recolor(img, lv_color_hex(color), 0);
        lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
    }
    set_image(img, image, size);
    return img;
}

static void show(termi_t *termi, termi_mood_t mood)
{
    termi->shown = mood;
    set_image(termi->face, termi->faces[mood], termi->size);
    lv_obj_set_hidden(termi->drop, mood != TERMI_SWEAT);
}

termi_t *termi_create(lv_obj_t *parent, int size)
{
    termi_t *termi = calloc(1, sizeof(termi_t));
    if (termi == NULL) {
        LV_LOG_ERROR("no memory for Termi");
        abort(); /* a few dozen bytes while a view is built: out of heap is a bug, not a state to draw */
    }
    const termi_variant_t *pick = &VARIANTS[VARIANT_COUNT - 1];
    for (size_t i = 0; i < VARIANT_COUNT; i++) {
        if (VARIANTS[i].size == size) {
            pick = &VARIANTS[i];
        }
    }
    termi->size = pick->size;
    termi->faces = pick->faces;
    termi->box = lv_obj_create(parent);
    lv_obj_remove_style_all(termi->box);
    lv_obj_set_size(termi->box, termi->size, termi->size);
    lv_obj_set_clickable(termi->box, false);
    lv_obj_set_scrollable(termi->box, false);
    lv_obj_set_overflow_visible(termi->box, true); /* the sticker edge and shadow reach outside the square */
    termi->body = make_image(termi->box, pick->body, termi->size, 0);
    termi->screen = lv_obj_create(termi->box);
    lv_obj_remove_style_all(termi->screen);
    lv_obj_set_size(termi->screen, termi->size, termi->size);
    lv_obj_set_clickable(termi->screen, false);
    lv_obj_set_scrollable(termi->screen, false);
    lv_obj_set_overflow_visible(termi->screen, true);
    termi->face = make_image(termi->screen, pick->faces[TERMI_IDLE], termi->size, FACE_COLOR);
    termi->drop = make_image(termi->screen, pick->drop, termi->size, DROP_COLOR);
    termi->mood = TERMI_IDLE;
    show(termi, TERMI_IDLE);
    return termi;
}

lv_obj_t *termi_obj(termi_t *termi)
{
    return termi->box;
}

static void opa_cb(void *obj, int32_t value)
{
    lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)value, 0);
}

static void flicker(termi_t *termi, int32_t from, int32_t to, lv_anim_completed_cb_t done)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, termi->screen);
    lv_anim_set_user_data(&anim, termi);
    lv_anim_set_exec_cb(&anim, opa_cb);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, FLICKER_MS);
    lv_anim_set_completed_cb(&anim, done);
    lv_anim_start(&anim);
}

static void flicker_in_done(lv_anim_t *anim)
{
    termi_t *termi = lv_anim_get_user_data(anim);
    termi->flickering = false;
    if (termi->shown != termi->mood) {
        show(termi, termi->mood);
    }
}

static void flicker_out_done(lv_anim_t *anim)
{
    termi_t *termi = lv_anim_get_user_data(anim);
    show(termi, termi->mood);
    flicker(termi, LV_OPA_TRANSP, LV_OPA_COVER, flicker_in_done);
}

void termi_set(termi_t *termi, termi_mood_t mood)
{
    if (mood == termi->mood) {
        return;
    }
    termi->mood = mood;
    if (termi->flickering) {
        return; /* the running flicker picks the mood up at its end */
    }
    if (lv_obj_is_hidden(termi->box)) {
        show(termi, mood);
        return;
    }
    termi->flickering = true;
    flicker(termi, LV_OPA_COVER, LV_OPA_TRANSP, flicker_out_done);
}

static bool eyes_open(termi_mood_t mood)
{
    return mood != TERMI_HAPPY && mood != TERMI_PARTY && mood != TERMI_FAILED && mood != TERMI_SLEEP
        && mood != TERMI_BLINK && mood != TERMI_YAWN && mood != TERMI_WHISTLE;
}

static void unblink(lv_timer_t *timer)
{
    termi_t *termi = lv_timer_get_user_data(timer);
    termi->blink_timer = NULL;
    if (termi->shown == TERMI_BLINK) {
        show(termi, termi->mood);
    }
}

void termi_blink(termi_t *termi)
{
    if (termi->flickering || termi->blink_timer != NULL || !eyes_open(termi->shown)) {
        return;
    }
    show(termi, TERMI_BLINK);
    termi->blink_timer = lv_timer_create(unblink, BLINK_MS, termi);
    lv_timer_set_repeat_count(termi->blink_timer, 1);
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

#define LAYERS 3

/* He turns and grows as a whole: every layer turns around the same centre. */
static void layers(termi_t *termi, lv_obj_t *out[LAYERS])
{
    out[0] = termi->body;
    out[1] = termi->face;
    out[2] = termi->drop;
}

void termi_move(termi_t *termi, int dx, int dy, int rotation, int scale)
{
    animate(termi->box, translate_x_cb, lv_obj_get_style_translate_x(termi->box, 0), dx);
    animate(termi->box, translate_y_cb, lv_obj_get_style_translate_y(termi->box, 0), dy);
    lv_obj_t *layer[LAYERS];
    layers(termi, layer);
    for (int i = 0; i < LAYERS; i++) {
        animate(layer[i], rotation_cb, lv_image_get_rotation(layer[i]), rotation);
        animate(layer[i], scale_cb, (int32_t)lv_image_get_scale(layer[i]), scale);
    }
}

void termi_zoom(termi_t *termi, int scale)
{
    lv_obj_t *layer[LAYERS];
    layers(termi, layer);
    for (int i = 0; i < LAYERS; i++) {
        lv_image_set_scale(layer[i], (uint32_t)(scale < 1 ? 1 : scale));
    }
}

void termi_destroy(termi_t *termi)
{
    if (termi == NULL) {
        return;
    }
    if (termi->blink_timer != NULL) {
        lv_timer_delete(termi->blink_timer);
    }
    lv_obj_delete(termi->box); /* also stops the animations on it and its images */
    free(termi);
}
