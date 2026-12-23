#include "p4_io_expander_070.h"

#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define PCA9535_ADDRESS_FIRST 0x20
#define PCA9535_ADDRESS_LAST  0x27
#define PCA9535_REG_INPUT     0x00
#define PCA9535_REG_OUTPUT    0x02
#define PCA9535_REG_CONFIG    0x06 /* 1 = input */
#define PCA9535_I2C_SPEED_HZ  400000
#define PCA9535_TIMEOUT_MS    50

#define INT_TASK_STACK        3072
#define INT_TASK_PRIORITY     5
#define INT_RETRY_MS          100   /* after a failed read, INT is still low */
#define MAX_CALLBACKS         4

#define SPK_EN_MASK           ((uint16_t)(1U << P4_EXIO_SPK_EN))
// Board defaults: all inputs except SPK_EN, driven low (speaker off).
#define BOARD_DEFAULT_CONFIG  ((uint16_t)(0xFFFF & ~SPK_EN_MASK))
#define BOARD_DEFAULT_OUTPUT  ((uint16_t)(0xFFFF & ~SPK_EN_MASK))

static const char *TAG = "p4_io_expander";

/*
 * One PCA9535 is shared by the LCD, touch, audio, buzzer, relay and 4G
 * features, so it is a singleton. Output and direction registers are cached
 * and every read-modify-write runs under one mutex.
 *
 * Inputs: the PCA9535 pulls INT low when an input pin changes, until the
 * inputs are read. The ISR wakes int_task, which reads them and calls the
 * callbacks. Any read releases INT, so every read goes through read_inputs(),
 * which collects the changes it sees for int_task.
 */
typedef struct {
    p4_io_expander_input_cb_t cb;
    void *arg;
} callback_t;

static struct {
    i2c_master_dev_handle_t dev;
    SemaphoreHandle_t mutex;
    uint8_t address;
    uint16_t output;
    uint16_t config;
    uint16_t input;       /* last levels read */
    uint16_t changed;     /* input pins changed since int_task last reported */
    TaskHandle_t task;
    volatile uint32_t interrupts;
    callback_t callbacks[MAX_CALLBACKS];
    unsigned callback_count;
} s_exio;

static esp_err_t write_reg16(uint8_t reg, uint16_t value)
{
    const uint8_t data[3] = {reg, value & 0xFF, value >> 8};
    return i2c_master_transmit(s_exio.dev, data, sizeof(data), PCA9535_TIMEOUT_MS);
}

static esp_err_t read_reg16(uint8_t reg, uint16_t *value)
{
    uint8_t data[2];
    esp_err_t err = i2c_master_transmit_receive(s_exio.dev, &reg, 1, data, sizeof(data),
                                                PCA9535_TIMEOUT_MS);
    if (err == ESP_OK) {
        *value = (uint16_t)data[0] | ((uint16_t)data[1] << 8);
    }
    return err;
}

/* Read the input port (releases INT). Call with the mutex held. */
static esp_err_t read_inputs(uint16_t *levels)
{
    esp_err_t err = read_reg16(PCA9535_REG_INPUT, levels);
    if (err == ESP_OK) {
        // Output pins do not drive INT: report input pins only.
        s_exio.changed |= (uint16_t)((*levels ^ s_exio.input) & s_exio.config);
        s_exio.input = *levels;
    }
    return err;
}

/* After a read outside int_task: let it report what that read found. */
static void report_changes(void)
{
    if (s_exio.changed != 0 && s_exio.task != NULL) {
        xTaskNotifyGive(s_exio.task);
    }
}

static void int_isr(void *arg)
{
    (void)arg;
    // Level interrupt: off until int_task has read the inputs.
    gpio_intr_disable(P4_EXIO_INT_GPIO);
    s_exio.interrupts++;
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(s_exio.task, &woken);
    portYIELD_FROM_ISR(woken);
}

