/* Малкото от FreeRTOS/ESP-IDF, което main/glas.c и main/ekran.c ползват, върху pthread. Само за проби на компютър. */
#pragma once
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int esp_err_t; typedef int BaseType_t; typedef uint32_t TickType_t; typedef void *TaskHandle_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_NOT_FOUND 0x105
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(x) ((TickType_t)(x))
#define EXT_RAM_BSS_ATTR
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4
#define ESP_LOGI(t, f, ...) ((void)(getenv("LOG") && fprintf(stderr, "I %s: " f "\n", t, ##__VA_ARGS__)))
#define ESP_LOGW(t, f, ...) fprintf(stderr, "W %s: " f "\n", t, ##__VA_ARGS__)
#define ESP_LOGE(t, f, ...) fprintf(stderr, "E %s: " f "\n", t, ##__VA_ARGS__)
#define ESP_RETURN_ON_ERROR(x, t, ...) do { esp_err_t e_ = (x); if (e_) { ESP_LOGE(t, __VA_ARGS__); return e_; } } while (0)
typedef struct sb *StreamBufferHandle_t; typedef struct qu *QueueHandle_t; typedef pthread_mutex_t *SemaphoreHandle_t;
QueueHandle_t xQueueCreate(int n, size_t r); int xQueueSend(QueueHandle_t, const void *, TickType_t); int xQueueReceive(QueueHandle_t, void *, TickType_t); unsigned uxQueueMessagesWaiting(QueueHandle_t);
StreamBufferHandle_t xStreamBufferCreateWithCaps(size_t n, size_t t, int c); size_t xStreamBufferSend(StreamBufferHandle_t, const void *, size_t, TickType_t); size_t xStreamBufferReceive(StreamBufferHandle_t, void *, size_t, TickType_t); size_t xStreamBufferBytesAvailable(StreamBufferHandle_t); void vStreamBufferDeleteWithCaps(StreamBufferHandle_t);
SemaphoreHandle_t xSemaphoreCreateMutex(void); int xSemaphoreTake(SemaphoreHandle_t, TickType_t); int xSemaphoreGive(SemaphoreHandle_t);
void vTaskDelay(TickType_t); void vTaskDelete(TaskHandle_t); int xTaskCreate(void (*f)(void *), const char *, int, void *, int, void *);
#define xTaskCreatePinnedToCore(f, i, s, x, p, h, c) xTaskCreate(f, i, s, x, p, h)
int64_t esp_timer_get_time(void);
static inline void *heap_caps_malloc(size_t n, int c) { (void)c; return malloc(n); }
static inline void *heap_caps_aligned_alloc(size_t a, size_t n, int c) { (void)c; return aligned_alloc(a, (n + a - 1) / a * a); }
static inline void heap_caps_free(void *p) { free(p); }
typedef struct { size_t size; void *p; } esp_partition_t; typedef int esp_partition_mmap_handle_t;
enum { ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, ESP_PARTITION_MMAP_DATA };
const esp_partition_t *esp_partition_find_first(int, int, const char *); static inline int esp_partition_mmap(const esp_partition_t *d, size_t o, size_t n, int m, const void **p, int *h) { (void)n; (void)m; *h = 0; *p = (char *)d->p + o; return 0; }
static inline int esp_partition_read(const esp_partition_t *d, size_t o, void *b, size_t n) { memcpy(b, (char *)d->p + o, n); return 0; }
typedef int nvs_handle_t; enum { NVS_READONLY, NVS_READWRITE }; static inline int nvs_open(const char *a, int m, int *h) { (void)a; (void)m; *h = 0; return -1; } static inline int nvs_get_str(int h, const char *k, char *v, size_t *n) { (void)h; (void)k; (void)v; (void)n; return -1; } static inline int nvs_set_str(int h, const char *k, const char *v) { (void)h; (void)k; (void)v; return 0; } static inline int nvs_set_i32(int h, const char *k, int32_t v) { (void)h; (void)k; (void)v; return 0; } static inline int nvs_get_i32(int h, const char *k, int32_t *v) { (void)h; (void)k; (void)v; return -1; } static inline int nvs_commit(int h) { return h; } static inline void nvs_close(int h) { (void)h; }
typedef void *i2c_master_bus_handle_t; typedef struct p4a *p4_audio_handle_t; int p4_audio_new(i2c_master_bus_handle_t, p4_audio_handle_t *); static inline uint32_t p4_audio_prazni(void) { return 0; } static inline int p4_audio_reg(p4_audio_handle_t h, int r, int v) { (void)h; (void)r; (void)v; return 0; } int p4_audio_write(p4_audio_handle_t, void *, size_t); int p4_audio_set_volume(p4_audio_handle_t, int); int p4_audio_set_speaker_enabled(p4_audio_handle_t, bool);
