idf_component_register(
    SRCS "wav_writer.c" "main.c" "dsp_anc.c" "audio_input.c" "vad.c" "display.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES 
        esp_driver_i2c 
        esp_driver_spi 
        esp_driver_gpio 
        fatfs 
        sdmmc
)