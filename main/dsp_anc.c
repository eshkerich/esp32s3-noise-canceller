#include "dsp_anc.h"
#include "audio_types.h"
#include "config.h"
#include "vad.h"
#include "wav_writer.h"
#include "audio_input.h"
#include "display.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <math.h>

static const char *TAG = "dsp_anc";

// Длина фильтра. 128 отсчетов при 16 кГц покрывают задержку до 8 мс. 
#define FILTER_LEN 128       
#define MU 0.05f            // Шаг адаптации. Больше - быстрее учится, но может шуметь.
#define EPSILON 1e-6f       // Защита от деления на ноль
#define LEAKAGE 0.0001f     // Утечка (Leaky NLMS) для защиты весов от бесконечного роста
#define MAX_WEIGHT_LIMIT 5.0f // Порог, выше которого считаем, что фильтр "слетел"

static QueueHandle_t s_in_queue;
static QueueHandle_t s_disp_queue;
static float w[FILTER_LEN];          
static float x_buf[FILTER_LEN];      
static int x_idx = 0; 

float dsp_get_w0(void) {
    return w[0];
}

// Обновление светодиодов в зависимости от состояния
static void update_leds(bool is_speech, bool is_diverged) {
    if (is_diverged) {
        // АВАРИЯ: горит только красный
        gpio_set_level(PIN_LED_RED, 1);
        gpio_set_level(PIN_LED_YELLOW, 0);
        gpio_set_level(PIN_LED_GREEN, 0);
    } else if (is_speech) {
        // РЕЧЬ: горит желтый (фильтр заморожен)
        gpio_set_level(PIN_LED_RED, 0);
        gpio_set_level(PIN_LED_YELLOW, 1);
        gpio_set_level(PIN_LED_GREEN, 0);
    } else {
        // НОРМА: горит зеленый (шум вычитается)
        gpio_set_level(PIN_LED_RED, 0);
        gpio_set_level(PIN_LED_YELLOW, 0);
        gpio_set_level(PIN_LED_GREEN, 1);
    }
}

