#include "frame.h"

#include <stdlib.h>
#include <string.h>

#include "cJSON.h"

#define COPY(dst, item) copy_str((dst), sizeof(dst), (item))

static void copy_str(char *dst, size_t size, const cJSON *item)
{
    const char *src = cJSON_IsString(item) ? item->valuestring : "";
    size_t len = strlcpy(dst, src, size);
    if (len < size) {
        return;
    }
    /* Truncated: do not leave half a UTF-8 character behind. */
    size_t end = size - 1;
    while (end > 0 && ((unsigned char)src[end] & 0xC0) == 0x80) {
        end--;
    }
    dst[end] = '\0';
}

static uint32_t parse_color(const cJSON *item)
{
    return cJSON_IsString(item) ? (uint32_t)strtoul(item->valuestring, NULL, 16) : 0xFFFFFF;
}

static int parse_int(const cJSON *item, int fallback)
{
    return cJSON_IsNumber(item) ? item->valueint : fallback;
}

static int clamp(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

static const cJSON *get(const cJSON *object, const char *key)
{
    return cJSON_GetObjectItemCaseSensitive(object, key);
}

static const cJSON *at(const cJSON *array, int index)
{
    return cJSON_GetArrayItem(array, index);
}

static int clamp_count(const cJSON *array, int max)
{
    int count = cJSON_GetArraySize(array);
    return count > max ? max : count;
}

/* [value, text, dot] */
static void parse_tile(const cJSON *tile, frame_tile_t *dst)
{
    COPY(dst->value, at(tile, 0));
    COPY(dst->text, at(tile, 1));
    dst->dot = parse_color(at(tile, 2));
}

static void parse_overview(const cJSON *ov, frame_t *out)
{
    COPY(out->overview.calm, get(ov, "cl"));
    parse_tile(get(ov, "c"), &out->overview.claude);
    parse_tile(get(ov, "m"), &out->overview.mrs);
    parse_tile(get(ov, "p"), &out->overview.pipes);
    COPY(out->overview.mood, get(ov, "mood"));
    out->overview.color = parse_color(get(ov, "col"));
    COPY(out->overview.title, get(ov, "ti"));
    COPY(out->overview.sub, get(ov, "su"));
}

static void parse_weather(const cJSON *wx, frame_t *out)
{
    out->weather.valid = cJSON_IsObject(wx);
    COPY(out->weather.icon, get(wx, "i"));
    COPY(out->weather.temp, get(wx, "t"));
    COPY(out->weather.precip, get(wx, "p"));
    COPY(out->weather.wind, get(wx, "w"));
    COPY(out->weather.range, get(wx, "r"));
    COPY(out->weather.text, get(wx, "d"));
    COPY(out->weather.lunch, get(wx, "l"));
}

/* {h: [[time, icon, temp, chance], ...], q: [rain, ...], n: note, s: sun} */
static void parse_weather_detail(const cJSON *wd, frame_t *out)
{
    const cJSON *hours = get(wd, "h");
    out->weather.hour_count = clamp_count(hours, FRAME_HOURS);
    for (int i = 0; i < out->weather.hour_count; i++) {
        const cJSON *hour = at(hours, i);
        frame_hour_t *h = &out->weather.hours[i];
        COPY(h->time, at(hour, 0));
        COPY(h->icon, at(hour, 1));
        COPY(h->temp, at(hour, 2));
        COPY(h->chance, at(hour, 3));
    }
    const cJSON *rain = get(wd, "q");
    out->weather.rain_count = clamp_count(rain, FRAME_RAIN);
    for (int i = 0; i < out->weather.rain_count; i++) {
        int value = parse_int(at(rain, i), 0);
        out->weather.rain[i] = (uint8_t)(value < 0 ? 0 : value > 255 ? 255 : value);
    }
    COPY(out->weather.note, get(wd, "n"));
    COPY(out->weather.sun, get(wd, "s"));
}

/* [pct, title, line] */
static void parse_limit(const cJSON *lm, frame_t *out)
{
    out->limit.pct = parse_int(at(lm, 0), 0);
    COPY(out->limit.title, at(lm, 1));
    COPY(out->limit.line, at(lm, 2));
}

/* [pct, reset text, high, elapsed %, projected %, pace text, pace colour] */
static void parse_bar(const cJSON *bar, frame_bar_t *dst)
{
    dst->pct = parse_int(at(bar, 0), -1);
    COPY(dst->reset, at(bar, 1));
    dst->high = parse_int(at(bar, 2), 0) != 0;
    dst->elapsed = clamp(parse_int(at(bar, 3), -1), -1, 100);
    dst->projected = clamp(parse_int(at(bar, 4), -1), -1, 199);
    COPY(dst->pace, at(bar, 5));
    dst->pace_color = parse_color(at(bar, 6));
}

static void parse_usage(const cJSON *us, frame_t *out)
{
    parse_bar(get(us, "a"), &out->usage.five);
    parse_bar(get(us, "b"), &out->usage.week);
    COPY(out->usage.msg, get(us, "m"));
    COPY(out->usage.mood, get(us, "mood"));
}

/* [name, running, model, model colour, tokens] */
static void parse_agent(const cJSON *agent, frame_agent_t *dst)
{
    COPY(dst->name, at(agent, 0));
    dst->running = parse_int(at(agent, 1), 0) != 0;
    COPY(dst->model, at(agent, 2));
    dst->model_color = parse_color(at(agent, 3));
    COPY(dst->tokens, at(agent, 4));
}

/* {h, f: [left, right], r: [[client, title, badge, badge colour, [subagent, ...], [done, total, step, eta],
 *                            [model, model colour, meta], waits for], ...]} */
static void parse_sessions(const cJSON *ss, frame_t *out)
{
    COPY(out->sessions.head, get(ss, "h"));
    const cJSON *foot = get(ss, "f");
    COPY(out->sessions.foot_left, at(foot, 0));
    COPY(out->sessions.foot_right, at(foot, 1));
    const cJSON *rows = get(ss, "r");
    out->sessions.count = clamp_count(rows, FRAME_SESSIONS);
    for (int i = 0; i < out->sessions.count; i++) {
        const cJSON *row = at(rows, i);
        frame_session_t *s = &out->sessions.items[i];
        COPY(s->client, at(row, 0));
        COPY(s->title, at(row, 1));
        COPY(s->badge, at(row, 2));
        s->badge_color = parse_color(at(row, 3));
        const cJSON *agents = at(row, 4);
        s->agent_count = clamp_count(agents, FRAME_AGENTS);
        for (int j = 0; j < s->agent_count; j++) {
            parse_agent(at(agents, j), &s->agents[j]);
        }
        const cJSON *task = at(row, 5);
        s->task_total = clamp(parse_int(at(task, 1), 0), 0, 999);
        s->task_done = clamp(parse_int(at(task, 0), 0), 0, s->task_total);
        COPY(s->task_step, at(task, 2));
        COPY(s->task_eta, at(task, 3));
        const cJSON *meta = at(row, 6);
        COPY(s->model, at(meta, 0));
        s->model_color = parse_color(at(meta, 1));
        COPY(s->meta, at(meta, 2));
        COPY(s->detail, at(row, 7));
    }
}

static void parse_list(const cJSON *block, frame_list_t *dst)
{
    COPY(dst->head, get(block, "h"));
    COPY(dst->foot, get(block, "f"));
    const cJSON *rows = get(block, "r");
    dst->count = clamp_count(rows, FRAME_LIST);
    for (int i = 0; i < dst->count; i++) {
        const cJSON *row = at(rows, i);
        frame_row_t *r = &dst->rows[i];
        COPY(r->big, at(row, 0));
        COPY(r->tag, at(row, 1));
        COPY(r->line, at(row, 2));
        COPY(r->badge, at(row, 3));
        r->badge_color = parse_color(at(row, 4));
        r->pct = clamp(parse_int(at(row, 5), -1), -1, 100);
    }
}

static void parse_alert(const cJSON *ev, frame_t *out)
{
    out->alert.bg = parse_color(get(ev, "bg"));
    const char *layout = cJSON_GetStringValue(get(ev, "ly"));
    out->alert.layout = layout == NULL                ? FRAME_LAYOUT_HERO
                        : strcmp(layout, "center") == 0 ? FRAME_LAYOUT_CENTER
                        : strcmp(layout, "full") == 0   ? FRAME_LAYOUT_FULL
                                                        : FRAME_LAYOUT_HERO;
    out->alert.numbered = cJSON_IsTrue(get(ev, "n"));
    COPY(out->alert.mood, get(ev, "mood"));
    COPY(out->alert.tag, get(ev, "tag"));
    COPY(out->alert.title, get(ev, "ti"));
    const cJSON *cards = get(ev, "cd");
    out->alert.card_count = clamp_count(cards, FRAME_CARDS);
    for (int i = 0; i < out->alert.card_count; i++) {
        COPY(out->alert.cards[i].big, at(at(cards, i), 0));
        COPY(out->alert.cards[i].small, at(at(cards, i), 1));
        COPY(out->alert.cards[i].right, at(at(cards, i), 2));
    }
    const cJSON *foot = get(ev, "ft");
    COPY(out->alert.foot_left, at(foot, 0));
    COPY(out->alert.foot_right, at(foot, 1));
    const cJSON *start = get(ev, "at");
    out->alert.at = cJSON_IsNumber(start) ? (int64_t)start->valuedouble : 0;
    out->alert.duration = parse_int(get(ev, "du"), 0);
    COPY(out->alert.effect, get(ev, "fx"));
    COPY(out->alert.button, get(ev, "bt"));
    COPY(out->alert.question, get(ev, "q"));
    COPY(out->alert.permission, get(ev, "pm"));
    COPY(out->alert.sound, get(ev, "snd"));
    out->alert.snooze = parse_int(get(ev, "sz"), 0) != 0;
}

/* {t: project, r: ref, pct, st: stage, j: job, id} */
static void parse_deploy(const cJSON *dp, frame_t *out)
{
    out->deploy.valid = cJSON_IsObject(dp);
    COPY(out->deploy.title, get(dp, "t"));
    COPY(out->deploy.ref, get(dp, "r"));
    out->deploy.pct = clamp(parse_int(get(dp, "pct"), 0), 0, 100);
    COPY(out->deploy.stage, get(dp, "st"));
    COPY(out->deploy.job, get(dp, "j"));
    COPY(out->deploy.id, get(dp, "id"));
}

/* {t: title, w: "14:00–14:30", in: "over 12 min", m: has Meet, id} */
static void parse_agenda(const cJSON *ag, frame_t *out)
{
    out->agenda.valid = cJSON_IsObject(ag);
    COPY(out->agenda.title, get(ag, "t"));
    COPY(out->agenda.when, get(ag, "w"));
    COPY(out->agenda.in, get(ag, "in"));
    out->agenda.meet = parse_int(get(ag, "m"), 0) != 0;
    COPY(out->agenda.id, get(ag, "id"));
}

static void parse_rest(const cJSON *rs, frame_t *out)
{
    COPY(out->rest.since, get(rs, "since"));
    COPY(out->rest.date, get(rs, "d"));
    COPY(out->rest.weather, get(rs, "w"));
}

static screen_kind_t parse_screen(const cJSON *item)
{
    const char *name = cJSON_IsString(item) ? item->valuestring : "";
    if (strcmp(name, "alert") == 0) {
        return SCREEN_ALERT;
    }
    if (strcmp(name, "usage") == 0) {
        return SCREEN_USAGE;
    }
    if (strcmp(name, "sessions") == 0) {
        return SCREEN_SESSIONS;
    }
    if (strcmp(name, "mrs") == 0) {
        return SCREEN_MRS;
    }
    if (strcmp(name, "pipes") == 0) {
        return SCREEN_PIPES;
    }
    if (strcmp(name, "weather") == 0) {
        return SCREEN_WEATHER;
    }
    return SCREEN_OVERVIEW;
}

static demo_t parse_demo(const cJSON *item)
{
    const char *name = cJSON_IsString(item) ? item->valuestring : "";
    if (strcmp(name, "connect") == 0) {
        return DEMO_CONNECT;
    }
    if (strcmp(name, "battery") == 0) {
        return DEMO_BATTERY;
    }
    if (strcmp(name, "connected") == 0) {
        return DEMO_CONNECTED;
    }
    if (strcmp(name, "connect_lost") == 0) {
        return DEMO_LOST;
    }
    return DEMO_NONE;
}

bool frame_parse(const char *json, frame_t *out)
{
    cJSON *root = cJSON_Parse(json);
    if (root == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    const cJSON *t = get(root, "t");
    out->time = cJSON_IsNumber(t) ? (int64_t)t->valuedouble : 0;
    COPY(out->tz, get(root, "tz"));
    out->brightness = clamp(parse_int(get(root, "br"), FRAME_BRIGHTNESS), 1, 100);
    out->sound = parse_int(get(root, "sn"), 1) != 0;
    out->idle = (idle_level_t)clamp(parse_int(get(root, "idle"), IDLE_NONE), IDLE_NONE, IDLE_CAMERA);
    out->screen = parse_screen(get(root, "s"));
    out->demo = parse_demo(get(root, "dm"));
    COPY(out->head, get(root, "hd"));
    COPY(out->ack, get(root, "ack"));
    out->pulses = parse_int(get(root, "al"), 0);
    COPY(out->camera_since, get(root, "cs"));
    parse_overview(get(root, "ov"), out);
    parse_weather(get(root, "wx"), out);
    parse_weather_detail(get(root, "wd"), out);
    parse_limit(get(root, "lm"), out);
    parse_usage(get(root, "us"), out);
    parse_sessions(get(root, "ss"), out);
    parse_list(get(root, "mr"), &out->mrs);
    parse_list(get(root, "pl"), &out->pipes);
    const cJSON *ev = get(root, "ev");
    if (ev != NULL) {
        parse_alert(ev, out);
    }
    parse_rest(get(root, "rs"), out);
    parse_agenda(get(root, "ag"), out);
    parse_deploy(get(root, "dp"), out);
    const cJSON *toast = get(root, "to");
    COPY(out->toast.title, at(toast, 0));
    COPY(out->toast.text, at(toast, 1));
    COPY(out->toast.id, at(toast, 2));
    out->valid = true;
    cJSON_Delete(root);
    return true;
}
