#include "audio.h"

#include <string.h>

#include <driver/i2s_std.h>
#include <esp_codec_dev.h>
#include <esp_codec_dev_defaults.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <nvs.h>

#include "board.h"

/* The codec, the I2S channel and its DMA buffers only exist while a sound plays: RAM is scarce next to BLE. */

#define SAMPLE_RATE 16000 /* as tools/gen_sounds.py writes them */
#define PIN_MCLK GPIO_NUM_19
#define PIN_BCLK GPIO_NUM_20
#define PIN_WS GPIO_NUM_22
#define PIN_DOUT GPIO_NUM_23
#define CHUNK_SAMPLES 256  /* mono samples per write; the codec gets them as stereo frames */
#define DMA_BUFFERS 3
#define PA_SETTLE_MS 20    /* the amplifier needs a moment after power-up, or the start is cut off */
#define TAIL_SAMPLES 1024  /* silence after a sound, so the amplifier goes off on silence: no pop */
#define QUEUE_LENGTH 4     /* warnings that arrive together play one after the other */
#define TASK_STACK 3072
#define TASK_PRIORITY 3    /* below the BLE host */
#define VOLUME_NAMESPACE "audio"
#define VOLUME_KEY "volume"
#define VOLUME_DEFAULT 3

static const char *TAG = "audio";

/* Codec volume (0..100, roughly -50..0 dB) per level: each step clearly louder than the one below. */
static const int VOLUME_CURVE[AUDIO_VOLUME_MAX + 1] = {0, 55, 67, 78, 89, 100};

extern const uint8_t battery_low_start[] asm("_binary_battery_low_wav_start");
extern const uint8_t battery_low_end[] asm("_binary_battery_low_wav_end");
extern const uint8_t claude_limit_start[] asm("_binary_claude_limit_wav_start");
extern const uint8_t claude_limit_end[] asm("_binary_claude_limit_wav_end");
extern const uint8_t site_down_start[] asm("_binary_site_down_wav_start");
extern const uint8_t site_down_end[] asm("_binary_site_down_wav_end");
extern const uint8_t volume_start[] asm("_binary_volume_wav_start");
extern const uint8_t volume_end[] asm("_binary_volume_wav_end");
extern const uint8_t connected_start[] asm("_binary_connected_wav_start");
extern const uint8_t connected_end[] asm("_binary_connected_wav_end");
extern const uint8_t disconnected_start[] asm("_binary_disconnected_wav_start");
extern const uint8_t disconnected_end[] asm("_binary_disconnected_wav_end");

typedef struct {
    const uint8_t *start;
    const uint8_t *end;
} wav_t;

static const wav_t WAVS[UI_SOUND_COUNT] = {
    [UI_SOUND_BATTERY_LOW] = {battery_low_start, battery_low_end},
    [UI_SOUND_CLAUDE_LIMIT] = {claude_limit_start, claude_limit_end},
    [UI_SOUND_SITE_DOWN] = {site_down_start, site_down_end},
    [UI_SOUND_VOLUME] = {volume_start, volume_end},
    [UI_SOUND_CONNECTED] = {connected_start, connected_end},
    [UI_SOUND_DISCONNECTED] = {disconnected_start, disconnected_end},
};

typedef struct {
    i2s_chan_handle_t tx;
    const audio_codec_data_if_t *data;
    const audio_codec_ctrl_if_t *ctrl;
    const audio_codec_if_t *codec;
    esp_codec_dev_handle_t dev;
} codec_t;

static QueueHandle_t s_queue;
static int s_volume = VOLUME_DEFAULT;
static volatile int s_playing = -1; /* the sound being written, -1 = none */
static volatile bool s_cut;         /* a newer volume blip waits: stop the current one */
static int16_t s_frames[CHUNK_SAMPLES * 2];

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* The samples of a RIFF/WAVE file: walks the chunks to "data". */
static const int16_t *wav_samples(const wav_t *wav, size_t *count)
{
    const uint8_t *p = wav->start + 12;
    while (p + 8 <= wav->end) {
        uint32_t size = read_le32(p + 4);
        if (memcmp(p, "data", 4) == 0) {
            size_t available = (size_t)(wav->end - (p + 8));
            *count = (size < available ? size : available) / sizeof(int16_t);
            return (const int16_t *)(p + 8);
        }
        p += 8 + size + (size & 1);
    }
    *count = 0;
    return NULL;
}

static void codec_close(codec_t *c)
{
    if (c->dev != NULL) {
        esp_codec_dev_close(c->dev);
        esp_codec_dev_delete(c->dev);
    }
    if (c->codec != NULL) {
        audio_codec_delete_codec_if(c->codec);
    }
    if (c->ctrl != NULL) {
        audio_codec_delete_ctrl_if(c->ctrl);
    }
    if (c->data != NULL) {
        audio_codec_delete_data_if(c->data);
    }
    if (c->tx != NULL) {
        i2s_del_channel(c->tx);
    }
    memset(c, 0, sizeof(*c));
}

