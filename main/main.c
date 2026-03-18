#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c.h"
#include "esp_log.h"

#define true 1
#define false 0

#define TAG "OLED"
#define I2C_MASTER_NUM      I2C_NUM_0
#define I2C_SDA_IO          41
#define I2C_SCL_IO          42
#define I2C_FREQ_HZ         400000

#define OLED_ADDR           0x3C
#define OLED_WIDTH          128
#define OLED_HEIGHT         64

// 颜色区域定义（行数）
#define YELLOW_ZONE_ROWS    16      // 顶部黄色区域
#define GREEN_ZONE_ROWS     48      // 底部绿色区域

#define OLED_CMD            0x00
#define OLED_DATA           0x40

static uint8_t oled_buffer[OLED_WIDTH * OLED_HEIGHT / 8];

static esp_err_t i2c_init(void) {
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA_IO,
        .scl_io_num = I2C_SCL_IO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQ_HZ,
    };

    ESP_ERROR_CHECK(i2c_param_config(I2C_MASTER_NUM, &conf));
    ESP_ERROR_CHECK(i2c_driver_install(I2C_MASTER_NUM, conf.mode, 0, 0, 0));
    return ESP_OK;
}

static esp_err_t oled_cmd(uint8_t cmd) {
    uint8_t data[2] = {OLED_CMD, cmd};
    return i2c_master_write_to_device(I2C_MASTER_NUM, OLED_ADDR, 
                                       data, 2, pdMS_TO_TICKS(100));
}

// 发送数据
static esp_err_t oled_data(uint8_t *data, size_t len) {
    uint8_t *buf = malloc(len + 1);
    if (!buf) return ESP_ERR_NO_MEM;
    buf[0] = OLED_DATA;
    memcpy(buf + 1, data, len);
    esp_err_t ret = i2c_master_write_to_device(
                            I2C_MASTER_NUM, OLED_ADDR,
                            buf, len + 1, pdMS_TO_TICKS(100));
    free(buf);
    return ret;
}