// Основной цикл обработки сигнала
static void task_dsp(void *arg) {
    ESP_LOGI(TAG, "task_dsp started (Leaky NLMS + Simple VAD)");
    audio_frame_t frame;
    
    static int chip_log_counter = 0;
    bool is_sd_mode = false;
    int sd_start_delay = 0;
    disp_msg_t dmsg;

    // Настройка пинов светодиодов
    gpio_config_t io_out = {
        .pin_bit_mask = (1ULL << PIN_LED_GREEN) | (1ULL << PIN_LED_YELLOW) | (1ULL << PIN_LED_RED),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io_out);
    update_leds(false, false); // При старте зажигаем зеленый

    while (1) {
        if (xQueueReceive(s_in_queue, &frame, portMAX_DELAY) == pdTRUE) {
            
            audio_source_t current_source = audio_input_get_source();

            // Если файлы на SD закончились - останавливаем запись
            if (current_source == SOURCE_SD && audio_input_is_finished()) {
                if (is_sd_mode) {
                    wav_writer_stop();
                    is_sd_mode = false;
                    ESP_LOGI(TAG, ">>> ALL FILES FINISHED. RECORDING STOPPED. <<<");
                    
                    dmsg.event = DISP_EVT_SD_STOP;
                    xQueueSend(s_disp_queue, &dmsg, 0);
                }
            }

            // Проверяем, есть ли речь
            bool is_speech = vad_is_speech(&frame);
            
            // Проверка на расходимость фильтра
            float max_w = 0;
            for(int j=0; j<FILTER_LEN; j++) {
                if (fabsf(w[j]) > max_w) max_w = fabsf(w[j]);
            }
            bool is_diverged = (max_w > MAX_WEIGHT_LIMIT);

            if (is_diverged) {
                // Если фильтр "слетел", сбрасываем веса в ноль
                ESP_LOGE(TAG, "DIVERGENCE DETECTED! Resetting weights.");
                memset(w, 0, sizeof(w));
                is_diverged = false; // Сбрасываем флаг, чтобы система продолжила работу
            }

            // Если режим изменился — сбрасываем историю фильтра
            static mic_mode_t last_frame_mode = MIC_MODE_SPEECH;
            if (frame.mode != last_frame_mode) {
                memset(x_buf, 0, sizeof(x_buf));
                x_idx = 0;
                last_frame_mode = frame.mode;
                //ESP_LOGI(TAG, "DSP: Mode changed, clearing filter history.");
            }

            // --- АЛГОРИТМ LEAKY NLMS ---
            for (int i = 0; i < FRAME_SIZE; i++) {
                x_buf[x_idx] = (float)frame.ref[i];
                
                float y = 0.0f;
                float energy = EPSILON; 
                
                // Вычисляем выход фильтра и норму вектора
                for (int j = 0; j < FILTER_LEN; j++) {
                    int buf_pos = (x_idx - j) & (FILTER_LEN - 1);
                    y += w[j] * x_buf[buf_pos];
                    energy += x_buf[buf_pos] * x_buf[buf_pos];
                }

                float clean = (float)frame.mix[i] - y;

                // Обновляем веса ТОЛЬКО когда нет речи (защита голоса)
                if (!is_speech) {
                    float step = MU * clean / energy;
                    for (int j = 0; j < FILTER_LEN; j++) {
                        int buf_pos = (x_idx - j) & (FILTER_LEN - 1);
                        w[j] = (1.0f - MU * LEAKAGE) * w[j] + step * x_buf[buf_pos];
                    }
                }

                // Ограничение клиппинга
                if (clean > 30000.0f) clean = 30000.0f;
                if (clean < -30000.0f) clean = -30000.0f;
                frame.clean[i] = (int16_t)clean;

                x_idx = (x_idx + 1) & (FILTER_LEN - 1);
            }

            // --- ЛОГИКА ВЫВОДА И ИНДИКАЦИИ ---
            if (current_source == SOURCE_SD && !audio_input_is_finished()) {
                if (!is_sd_mode) {
                    is_sd_mode = true;
                    sd_start_delay = 5; // Пропускаем 5 кадров, чтобы мусор не попал в файл
                    
                    dmsg.event = DISP_EVT_SD_START;
                    xQueueSend(s_disp_queue, &dmsg, 0);
                }

                if (sd_start_delay > 0) {
                    sd_start_delay--;
                } else {
                    wav_writer_start();
                    wav_writer_write(&frame);
                }

                if (frame.seq % 100 == 0) {
                    ESP_LOGI(TAG, "SD Mode | Frame %lu | Mix: %d | Clean: %d | W0: %.2f | Speech: %d", 
                             (unsigned long)frame.seq, (int)frame.mix[0], (int)frame.clean[0], w[0], (int)is_speech);
                }
                
                // В режиме записи всегда горит зеленый (система занята)
                update_leds(false, false);

            } else if (current_source == SOURCE_CHIP) {
                if (is_sd_mode) {
                    wav_writer_stop();
                    is_sd_mode = false;
                    
                    dmsg.event = DISP_EVT_SD_STOP;
                    xQueueSend(s_disp_queue, &dmsg, 0);
                }
                
                if (chip_log_counter++ % 5 == 0) {
                    float sum_mix = 0, sum_clean = 0;
                    for(int i = 0; i < FRAME_SIZE; i++) {
                        sum_mix += (float)frame.mix[i] * frame.mix[i];
                        sum_clean += (float)frame.clean[i] * frame.clean[i];
                    }
                    float rms_mix = sqrtf(sum_mix / FRAME_SIZE);
                    float rms_clean = sqrtf(sum_clean / FRAME_SIZE);
                    if (isnan(rms_clean)) rms_clean = 0;
                    if (isnan(rms_mix)) rms_mix = 0;

                    ESP_LOGI(TAG, "CHIP Mode | Frame %lu | Mix: %d | Clean: %d | W0: %.2f | Speech: %d", 
                             (unsigned long)frame.seq, (int)rms_mix, (int)rms_clean, w[0], (int)is_speech);

                    dmsg.event = DISP_EVT_CHIP_MODE;
                    dmsg.is_speech = is_speech;
                    dmsg.w0 = w[0];
                    dmsg.rms = (int)rms_clean;
                    xQueueSend(s_disp_queue, &dmsg, 0);
                }
                
                // Обновляем светодиоды
                update_leds(is_speech, is_diverged);
            }
            
            // Отдаем процессор другим задачам (чтобы не сработал Watchdog)
            vTaskDelay(1); 
        }
    }
}

esp_err_t dsp_anc_init(QueueHandle_t in_queue, QueueHandle_t disp_queue) {
    s_in_queue = in_queue;
    s_disp_queue = disp_queue;
    memset(w, 0, sizeof(w));
    memset(x_buf, 0, sizeof(x_buf));
    x_idx = 0;
    BaseType_t ok = xTaskCreatePinnedToCore(
        task_dsp, "dsp_anc", TASK_STACK_SIZE, NULL, 6, NULL, 1);
    return ok == pdPASS ? ESP_OK : ESP_FAIL;
}