static void int_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint16_t levels = 0;
        xSemaphoreTake(s_exio.mutex, portMAX_DELAY);
        esp_err_t err = read_inputs(&levels);
        const uint16_t changed = s_exio.changed;
        s_exio.changed = 0;
        levels = s_exio.input;
        unsigned count = s_exio.callback_count;
        callback_t callbacks[MAX_CALLBACKS];
        memcpy(callbacks, s_exio.callbacks, sizeof(callbacks));
        xSemaphoreGive(s_exio.mutex);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Reading the inputs after INT failed: %s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(INT_RETRY_MS));
        }
        // Still low (a read failed, or an input changed again): fires at once.
        gpio_intr_enable(P4_EXIO_INT_GPIO);
        if (changed != 0) {
            for (unsigned i = 0; i < count; i++) {
                callbacks[i].cb(levels, changed, callbacks[i].arg);
            }
        }
    }
}

static esp_err_t start_interrupt(void)
{
    if (xTaskCreate(int_task, "exio_int", INT_TASK_STACK, NULL, INT_TASK_PRIORITY,
                    &s_exio.task) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = gpio_install_isr_service(0);
    if (err == ESP_ERR_INVALID_STATE) {
        err = ESP_OK;  // already installed by another driver
    }
    if (err == ESP_OK) {
        err = gpio_isr_handler_add(P4_EXIO_INT_GPIO, int_isr, NULL);
    }
    if (err == ESP_OK) {
        // Open-drain INT: the pull-up keeps it high when nothing is pending.
        const gpio_config_t config = {
            .pin_bit_mask = 1ULL << P4_EXIO_INT_GPIO,
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .intr_type = GPIO_INTR_LOW_LEVEL,
        };
        err = gpio_config(&config);
    }
    if (err != ESP_OK) {
        gpio_isr_handler_remove(P4_EXIO_INT_GPIO);
        vTaskDelete(s_exio.task);
        s_exio.task = NULL;
    }
    return err;
}

esp_err_t p4_io_expander_init(i2c_master_bus_handle_t i2c_bus)
{
    if (i2c_bus == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_exio.dev != NULL) {
        return ESP_OK;
    }

    uint8_t address = 0;
    for (uint8_t candidate = PCA9535_ADDRESS_FIRST; candidate <= PCA9535_ADDRESS_LAST;
            candidate++) {
        if (i2c_master_probe(i2c_bus, candidate, PCA9535_TIMEOUT_MS) == ESP_OK) {
            address = candidate;
            break;
        }
    }
    if (address == 0) {
        ESP_LOGE(TAG, "PCA9535 not found at 0x%02X-0x%02X", PCA9535_ADDRESS_FIRST,
                 PCA9535_ADDRESS_LAST);
        return ESP_ERR_NOT_FOUND;
    }

    s_exio.mutex = xSemaphoreCreateMutex();
    if (s_exio.mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = PCA9535_I2C_SPEED_HZ,
    };
    esp_err_t err = i2c_master_bus_add_device(i2c_bus, &dev_config, &s_exio.dev);
    // The PCA9535 is not reset with the ESP32-P4, so after a software reset or
    // a previous firmware it can still drive pins. Log what was left behind,
    // then apply the board defaults: every pin an input (the power-on state),
    // except SPK_EN, which has no pull resistor fitted and would otherwise
    // leave the speaker amplifier's enable floating.
    uint16_t previous_output = 0;
    uint16_t previous_config = 0;
    if (err == ESP_OK) {
        err = read_reg16(PCA9535_REG_OUTPUT, &previous_output);
    }
    if (err == ESP_OK) {
        err = read_reg16(PCA9535_REG_CONFIG, &previous_config);
    }
    if (err == ESP_OK) {
        err = write_reg16(PCA9535_REG_OUTPUT, BOARD_DEFAULT_OUTPUT);
    }
    if (err == ESP_OK) {
        err = write_reg16(PCA9535_REG_CONFIG, BOARD_DEFAULT_CONFIG);
    }
    if (err == ESP_OK) {
        // The starting levels; this read also releases INT.
        err = read_reg16(PCA9535_REG_INPUT, &s_exio.input);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PCA9535 at 0x%02X not responding: %s", address, esp_err_to_name(err));
        if (s_exio.dev != NULL) {
            i2c_master_bus_rm_device(s_exio.dev);
            s_exio.dev = NULL;
        }
        vSemaphoreDelete(s_exio.mutex);
        s_exio.mutex = NULL;
        return err;
    }

    s_exio.address = address;
    s_exio.output = BOARD_DEFAULT_OUTPUT;
    s_exio.config = BOARD_DEFAULT_CONFIG;
    if ((previous_config | SPK_EN_MASK) != 0xFFFF) {
        // Expected after a software reset: this firmware leaves TP_RST driven.
        ESP_LOGI(TAG, "PCA9535 at 0x%02X: outputs 0x%04X (levels 0x%04X) left from before reset; "
                 "board defaults applied",
                 address, (uint16_t)~previous_config, previous_output);
    } else {
        ESP_LOGI(TAG, "PCA9535 at 0x%02X, board defaults applied", address);
    }
    err = start_interrupt();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "INT on GPIO%d not started (%s): no input callbacks", P4_EXIO_INT_GPIO,
                 esp_err_to_name(err));
    }
    return ESP_OK;
}

