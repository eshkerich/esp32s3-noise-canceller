#pragma once
#include "audio_types.h"
#include <stdbool.h>

// Старт записи (создает файл и пишет заголовок)
bool wav_writer_start(void); 

// Добавление кадра в файл
void wav_writer_write(audio_frame_t *frame);

// Финализация файла (обновляет заголовок и закрывает)
void wav_writer_stop(void);