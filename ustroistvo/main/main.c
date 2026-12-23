#include "esp_heap_caps.h"
#include "esp_log.h"
#include "govori.h"
#include "freertos/task.h"
#include "nvs_flash.h"
static void pamet(const char *k) { ESP_LOGI("pamet", "%s: свободна вътрешна %u KB, най-голямо парче %u KB", k, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) / 1024, (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) / 1024); }
void app_main(void) {
    pamet("старт");
    esp_err_t e = nvs_flash_init(); if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) { ESP_ERROR_CHECK(nvs_flash_erase()); e = nvs_flash_init(); } ESP_ERROR_CHECK(e);
    obn_start();
    const i2c_master_bus_config_t b = {.i2c_port = I2C_NUM_0, .sda_io_num = GPIO_NUM_7, .scl_io_num = GPIO_NUM_8, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true}; i2c_master_bus_handle_t bus; ESP_ERROR_CHECK(i2c_new_master_bus(&b, &bus));
    if (glas_start(bus) != ESP_OK) ESP_LOGE("main", "гласът не тръгна; страницата и екранът ще покажат защо");
    pamet("след гласа"); ekran_start(bus); pamet("след екрана"); mrezha_start(); pamet("след мрежата"); ESP_ERROR_CHECK_WITHOUT_ABORT(stranica_start()); pamet("след страницата"); vTaskDelay(pdMS_TO_TICKS(20000)); pamet("в работа");
}