uint8_t p4_io_expander_get_address(void)
{
    return s_exio.address;
}

esp_err_t p4_io_expander_set_output(uint8_t pin, bool level)
{
    if (pin >= P4_EXIO_PIN_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_exio.dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    const uint16_t mask = (uint16_t)(1U << pin);
    xSemaphoreTake(s_exio.mutex, portMAX_DELAY);
    uint16_t output = level ? (s_exio.output | mask) : (s_exio.output & ~mask);
    esp_err_t err = ESP_OK;
    if (output != s_exio.output) {
        err = write_reg16(PCA9535_REG_OUTPUT, output);
        if (err == ESP_OK) {
            s_exio.output = output;
        }
    }
    // Set the level first, so a pin switched from input never drives a stale value.
    if (err == ESP_OK && (s_exio.config & mask) != 0) {
        uint16_t config = s_exio.config & ~mask;
        err = write_reg16(PCA9535_REG_CONFIG, config);
        if (err == ESP_OK) {
            s_exio.config = config;
        }
    }
    xSemaphoreGive(s_exio.mutex);
    return err;
}

esp_err_t p4_io_expander_set_input(uint8_t pin)
{
    if (pin >= P4_EXIO_PIN_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_exio.dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    const uint16_t mask = (uint16_t)(1U << pin);
    xSemaphoreTake(s_exio.mutex, portMAX_DELAY);
    esp_err_t err = ESP_OK;
    if ((s_exio.config & mask) == 0) {
        uint16_t config = s_exio.config | mask;
        err = write_reg16(PCA9535_REG_CONFIG, config);
        if (err == ESP_OK) {
            s_exio.config = config;
        }
    }
    xSemaphoreGive(s_exio.mutex);
    return err;
}

esp_err_t p4_io_expander_get_level(uint8_t pin, bool *level)
{
    if (pin >= P4_EXIO_PIN_COUNT || level == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_exio.dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint16_t input = 0;
    xSemaphoreTake(s_exio.mutex, portMAX_DELAY);
    esp_err_t err = read_inputs(&input);
    report_changes();
    xSemaphoreGive(s_exio.mutex);
    if (err == ESP_OK) {
        *level = (input & (1U << pin)) != 0;
    }
    return err;
}

esp_err_t p4_io_expander_get_levels(uint16_t *levels)
{
    if (levels == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_exio.dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_exio.mutex, portMAX_DELAY);
    esp_err_t err = read_inputs(levels);
    report_changes();
    xSemaphoreGive(s_exio.mutex);
    return err;
}

esp_err_t p4_io_expander_add_input_callback(p4_io_expander_input_cb_t cb, void *arg)
{
    if (cb == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_exio.dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = ESP_OK;
    xSemaphoreTake(s_exio.mutex, portMAX_DELAY);
    if (s_exio.callback_count < MAX_CALLBACKS) {
        s_exio.callbacks[s_exio.callback_count].cb = cb;
        s_exio.callbacks[s_exio.callback_count].arg = arg;
        s_exio.callback_count++;
    } else {
        err = ESP_ERR_NO_MEM;
    }
    xSemaphoreGive(s_exio.mutex);
    return err;
}

uint32_t p4_io_expander_get_interrupt_count(void)
{
    return s_exio.interrupts;
}
