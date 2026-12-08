#include "display.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "oled";

#define I2C_MASTER_SCL_IO 9
#define I2C_MASTER_SDA_IO 8
#define OLED_ADDR 0x3C

static i2c_master_bus_handle_t bus_handle;
static i2c_master_dev_handle_t dev_handle;

// Полный массив шрифта 5x7 (ASCII 32-90). 
// Если добавить сюда символы >90, они заменятся на пробел, чтобы не было кракозябр.
static const uint8_t Font5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // 32 ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // 33 '!'
    {0x00, 0x07, 0x00, 0x07, 0x00}, // 34 '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // 35 '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // 36 '$'
    {0x23, 0x13, 0x08, 0x64, 0x62}, // 37 '%'
    {0x36, 0x49, 0x55, 0x22, 0x50}, // 38 '&'
    {0x00, 0x05, 0x03, 0x00, 0x00}, // 39 '''
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // 40 '('
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // 41 ')'
    {0x14, 0x08, 0x3E, 0x08, 0x14}, // 42 '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // 43 '+'
    {0x00, 0x50, 0x30, 0x00, 0x00}, // 44 ','
    {0x08, 0x08, 0x08, 0x08, 0x08}, // 45 '-'
    {0x00, 0x60, 0x60, 0x00, 0x00}, // 46 '.'
    {0x20, 0x10, 0x08, 0x04, 0x02}, // 47 '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 48 '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 49 '1'
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 50 '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 51 '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 52 '4'
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 53 '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 54 '6'
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 55 '7'
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 56 '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 57 '9'
    {0x00, 0x36, 0x36, 0x00, 0x00}, // 58 ':'
    {0x00, 0x56, 0x36, 0x00, 0x00}, // 59 ';'
    {0x08, 0x14, 0x22, 0x41, 0x00}, // 60 '<'
    {0x14, 0x14, 0x14, 0x14, 0x14}, // 61 '='
    {0x00, 0x41, 0x22, 0x14, 0x08}, // 62 '>'
    {0x02, 0x01, 0x51, 0x09, 0x06}, // 63 '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // 64 '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // 65 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // 66 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // 67 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // 68 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // 69 'E'
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // 70 'F'
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // 71 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 72 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // 73 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // 74 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // 75 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // 76 'L'
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // 77 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // 78 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 79 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // 80 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 81 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // 82 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31}, // 83 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // 84 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 85 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 86 'V'
    {0x7F, 0x20, 0x18, 0x20, 0x7F}, // 87 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63}, // 88 'X'
    {0x03, 0x04, 0x78, 0x04, 0x03}, // 89 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43}, // 90 'Z'
};

// Отправка команды
static void ssd1306_cmd(uint8_t cmd) {
    uint8_t buf[2] = {0x00, cmd};
    i2c_master_transmit(dev_handle, buf, 2, 100);
}

// Отправка данных
static void ssd1306_data(const uint8_t *data, size_t len) {
    uint8_t buf[129]; 
    buf[0] = 0x40;
    memcpy(&buf[1], data, len);
    i2c_master_transmit(dev_handle, buf, len + 1, 100);
}

static void ssd1306_clear(void) {
    uint8_t zero[128] = {0};
    for (int page = 0; page < 8; page++) {
        ssd1306_cmd(0xB0 + page);
        ssd1306_cmd(0x00);
        ssd1306_cmd(0x10);
        ssd1306_data(zero, 128);
    }
}

// Отрисовка строки. Если символ выходит за пределы словаря - заменяем на пробел.
static void ssd1306_draw_string(int page, int col, const char *str) {
    ssd1306_cmd(0xB0 + page);
    ssd1306_cmd(col & 0x0F);
    ssd1306_cmd(0x10 | ((col >> 4) & 0x0F));
    
    while (*str) {
        char c = *str++;
        if (c < 32 || c > 90) c = 32; 
        
        const uint8_t *char_data = Font5x7[c - 32];
        ssd1306_data(char_data, 5);
        uint8_t space = 0x00;
        ssd1306_data(&space, 1);
    }
}

void display_init(void) {
    ESP_LOGI(TAG, "Initializing I2C");
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus_handle));
    
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OLED_ADDR,
        .scl_speed_hz = 100000, // 100 кГц для стабильности в Wokwi
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_cfg, &dev_handle));

    vTaskDelay(pdMS_TO_TICKS(100));
    // Стандартная инициализация SSD1306
    ssd1306_cmd(0xAE); ssd1306_cmd(0xD5); ssd1306_cmd(0x80);
    ssd1306_cmd(0xA8); ssd1306_cmd(0x3F); ssd1306_cmd(0xD3); ssd1306_cmd(0x00);
    ssd1306_cmd(0x40); ssd1306_cmd(0x8D); ssd1306_cmd(0x14); ssd1306_cmd(0x20); ssd1306_cmd(0x00);
    ssd1306_cmd(0xA1); ssd1306_cmd(0xC8); ssd1306_cmd(0xDA); ssd1306_cmd(0x12);
    ssd1306_cmd(0x81); ssd1306_cmd(0xCF); ssd1306_cmd(0xD9); ssd1306_cmd(0xF1);
    ssd1306_cmd(0xDB); ssd1306_cmd(0x40); ssd1306_cmd(0xA4); ssd1306_cmd(0xA6); ssd1306_cmd(0xAF);

    ssd1306_clear();
    ssd1306_draw_string(0, 0, "SYSTEM READY");
}

// Задача обновления дисплея. Слушает очередь и обновляет экран, не тормозя DSP.
static void task_display(void *arg) {
    QueueHandle_t q = (QueueHandle_t)arg;
    disp_msg_t msg;
    
    while (1) {
        if (xQueueReceive(q, &msg, portMAX_DELAY) == pdTRUE) {
            ssd1306_clear();
            char buf[32];

            if (msg.event == DISP_EVT_SD_START) {
                ssd1306_draw_string(0, 0, ">>> RECORDING");
                ssd1306_draw_string(2, 0, ">>> STARTED <<<");
            } 
            else if (msg.event == DISP_EVT_SD_STOP) {
                ssd1306_draw_string(0, 0, ">>> RECORDING");
                ssd1306_draw_string(2, 0, ">>> STOPPED <<<");
                ssd1306_draw_string(4, 0, ">>> SAVED! <<<");
            } 
            else if (msg.event == DISP_EVT_CHIP_MODE) {
                if (msg.is_speech) {
                    ssd1306_draw_string(0, 0, "MODE: SPEECH");
                } else {
                    ssd1306_draw_string(0, 0, "MODE: NOISE");
                }

                snprintf(buf, sizeof(buf), "W0: %.2f", msg.w0);
                ssd1306_draw_string(2, 0, buf);

                snprintf(buf, sizeof(buf), "RMS: %d", msg.rms);
                ssd1306_draw_string(4, 0, buf);
            }
        }
    }
}

void display_task_start(QueueHandle_t queue) {
    xTaskCreatePinnedToCore(task_display, "display_task", 4096, queue, 3, NULL, 0);
}