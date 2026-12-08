#include "vad.h"
#include "esp_log.h"

// Порог энергии. RMS шума ~6000, энергия = 6000^2 = 36,000,000.
// Ставим порог 50,000,000 (RMS ~7000), чтобы реагировать только на громкую речь.
// Если поставить слишком низко, фильтр будет замораживаться от обычного шума.
#define VAD_THRESHOLD 50000000.0f 

bool vad_is_speech(audio_frame_t *frame) {
    float energy = 0;
    
    // Считаем энергию "грязного" сигнала (mix), так как в clean речи может уже не быть
    for (int i = 0; i < FRAME_SIZE; i++) {
        energy += (float)frame->mix[i] * frame->mix[i];
    }
    energy = energy / FRAME_SIZE; 
    
    return (energy > VAD_THRESHOLD);
}