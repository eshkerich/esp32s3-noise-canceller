#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "esp_err.h"

// Инициализация DSP. Принимает очередь входящих кадров и очередь для сообщений дисплею.
esp_err_t dsp_anc_init(QueueHandle_t in_queue, QueueHandle_t disp_queue);

// Возвращает текущий вес первого коэффициента (для отладки/дисплея)
float dsp_get_w0(void);