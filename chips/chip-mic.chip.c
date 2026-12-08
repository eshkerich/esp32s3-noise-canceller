#include "wokwi-api.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdbool.h>

// =======================================================================
// Эмулятор двух микрофонов (Wokwi Custom Chip)
// Генерирует стерео-аудиопоток и отдает его по SPI при падении CS.
// Левый канал: шум. Правый канал: шум + речь (если включен режим).
// =======================================================================

#define FRAME_SIZE 256
#define SAMPLE_RATE 16000.0f

typedef struct {
    spi_dev_t spi;
    pin_t cs_pin;
    pin_t mode_pin;
    float phase_noise;
    float phase_speech;
    int16_t tx_buffer[FRAME_SIZE * 2];
} chip_state_t;

static chip_state_t chip;

static void generate_frame(void) {
    // Если пин MODE в низком уровне - генерируем речь, иначе только шум
    bool speech_enabled = (pin_read(chip.mode_pin) == LOW);

    for (int i = 0; i < FRAME_SIZE; i++) {
        // Имитация гула (200 Гц) с гармониками
        float noise = 8000.0f * sinf(chip.phase_noise)
                    + 3000.0f * sinf(chip.phase_noise * 7.3f);

        float speech = 0.0f;
        if (speech_enabled) {
            // Огибающая для имитации слогов + несущая 440 Гц
            float speech_env = 0.5f + 0.5f * sinf(chip.phase_speech / 500.0f);
            speech = 12000.0f * speech_env * sinf(chip.phase_speech);
        }

        // В левый канал пишем только шум, в правый - шум + речь
        int16_t n = (int16_t)noise;
        chip.tx_buffer[i * 2]     = n;
        chip.tx_buffer[i * 2 + 1] = (int16_t)(noise + speech);

        chip.phase_noise  += 2.0f * M_PI * 200.0f / SAMPLE_RATE;
        chip.phase_speech += 2.0f * M_PI * 440.0f / SAMPLE_RATE;
    }
}

// Коллбэк, вызываемый после передачи данных
static void spi_done(void *user_data, uint8_t *buffer, uint32_t count) {
    if (pin_read(chip.cs_pin) == LOW) {
        generate_frame();
        spi_start(chip.spi, (uint8_t*)chip.tx_buffer, sizeof(chip.tx_buffer));
    }
}

// Коллбэк на изменение пина CS (Start/Stop транзакции)
static void cs_change(void *user_data, pin_t pin, uint32_t value) {
    if (value == LOW) {
        generate_frame();
        spi_start(chip.spi, (uint8_t*)chip.tx_buffer, sizeof(chip.tx_buffer));
    } else {
        spi_stop(chip.spi);
    }
}

void chip_init(void) {
    chip.cs_pin   = pin_init("CS",   INPUT_PULLUP);
    chip.mode_pin = pin_init("MODE", INPUT_PULLDOWN);
    chip.phase_noise  = 0.0f;
    chip.phase_speech = 0.0f;

    // Настройка SPI-слейва
    const spi_config_t spi_config = {
        .sck  = pin_init("SCK",  INPUT),
        .mosi = pin_init("MOSI", INPUT),
        .miso = pin_init("MISO", OUTPUT),
        .mode = 0,
        .done = spi_done,
        .user_data = &chip,
    };
    chip.spi = spi_init(&spi_config);

    // Следим за пином CS
    const pin_watch_config_t watch_both = {
        .edge = BOTH,
        .pin_change = cs_change,
        .user_data = &chip,
    };
    pin_watch(chip.cs_pin, &watch_both);

    printf("chip-mic ready (MODE pin controlled by ESP32)\n");
}