#include "wav_writer.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h> 

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "wav_writer";
static FILE *out_file = NULL;
static uint32_t total_samples_written = 0;
static uint32_t frame_counter = 0;

// Генерация стандартного 44-байтового заголовка WAV (PCM, 16-bit, Stereo)
static void write_wav_header(FILE *f, uint32_t data_size) {
    uint8_t header[44];
    memcpy(header + 0, "RIFF", 4);
    uint32_t chunk_size = data_size + 36;
    memcpy(header + 4, &chunk_size, 4);
    memcpy(header + 8, "WAVE", 4);
    memcpy(header + 12, "fmt ", 4);
    uint32_t fmt_size = 16;
    memcpy(header + 16, &fmt_size, 4);
    uint16_t audio_format = 1; // PCM
    memcpy(header + 20, &audio_format, 2);
    uint16_t num_channels = 2; 
    memcpy(header + 22, &num_channels, 2);
    uint32_t sample_rate = 16000;
    memcpy(header + 24, &sample_rate, 4);
    uint32_t byte_rate = 16000 * 2 * 2; 
    memcpy(header + 28, &byte_rate, 4);
    uint16_t block_align = 4; 
    memcpy(header + 32, &block_align, 2);
    uint16_t bits_per_sample = 16;
    memcpy(header + 34, &bits_per_sample, 2);
    memcpy(header + 36, "data", 4);
    memcpy(header + 40, &data_size, 4);

    fseek(f, 0, SEEK_SET);
    fwrite(header, 1, 44, f);
    fseek(f, 0, SEEK_END); 
}

bool wav_writer_start(void) {
    if (out_file) return true;
    
    out_file = fopen("/sdcard/clean_out.wav", "wb");
    if (!out_file) {
        ESP_LOGE(TAG, ">>> FAILED TO OPEN /sdcard/clean_out.wav! Is it open in a media player? <<<");
        return false; 
    }
    
    total_samples_written = 0;
    frame_counter = 0;
    write_wav_header(out_file, 0);
    ESP_LOGI(TAG, ">>> RECORDING STARTED <<<");
    return true;
}

void wav_writer_write(audio_frame_t *frame) {
    if (!out_file) return;

    // Для WAV пишем стерео (дублируем очищенный моно-сигнал в L и R)
    static int16_t stereo_buf[FRAME_SIZE * 2];
    for (int i = 0; i < FRAME_SIZE; i++) {
        stereo_buf[i * 2] = frame->clean[i];
        stereo_buf[i * 2 + 1] = frame->clean[i];
    }

    fwrite(stereo_buf, sizeof(int16_t), FRAME_SIZE * 2, out_file);
    total_samples_written += FRAME_SIZE * 2;
    frame_counter++;

    // Раз в 50 кадров сбрасываем буфер на диск, чтобы при остановке симуляции файл не был битым
    if (frame_counter % 50 == 0) {
        write_wav_header(out_file, total_samples_written * sizeof(int16_t));
        fflush(out_file);
        vTaskDelay(1); // Обязательная пауза для Watchdog
        fsync(fileno(out_file)); 
    }
}

void wav_writer_stop(void) {
    if (out_file) {
        write_wav_header(out_file, total_samples_written * sizeof(int16_t));
        fflush(out_file);
        vTaskDelay(1); 
        fsync(fileno(out_file));
        fclose(out_file);
        out_file = NULL;
        ESP_LOGI(TAG, ">>> RECORDING STOPPED & SAVED <<<");
    }
}