#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// События для дисплея
typedef enum {
    DISP_EVT_CHIP_MODE, // Обновление данных в режиме чипа
    DISP_EVT_SD_START,  // Началась запись
    DISP_EVT_SD_STOP    // Запись завершена
} disp_event_t;

// Сообщение, передаваемое через очередь в задачу дисплея
typedef struct {
    disp_event_t event;
    bool is_speech;
    float w0;
    int rms;
} disp_msg_t;

void display_init(void);
void display_task_start(QueueHandle_t queue);