//
static void oled_init(void) {
    uint8_t cmds[] = {
        0xAE,           // 关显示
        0xD5, 0x80,     // 时钟
        0xA8, 0x3F,     // 复用率 (0x3F=64行, 0x1F=32行)
        0xD3, 0x00,     // 偏移
        0x40,           // 起始行
        0x8D, 0x14,     // 电荷泵
        0x20, 0x00,     // 水平寻址
        0xA1,           // 段重映射
        0xC8,           // COM扫描方向
        0xDA, 0x12,     // COM配置
        0x81, 0xCF,     // 对比度
        0xD9, 0xF1,     // 预充电
        0xDB, 0x40,     // VCOMH
        0xA4,           // 全局显示
        0xA6,           // 正常显示
        0xAF            // 开显示
    };
    
    for (int i = 0; i < sizeof(cmds); i++) {
        oled_cmd(cmds[i]);
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    ESP_LOGI(TAG, "双色OLED初始化完成(黄 + 绿)");
}

// 刷新缓冲区到屏幕
static void oled_refresh(void) {
    for (uint8_t page = 0; page < OLED_HEIGHT / 8; page++) {
        oled_cmd(0xB0 + page);
        oled_cmd(0x00);
        oled_cmd(0x10);
        oled_data(&oled_buffer[page * OLED_WIDTH], OLED_WIDTH);
    }//end for i
}

// 清屏
static void oled_clear(void) {
    memset(oled_buffer, 0, sizeof(oled_buffer));
    oled_refresh();
}

// 全屏点亮测试
static void oled_fill(uint8_t pattern) {
    memset(oled_buffer, pattern, sizeof(oled_buffer));
    oled_refresh();
}

// 填充指定行范围
static void oled_fill_rows(uint8_t start_row, uint8_t end_row, uint8_t pattern) {
    for (int y = start_row; y < end_row && y < OLED_HEIGHT; y++) {
        for (int x = 0; x < OLED_WIDTH; x++) {
            if (pattern) {
                oled_buffer[x + (y / 8) * OLED_WIDTH] |= (1 << (y % 8));
            } else {
                oled_buffer[x + (y / 8) * OLED_WIDTH] &= ~(1 << (y % 8));
            }
        }//end for x
    }//end for y
    oled_refresh();
}

// 绘制像素
static void oled_pixel(uint8_t x, uint8_t y, uint8_t on) {
    if (x >= OLED_WIDTH || y >= OLED_HEIGHT) return;
    if (on) {
        oled_buffer[x + (y / 8) * OLED_WIDTH] |= (1 << (y % 8));
    } else {
        oled_buffer[x + (y / 8) * OLED_WIDTH] &= ~(1 << (y % 8));
    }
}

// 8x8 字体
static const uint8_t font_8x8[][8] = {
    {'H', 0x7F, 0x08, 0x08, 0x08, 0x7F, 0x00, 0x00},
    {'E', 0x7F, 0x49, 0x49, 0x49, 0x41, 0x00, 0x00},
    {'L', 0x7F, 0x40, 0x40, 0x40, 0x40, 0x00, 0x00},
    {'O', 0x3E, 0x41, 0x41, 0x41, 0x3E, 0x00, 0x00},
    {'Y', 0x07, 0x08, 0x70, 0x08, 0x07, 0x00, 0x00},
    {'G', 0x3E, 0x41, 0x49, 0x49, 0x7A, 0x00, 0x00},
};

// 显示字符（8x8）
static void oled_char(uint8_t x, uint8_t y, char c) {
    const uint8_t *char_data = NULL;
    for (int i = 0; i < sizeof(font_8x8)/9; i++) {
        if (font_8x8[i][0] == c) {
            char_data = &font_8x8[i][1];
            break;
        }
    }
    if (!char_data) return;
    
    uint8_t page = y / 8;
    oled_cmd(0xB0 + page);
    oled_cmd(0x00 + ((x) & 0x0F));
    oled_cmd(0x10 + ((x) >> 4));
    oled_data((uint8_t*)char_data, 8);
}

void draw_text(uint8_t offset){
    oled_char(offset + 0, 16, 'H');
    oled_char(offset + 8, 16, 'E');
    oled_char(offset + 16, 16, 'L');
    oled_char(offset + 24, 16, 'L');
    oled_char(offset + 32, 16, 'O');
}

void app_main(void){
    ESP_ERROR_CHECK(i2c_init());
    vTaskDelay(pdMS_TO_TICKS(100));
    
    oled_init();
    oled_clear();
    
    ESP_LOGI(TAG, "开始测试...");
    
    
    ESP_LOGI(TAG, "=== 双色 OLED 测试 ===");
    ESP_LOGI(TAG, "行 0-15: 黄色区域");
    ESP_LOGI(TAG, "行 16-63: 绿色区域");
    
    // 测试 1: 分别点亮两个颜色区域
    oled_clear();
    
    // 黄色区域全亮（顶部 16 行 = 2 个 page）
    oled_fill_rows(0, 16, 0xFF);
    vTaskDelay(pdMS_TO_TICKS(2000));
    
    // 绿色区域全亮（底部 48 行 = 6 个 page）
    oled_clear();
    oled_fill_rows(16, 64, 0xFF);
    vTaskDelay(pdMS_TO_TICKS(2000));
    
    // 测试 2: 显示文字在黄色区域
    oled_clear();
    oled_char(0, 0, 'H');
    oled_char(8, 0, 'E');
    oled_char(16, 0, 'L');
    oled_char(24, 0, 'L');
    oled_char(32, 0, 'O');
    vTaskDelay(pdMS_TO_TICKS(2000));
    
    // 测试 3: 显示文字在绿色区域
    oled_clear();

    oled_char(0, 16, 'H');
    oled_char(8, 16, 'E');
    oled_char(16, 16, 'L');
    oled_char(24, 16, 'L');
    oled_char(32, 16, 'O');
    vTaskDelay(pdMS_TO_TICKS(2000));
    
    ESP_LOGI(TAG, "测试完成 - 这是正常的双色 OLED");
    int x = 0;
    while (1) {
        oled_refresh();

        x+= 2;
        draw_text(x);
        if(x >= OLED_WIDTH){
            x = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }//end while
}
