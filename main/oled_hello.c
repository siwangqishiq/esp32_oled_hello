#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c.h"
#include "esp_log.h"

#define true 1
#define false 0

#define TAG "I2C_SCAN"
#define I2C_MASTER_NUM      I2C_NUM_0
#define I2C_SDA_IO          41
#define I2C_SCL_IO          42
#define I2C_FREQ_HZ         100000

static esp_err_t i2c_master_init(void) {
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

static void i2c_scan(void){
    ESP_LOGI(TAG, "开始扫描 I2C 总线...");

    uint8_t found = 0;

    for (uint8_t addr = 0x03; addr <= 0x77; addr++) {
        i2c_cmd_handle_t cmd = i2c_cmd_link_create();
        i2c_master_start(cmd);
        i2c_master_write_byte(cmd, (addr << 1) | I2C_MASTER_WRITE, true);
        i2c_master_stop(cmd);
        
        esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, pdMS_TO_TICKS(50));
        i2c_cmd_link_delete(cmd);
        
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "发现设备: 0x%02X", addr);
            found++;
        }
    }//end for addr

    if (found == 0) {
        ESP_LOGE(TAG, "未发现任何 I2C 设备，请检查接线");
    } else {
        ESP_LOGI(TAG, "扫描完成，共发现 %d 个设备", found);
    }
}

void app_main(void){
    ESP_ERROR_CHECK(i2c_master_init());
    vTaskDelay(pdMS_TO_TICKS(100));  // 等待设备上电稳定
    
    while (1) {
        i2c_scan();
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}
