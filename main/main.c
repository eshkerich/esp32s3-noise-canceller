#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"

#include "config.h"
#include "audio_types.h"
#include "audio_input.h"
#include "dsp_anc.h"
#include "display.h"

static const char *TAG = "main";

void app_main(void) {
    ESP_LOGI(TAG, "=== ANC System Booting ===");

    // 1. Создаем очереди
    // raw_queue - для аудиоданных от микрофонов к DSP
    // disp_queue - для сообщений от DSP к дисплею (чтобы не блокировать математику)
    QueueHandle_t raw_queue = xQueueCreate(AUDIO_QUEUE_LEN, sizeof(audio_frame_t));
    QueueHandle_t disp_queue = xQueueCreate(5, sizeof(disp_msg_t)); 

    if (!raw_queue || !disp_queue) {
        ESP_LOGE(TAG, "cannot create queues");
        return;
    }

    // 2. Инициализация модуля вывода (дисплей)
    display_init();
    display_task_start(disp_queue); 

    // 3. Инициализация модуля ввода
    if (audio_input_init(raw_queue) != ESP_OK) return;

    // 4. Инициализация и запуск модуля DSP
    if (dsp_anc_init(raw_queue, disp_queue) != ESP_OK) return;

    // Главная задача выполнила свою роль и уходит в сон.
    // Вся работа происходит в задачах audio_in, dsp_anc и display_task.
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}