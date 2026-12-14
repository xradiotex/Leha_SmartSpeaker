#include "adf_stream.hpp"
#include "board.h"
#include "led/led_ring.hpp"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "audio_pipeline.h"
#include "audio_element.h"
#include "audio_event_iface.h"
#include "http_stream.h"
#include "mp3_decoder.h"
#include "i2s_stream.h"

static const char* TAG = "adf_stream";

namespace {
audio_pipeline_handle_t s_pipeline = nullptr;
audio_element_handle_t  s_http = nullptr;
audio_element_handle_t  s_dec  = nullptr;
audio_element_handle_t  s_i2s  = nullptr;
audio_event_iface_handle_t s_evt = nullptr;
TaskHandle_t s_task = nullptr;
volatile bool s_run = false;

void eventTask(void*)
{
    audio_event_iface_msg_t msg;
    while (s_run) {
        esp_err_t ret = audio_event_iface_listen(s_evt, &msg, pdMS_TO_TICKS(500));
        if (ret != ESP_OK) continue;
        if (msg.source_type == AUDIO_ELEMENT_TYPE_ELEMENT && msg.cmd == AEL_MSG_CMD_REPORT_MUSIC_INFO) {
            ESP_LOGI(TAG, "Music info received");
        }
    }
    vTaskDelete(nullptr);
}

void cleanup()
{
    if (s_pipeline) {
        audio_pipeline_stop(s_pipeline);
        audio_pipeline_wait_for_stop(s_pipeline);
        audio_pipeline_terminate(s_pipeline);
        if (s_http) audio_pipeline_unregister(s_pipeline, s_http);
        if (s_dec)  audio_pipeline_unregister(s_pipeline, s_dec);
        if (s_i2s)  audio_pipeline_unregister(s_pipeline, s_i2s);
        if (s_evt)  audio_pipeline_remove_listener(s_pipeline);
        audio_pipeline_deinit(s_pipeline);
    }
    if (s_http) audio_element_deinit(s_http);
    if (s_dec)  audio_element_deinit(s_dec);
    if (s_i2s)  audio_element_deinit(s_i2s);
    if (s_evt)  audio_event_iface_destroy(s_evt);
    s_pipeline = nullptr;
    s_http = s_dec = s_i2s = nullptr;
    s_evt = nullptr;
    LedRing::setLevel(0.0f);
}

void playTask(void* arg)
{
    const char* url = static_cast<const char*>(arg);

    audio_pipeline_cfg_t pipeline_cfg = DEFAULT_AUDIO_PIPELINE_CONFIG();
    s_pipeline = audio_pipeline_init(&pipeline_cfg);
    if (!s_pipeline) { s_run = false; vTaskDelete(nullptr); return; }

    // HTTP reader
    http_stream_cfg_t http_cfg = HTTP_STREAM_CFG_DEFAULT();
    http_cfg.type = AUDIO_STREAM_READER;
    s_http = http_stream_init(&http_cfg);
    audio_element_set_uri(s_http, url);

    // MP3 decoder (для AAC: aac_decoder_init из esp-adf-libs)
    mp3_decoder_cfg_t mp3_cfg = DEFAULT_MP3_DECODER_CONFIG();
    s_dec = mp3_decoder_init(&mp3_cfg);

    // I2S writer -> 2x MAX98357A / PCM5102A
    i2s_stream_cfg_t i2s_cfg = I2S_STREAM_CFG_DEFAULT();
    i2s_cfg.type = AUDIO_STREAM_WRITER;
    i2s_cfg.i2s_config.sample_rate = board::AUDIO_SAMPLE_RATE;
    i2s_cfg.i2s_config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    i2s_cfg.i2s_config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    i2s_cfg.pin_config.mck_num     = -1;
    i2s_cfg.pin_config.bck_num     = board::I2S_OUT_BCLK;
    i2s_cfg.pin_config.ws_num      = board::I2S_OUT_WS;
    i2s_cfg.pin_config.data_out_num = board::I2S_OUT_DOUT;
    i2s_cfg.pin_config.data_in_num = -1;
    s_i2s = i2s_stream_init(&i2s_cfg);

    audio_pipeline_register(s_pipeline, s_http, "http");
    audio_pipeline_register(s_pipeline, s_dec,  "mp3");
    audio_pipeline_register(s_pipeline, s_i2s,  "i2s");
    const char* link_tag[3] = {"http", "mp3", "i2s"};
    audio_pipeline_link(s_pipeline, link_tag, 3);

    audio_event_iface_cfg_t evt_cfg = AUDIO_EVENT_IFACE_DEFAULT_CFG();
    s_evt = audio_event_iface_init(&evt_cfg);
    audio_pipeline_set_listener(s_pipeline, s_evt);
    xTaskCreate(eventTask, "adf_evt", 3072, nullptr, 3, nullptr);

    ESP_LOGI(TAG, "Running pipeline: http -> mp3 -> i2s (%s)", url);
    audio_pipeline_run(s_pipeline);

    while (s_run) vTaskDelay(pdMS_TO_TICKS(300));

    cleanup();
    s_run = false;
    vTaskDelete(nullptr);
}
} // namespace

bool AdfStream::start(const char* url)
{
    if (s_run) return false;
    s_run = true;
    if (xTaskCreate(playTask, "adf_stream", 4096, const_cast<char*>(url), 5, &s_task) != pdPASS) {
        s_run = false;
        return false;
    }
    return true;
}

void AdfStream::stop() { s_run = false; }

bool AdfStream::running() { return s_run; }
