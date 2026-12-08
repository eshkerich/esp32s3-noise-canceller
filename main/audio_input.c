#include "audio_input.h"
#include "config.h"
#include "esp_system.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "dirent.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static const char *TAG = "audio_in";

static spi_device_handle_t s_spi_chip;
static QueueHandle_t       s_queue;
static volatile audio_source_t s_current_source = SOURCE_CHIP;
static volatile bool s_playback_finished = false;

#define WAV_PATH_MAX 300
static bool sd_mounted = false;
static char current_wav_path[WAV_PATH_MAX] = {0};
static FILE *wav_file = NULL;
static int wav_file_index = 0;
static char wav_files[32][WAV_PATH_MAX];
static int wav_file_count = 0;

// Настройка входов (переключатели, кнопка) и выходов (управление чипом)
static void gpio_setup(void) {
    gpio_config_t io_in = {
        .pin_bit_mask = (1ULL << PIN_MODE_SW) | (1ULL << PIN_BTN1) | (1ULL << PIN_SOURCE_SW),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE, // Подтяжка к питанию (активный ноль)
    };
    gpio_config(&io_in);

    gpio_config_t io_out = {
        .pin_bit_mask = (1ULL << PIN_MODE_CHIP),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io_out);
    gpio_set_level(PIN_MODE_CHIP, 0);
}

// Инициализация SPI для связи с кастомным чипом
static void spi_setup_chip(void) {
    spi_bus_config_t bus_cfg = {
        .mosi_io_num     = PIN_MOSI,
        .miso_io_num     = PIN_MISO,
        .sclk_io_num     = PIN_SCK,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = FRAME_SIZE * NUM_CHANNELS * sizeof(int16_t),
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI_HOST_CHIP, &bus_cfg, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = SPI_CLOCK_HZ,
        .mode = 0,
        .spics_io_num = PIN_CS_CHIP,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI_HOST_CHIP, &dev_cfg, &s_spi_chip));
}

// Монтирование файловой системы SD-карты
static esp_err_t sd_init(void) {
    esp_err_t ret;
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI_HOST_SD;

    spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_SD_MOSI,
        .miso_io_num = PIN_SD_MISO,
        .sclk_io_num = PIN_SD_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };
    ret = spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA);
    if (ret != ESP_OK) return ret;

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_SD_CS;
    slot_config.host_id = host.slot;

    // Конфигурация монтирования FATFS (в ESP-IDF 6.x используется esp_vfs_fat_mount_config_t)
    esp_vfs_fat_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024
    };

    sdmmc_card_t *card;
    ret = esp_vfs_fat_sdspi_mount("/sdcard", &host, &slot_config, &mount_config, &card);
    if (ret == ESP_OK) {
        sd_mounted = true;
        ESP_LOGI(TAG, "SD card mounted successfully");
    }
    return ret;
}

// Умный парсер: ищет чанк 'data', пропуская метаданные (LIST, INFO и т.д.)
static bool parse_wav_header(FILE *f) {
    uint8_t header[44];
    if (fread(header, 1, 44, f) != 44) return false;
    if (strncmp((char*)header, "RIFF", 4) != 0 || strncmp((char*)header+8, "WAVE", 4) != 0) return false;

    uint32_t pos = 12;
    while (pos < 1000) { // Ограничиваем поиск первыми 1000 байтами
        fseek(f, pos, SEEK_SET);
        uint8_t chunk[8];
        if (fread(chunk, 1, 8, f) != 8) break;
        if (strncmp((char*)chunk, "data", 4) == 0) return true;
        uint32_t chunk_size = chunk[4] | (chunk[5] << 8) | (chunk[6] << 16) | (chunk[7] << 24);
        pos += 8 + chunk_size;
    }
    return false;
}

// Поиск всех .wav файлов (игнорируем те, что создаем сами clean_*)
static void scan_wav_files(void) {
    wav_file_count = 0;
    DIR *dir = opendir("/sdcard");
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL && wav_file_count < 32) {
        if ((strstr(entry->d_name, ".wav") || strstr(entry->d_name, ".WAV")) 
            && strstr(entry->d_name, "clean") == NULL) {
            snprintf(wav_files[wav_file_count], sizeof(wav_files[0]), "/sdcard/%.240s", entry->d_name);
            wav_file_count++;
        }
    }
    closedir(dir);
    ESP_LOGI(TAG, "Found %d WAV files", wav_file_count);
}

// Открываем следующий файл по списку (без цикличности)
static void open_next_wav(void) {
    if (wav_file_count == 0) return;
    if (wav_file) { fclose(wav_file); wav_file = NULL; }

    if (wav_file_index >= wav_file_count) {
        s_playback_finished = true;
        return;
    }

    strncpy(current_wav_path, wav_files[wav_file_index], sizeof(current_wav_path)-1);
    wav_file = fopen(current_wav_path, "rb");
    if (wav_file) {
        if (parse_wav_header(wav_file)) {
            ESP_LOGI(TAG, "Opened WAV: %s", current_wav_path);
            wav_file_index++;
            return;
        } else {
            fclose(wav_file);
            wav_file = NULL;
        }
    }
    wav_file_index++;
    open_next_wav();
}

