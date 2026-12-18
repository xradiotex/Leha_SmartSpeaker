set(APP_SRCS
    "app_main.cpp"
    "display/display.cpp"
    "display/eyes.cpp"
    "audio/audio_out.cpp"
    "audio/http_stream.cpp"
    "audio/mic_in.cpp"
    "audio/sound_locator.cpp"
    "audio/mp3_player.cpp"
    "audio/minimp3_impl.cpp"
    "input/button.cpp"
    "net/wifi.cpp"
    "net/http_util.cpp"
    "net/weather.cpp"
    "music/hitmo.cpp"
    "brain/brain.cpp"
    "ai/gemini.cpp"
    "companion/companion.cpp"
    "assistant/assistant.cpp"
    "test/eyes_test.cpp"
    "third_party/cJSON.c"
)

set(APP_REQS
    driver
    esp_timer
    esp_lcd
    esp_wifi
    esp_event
    esp_psram
    esp_http_client
    esp_driver_gpio
    nvs_flash
    mbedtls
    lwip
    esp_netif
)

# Если подключён esp-adf — добавляем MP3/AAC-плеер и макрос HAVE_ADF_STREAM.
if(DEFINED ENV{ADF_PATH})
    list(APPEND APP_SRCS "audio/adf_stream.cpp")
    list(APPEND APP_REQS audio_pipeline audio_stream audio_sal)
endif()

idf_component_register(
    SRCS ${APP_SRCS}
    INCLUDE_DIRS "." "include" "third_party"
    REQUIRES ${APP_REQS}
)

if(DEFINED ENV{ADF_PATH})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE HAVE_ADF_STREAM=1)
endif()