static bool codec_open(codec_t *c)
{
    memset(c, 0, sizeof(*c));
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = DMA_BUFFERS;
    chan.dma_frame_num = CHUNK_SAMPLES;
    chan.auto_clear = true; /* an underrun plays silence, not the last buffer again */
    if (i2s_new_channel(&chan, &c->tx, NULL) != ESP_OK) {
        return false;
    }
    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = PIN_MCLK, .bclk = PIN_BCLK, .ws = PIN_WS, .dout = PIN_DOUT, .din = I2S_GPIO_UNUSED},
    };
    if (i2s_channel_init_std_mode(c->tx, &std) != ESP_OK) {
        codec_close(c);
        return false;
    }
    audio_codec_i2s_cfg_t i2s_cfg = {.port = I2S_NUM_0, .tx_handle = c->tx};
    c->data = audio_codec_new_i2s_data(&i2s_cfg);
    audio_codec_i2c_cfg_t i2c_cfg = {.port = 0, .addr = ES8311_CODEC_DEFAULT_ADDR, .bus_handle = board_i2c_bus()};
    c->ctrl = audio_codec_new_i2c_ctrl(&i2c_cfg);
    if (c->data == NULL || c->ctrl == NULL) {
        codec_close(c);
        return false;
    }
    es8311_codec_cfg_t es8311 = {
        .ctrl_if = c->ctrl,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = -1, /* the amplifier is switched through the PMIC (board_set_speaker), so no GPIO interface */
        .use_mclk = true,
        .hw_gain = {.pa_voltage = 5.0, .codec_dac_voltage = 3.3},
    };
    c->codec = es8311_codec_new(&es8311);
    esp_codec_dev_cfg_t dev_cfg = {.dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = c->codec, .data_if = c->data};
    c->dev = c->codec != NULL ? esp_codec_dev_new(&dev_cfg) : NULL;
    esp_codec_dev_sample_info_t fs = {.sample_rate = SAMPLE_RATE, .channel = 2, .bits_per_sample = 16};
    if (c->dev == NULL || esp_codec_dev_open(c->dev, &fs) != ESP_CODEC_DEV_OK) {
        codec_close(c);
        return false;
    }
    return true;
}

/* Writes one sound; a volume blip stops early when a newer blip waits. The volume may have changed since the last. */
static void write_sound(codec_t *c, ui_sound_t sound)
{
    size_t count = 0;
    const int16_t *samples = wav_samples(&WAVS[sound], &count);
    esp_codec_dev_set_out_vol(c->dev, VOLUME_CURVE[s_volume]);
    s_cut = false;
    s_playing = sound;
    bool blip = sound == UI_SOUND_VOLUME; /* a late cut meant for an earlier blip must not stop a warning */
    for (size_t done = 0; done < count && !(blip && s_cut); done += CHUNK_SAMPLES) {
        size_t n = count - done < CHUNK_SAMPLES ? count - done : CHUNK_SAMPLES;
        for (size_t i = 0; i < n; i++) {
            s_frames[2 * i] = samples[done + i];
            s_frames[2 * i + 1] = samples[done + i];
        }
        esp_codec_dev_write(c->dev, s_frames, (int)(n * 2 * sizeof(int16_t)));
    }
    s_playing = -1;
}

static void write_silence(codec_t *c)
{
    memset(s_frames, 0, sizeof(s_frames));
    for (int left = TAIL_SAMPLES; left > 0; left -= CHUNK_SAMPLES) {
        esp_codec_dev_write(c->dev, s_frames, (int)sizeof(s_frames));
    }
}

static void audio_task(void *arg)
{
    (void)arg;
    ui_sound_t sound;
    for (;;) {
        xQueueReceive(s_queue, &sound, portMAX_DELAY);
        codec_t codec;
        if (!codec_open(&codec)) {
            ESP_LOGW(TAG, "codec did not start, sound %d skipped", (int)sound);
            continue;
        }
        board_set_speaker(true);
        vTaskDelay(pdMS_TO_TICKS(PA_SETTLE_MS));
        do {
            write_sound(&codec, sound);
        } while (xQueueReceive(s_queue, &sound, 0) == pdTRUE); /* the next one plays without a restart */
        write_silence(&codec);
        board_set_speaker(false);
        codec_close(&codec);
    }
}

void audio_init(void)
{
    nvs_handle_t nvs;
    if (nvs_open(VOLUME_NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        int32_t level = VOLUME_DEFAULT;
        if (nvs_get_i32(nvs, VOLUME_KEY, &level) == ESP_OK && level >= 0 && level <= AUDIO_VOLUME_MAX) {
            s_volume = (int)level;
        }
        nvs_close(nvs);
    }
    board_set_speaker(false); /* off until something plays: no hiss, less power */
    s_queue = xQueueCreate(QUEUE_LENGTH, sizeof(ui_sound_t));
    xTaskCreate(audio_task, "audio", TASK_STACK, NULL, TASK_PRIORITY, NULL);
}

void audio_play(ui_sound_t sound)
{
    if (s_queue == NULL || sound < 0 || sound >= UI_SOUND_COUNT || s_volume == 0) {
        return;
    }
    if (sound == UI_SOUND_VOLUME) {
        int playing = s_playing;
        if (playing >= 0 && playing != UI_SOUND_VOLUME) {
            return; /* never over a warning */
        }
        s_cut = playing == UI_SOUND_VOLUME;
    }
    xQueueSend(s_queue, &sound, 0); /* a full queue drops the sound rather than block the caller */
}

int audio_volume(void)
{
    return s_volume;
}

int audio_step_volume(int steps)
{
    int level = s_volume + steps;
    level = level < 0 ? 0 : level > AUDIO_VOLUME_MAX ? AUDIO_VOLUME_MAX : level;
    if (level == s_volume) {
        return level;
    }
    s_volume = level;
    nvs_handle_t nvs;
    if (nvs_open(VOLUME_NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        if (nvs_set_i32(nvs, VOLUME_KEY, level) == ESP_OK) {
            nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    return level;
}