// Чтение блока данных из WAV. Если файл кончился — переключаемся на следующий.
static void read_from_sd(int16_t *buffer, int num_samples) {
    if (!sd_mounted || !wav_file) {
        memset(buffer, 0, num_samples * NUM_CHANNELS * sizeof(int16_t));
        return;
    }
    size_t expected = num_samples * NUM_CHANNELS;
    size_t read = fread(buffer, sizeof(int16_t), expected, wav_file);

    if (read < expected) {
        open_next_wav();
        if (wav_file && !s_playback_finished) {
            fread(buffer + read, sizeof(int16_t), expected - read, wav_file);
        }
    }
}

// Главная задача модуля ввода
static void task_audio_input(void *arg) {
    ESP_LOGI(TAG, "task_audio_input started");

    int16_t raw[FRAME_SIZE * NUM_CHANNELS];
    uint32_t seq = 0;
    int last_mode = -1;

    if (sd_init() == ESP_OK) {
        scan_wav_files();
    }

    while (1) {
        // --- ОБРАБОТКА АППАРАТНОГО СБРОСА ---
        if (gpio_get_level(PIN_BTN1) == 0) {
            ESP_LOGW(TAG, "RESET BUTTON PRESSED. Rebooting...");
            vTaskDelay(pdMS_TO_TICKS(100)); // Антидребезг
            esp_restart();
        }

        int mode_sw = gpio_get_level(PIN_MODE_SW);
        gpio_set_level(PIN_MODE_CHIP, mode_sw);
        
        // Если переключили режим (SPEECH+NOISE <-> NOISE ONLY)
        if (mode_sw != last_mode) {
            ESP_LOGI(TAG, "MODE: %s", mode_sw == 0 ? "SPEECH+NOISE" : "NOISE ONLY");
            last_mode = mode_sw;
            
            // ОЧИЩАЕМ ОЧЕРЕДЬ, чтобы кадры старого режима не попали в новый
            xQueueReset(s_queue);
        }

        int source_sw = gpio_get_level(PIN_SOURCE_SW);
        audio_source_t new_source = (source_sw == 0) ? SOURCE_CHIP : SOURCE_SD;
        
        // Обработка переключения источника (CHIP <-> SD_CARD)
        if (new_source != s_current_source) {
            s_current_source = new_source;
            ESP_LOGI(TAG, "SOURCE: %s", source_sw == 0 ? "CHIP" : "SD_CARD");
            
            if (s_current_source == SOURCE_SD) {
                xQueueReset(s_queue);
                s_playback_finished = false;
                wav_file_index = 0;
                open_next_wav();
            } else {
                if (wav_file) { fclose(wav_file); wav_file = NULL; }
                xQueueReset(s_queue);
            }
        }

        // Если файлы кончились — шлем тишину, чтобы не грузить DSP
        if (s_current_source == SOURCE_SD && s_playback_finished) {
            memset(raw, 0, sizeof(raw));
            vTaskDelay(pdMS_TO_TICKS(16));
            continue;
        }

        // Чтение данных (SPI или SD)
        if (s_current_source == SOURCE_CHIP) {
            spi_transaction_t t = {
                .length    = sizeof(raw) * 8,
                .rx_buffer = raw,
                .tx_buffer = NULL,
            };
            if (spi_device_transmit(s_spi_chip, &t) != ESP_OK) {
                vTaskDelay(pdMS_TO_TICKS(32));
                continue;
            }
        } else {
            read_from_sd(raw, FRAME_SIZE);
        }

        // Формирование кадра для DSP
        audio_frame_t frame;
        frame.mode = (mode_sw == 0) ? MIC_MODE_SPEECH : MIC_MODE_NOISE;
        frame.seq  = seq++;
        for (int i = 0; i < FRAME_SIZE; i++) {
            if (s_current_source == SOURCE_SD) {
                // ХАК: В реальном файле каналы не связаны (музыка).
                // Создаем искусственный "опорный" шум (mix / 2), чтобы NLMS мог его вычесть.
                frame.mix[i] = raw[i * 2 + 1]; 
                frame.ref[i] = raw[i * 2 + 1] / 2; 
            } else {
                // В чипе каналы уже правильно сгенерированы
                frame.ref[i] = raw[i * 2];
                frame.mix[i] = raw[i * 2 + 1];
            }
        }

        // Отправляем в DSP (ждем, если очередь полна)
        xQueueSend(s_queue, &frame, portMAX_DELAY);
        vTaskDelay(pdMS_TO_TICKS(16)); // 16 кГц / 256 = 16 мс на кадр
    }
}

// Публичный API
esp_err_t audio_input_init(QueueHandle_t queue) {
    s_queue = queue;
    gpio_setup();
    spi_setup_chip();
    BaseType_t ok = xTaskCreatePinnedToCore(
        task_audio_input, "audio_in", TASK_STACK_SIZE, NULL, 5, NULL, 0);
    return ok == pdPASS ? ESP_OK : ESP_FAIL;
}

audio_source_t audio_input_get_source(void) {
    return s_current_source;
}

bool audio_input_is_finished(void) {
    return s_playback_finished;
}