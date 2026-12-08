#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "esp_err.h"
#include "audio_types.h"

// =======================================================================
// API Модуля 1: Ввод и первичная обработка
// =======================================================================

// Инициализация SPI, SD-карты и запуск задачи чтения
esp_err_t audio_input_init(QueueHandle_t queue);

// Возвращает текущий активный источник (чип или SD)
audio_source_t audio_input_get_source(void);

// Возвращает true, если все файлы на SD закончились
bool audio_input_is_finished(void);