#include "rtos.h"
#include <errno.h>
#include <time.h>
static pthread_mutex_t M = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t C = PTHREAD_COND_INITIALIZER;
struct qu { size_t r; int n, k, g; char *d; }; struct sb { size_t n, k, g; char *d; };
static int chakaj(struct timespec *t) { return t ? pthread_cond_timedwait(&C, &M, t) : pthread_cond_wait(&C, &M); }
static struct timespec *do_(TickType_t t, struct timespec *s) { if (t == portMAX_DELAY) return 0; clock_gettime(CLOCK_REALTIME, s); s->tv_nsec += t % 1000 * 1000000L; s->tv_sec += t / 1000 + s->tv_nsec / 1000000000L; s->tv_nsec %= 1000000000L; return s; }
QueueHandle_t xQueueCreate(int n, size_t r) { struct qu *q = calloc(1, sizeof *q); q->n = n; q->r = r; q->d = malloc(n * r); return q; }
int xQueueSend(QueueHandle_t q, const void *x, TickType_t t) { (void)t; pthread_mutex_lock(&M); int ok = q->k < q->n; if (ok) { memcpy(q->d + (q->g + q->k++) % q->n * q->r, x, q->r); pthread_cond_broadcast(&C); } pthread_mutex_unlock(&M); return ok; }
int xQueueReceive(QueueHandle_t q, void *x, TickType_t t) { struct timespec s, *p = do_(t, &s); pthread_mutex_lock(&M); while (!q->k) if (chakaj(p) == ETIMEDOUT) break; int ok = q->k > 0; if (ok) { memcpy(x, q->d + q->g * q->r, q->r); q->g = (q->g + 1) % q->n; --q->k; } pthread_mutex_unlock(&M); return ok; }
unsigned uxQueueMessagesWaiting(QueueHandle_t q) { pthread_mutex_lock(&M); unsigned k = q->k; pthread_mutex_unlock(&M); return k; }
StreamBufferHandle_t xStreamBufferCreateWithCaps(size_t n, size_t t, int c) { (void)t; (void)c; struct sb *b = calloc(1, sizeof *b); b->n = n; b->d = malloc(n); return b; }
void vStreamBufferDeleteWithCaps(StreamBufferHandle_t b) { free(b->d); free(b); }
size_t xStreamBufferSend(StreamBufferHandle_t b, const void *x, size_t n, TickType_t t) { struct timespec s, *p = do_(t, &s); pthread_mutex_lock(&M); while (b->n - b->k < n) if (chakaj(p) == ETIMEDOUT) break; size_t k = b->n - b->k < n ? b->n - b->k : n; for (size_t i = 0; i < k; ++i) b->d[(b->g + b->k + i) % b->n] = ((const char *)x)[i]; b->k += k; pthread_cond_broadcast(&C); pthread_mutex_unlock(&M); return k; }
size_t xStreamBufferReceive(StreamBufferHandle_t b, void *x, size_t n, TickType_t t) { struct timespec s, *p = do_(t, &s); pthread_mutex_lock(&M); while (!b->k && t) if (chakaj(p) == ETIMEDOUT) break; size_t k = b->k < n ? b->k : n; for (size_t i = 0; i < k; ++i) ((char *)x)[i] = b->d[(b->g + i) % b->n]; b->g = (b->g + k) % b->n; b->k -= k; pthread_cond_broadcast(&C); pthread_mutex_unlock(&M); return k; }
size_t xStreamBufferBytesAvailable(StreamBufferHandle_t b) { pthread_mutex_lock(&M); size_t k = b->k; pthread_mutex_unlock(&M); return k; }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { pthread_mutex_t *m = malloc(sizeof *m); pthread_mutex_init(m, 0); return m; } int xSemaphoreTake(SemaphoreHandle_t m, TickType_t t) { (void)t; return !pthread_mutex_lock(m); } int xSemaphoreGive(SemaphoreHandle_t m) { return !pthread_mutex_unlock(m); }
int rt_bavno; void vTaskDelay(TickType_t t) { int ms = t == 1 && rt_bavno ? rt_bavno : (int)t; struct timespec s = {ms / 1000, ms % 1000 * 1000000L}; nanosleep(&s, 0); }
void vTaskDelete(TaskHandle_t h) { (void)h; pthread_exit(0); }
typedef struct { void (*f)(void *); void *x; } zad; static void *trygni(void *p) { zad z = *(zad *)p; free(p); z.f(z.x); return 0; }
int xTaskCreate(void (*f)(void *), const char *i, int s, void *x, int p, void *h) { (void)i; (void)s; (void)p; (void)h; pthread_t t; pthread_attr_t a; zad *z = malloc(sizeof *z); *z = (zad){f, x}; pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); return !pthread_create(&t, &a, trygni, z); }
int64_t esp_timer_get_time(void) { struct timespec s; clock_gettime(CLOCK_MONOTONIC, &s); return s.tv_sec * 1000000LL + s.tv_nsec / 1000; }
