
#pragma once

// =======================================================================
// Конфигурация оборудования и системы
// Файл содержит пины, частоты и размеры буферов, чтобы не хардкодить 
// их по всему проекту.
// =======================================================================

// ---------- SPI (Кастомный чип-микрофон) ----------
#define PIN_MOSI        11
#define PIN_MISO        13
#define PIN_SCK         12
#define PIN_CS_CHIP     10
#define SPI_HOST_CHIP   SPI2_HOST
#define SPI_CLOCK_HZ    1000000 // 1 МГц хватает для передачи 256 сэмплов

// ---------- SPI (SD Card) ----------
// Внимание: пины 34-37 на ESP32-S3 часто заняты флешкой, поэтому используем 4-7
#define PIN_SD_MOSI     4
#define PIN_SD_MISO     5
#define PIN_SD_SCK      6
#define PIN_SD_CS       7
#define SPI_HOST_SD     SPI3_HOST

// ---------- GPIO ----------
#define PIN_MODE_SW     15   // Переключатель шума (SPEECH+NOISE / NOISE ONLY)
#define PIN_MODE_CHIP   18   // Ретрансляция режима в кастомный чип
#define PIN_SOURCE_SW   14   // Переключатель источника (CHIP / SD_CARD)
#define PIN_BTN1        7    // Резерв (сейчас не используется, совмещен с CS SD)
#define PIN_LED_GREEN   4    // Резерв под индикацию
#define PIN_LED_YELLOW  5    // Резерв под индикацию
#define PIN_LED_RED     6    // Резерв под индикацию

// ---------- Аудио ----------
#define FRAME_SIZE      256     // Сэмплов в одном кадре (16 мс при 16 кГц)
#define NUM_CHANNELS    2       // Стерео (L - шум, R - шум+речь)
#define SAMPLE_RATE_HZ  16000   // Частота дискретизации

// ---------- FreeRTOS ----------
// Увеличили очередь до 64, чтобы кадры не терялись при медленной записи на SD
#define AUDIO_QUEUE_LEN 64
#define TASK_STACK_SIZE 8192    // Запас стека для тяжелой математики DSP