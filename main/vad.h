#pragma once
#include <stdbool.h>
#include "audio_types.h"

// Детектор речевой активности (VAD) на основе энергии сигнала
bool vad_is_speech(audio_frame_t *frame);