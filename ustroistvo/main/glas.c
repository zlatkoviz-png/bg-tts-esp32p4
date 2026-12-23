/* Текст → звук. Синтезът върви на ядро 1, говорителят се храни от ядро 0 през буфер в PSRAM. */
#include "govori.h"
#include <math.h>
#include <string.h>
#include "bg_tekst.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "p4_audio.h"
#include "saanotts_stream.h"
#define PR_PAMET EXT_RAM_BSS_ATTR
#include "../../chip/preobr.h"
#include "../../chip/sila.h"
#include "../../chip/ton.h"
static const char *TAG = "glas";
#define MAX_ZV 700
#define BUF_B (48000 * 4 * 5)                                                                     /* 5 s напред */
#define PREDI_B (48000 * 4 * 35 / 100)                                                            /* 0,35 s, преди да тръгне говорителят */
typedef struct { char *t; size_t n; StreamBufferHandle_t pot; uint32_t pok; int64_t ot; } rab;
static struct { p4_audio_handle_t zv; saan_weights w; float sv; void *arena; size_t arena_n; bg_tekst *tx, *tp; QueueHandle_t q; StreamBufferHandle_t b; SemaphoreHandle_t m, mp; int64_t ot; glas_sast s; _Atomic uint32_t pok, rab_pok, chisto; _Atomic int tih, rabotq, potok_kraj, iska_sila, chete; } G;                 /* rabotq: 1 = към говорителя, 2 = към браузъра; chisto = за кое „пок“ буферът е изпразнен */
#define ZAKL(...) do { xSemaphoreTake(G.m, portMAX_DELAY); __VA_ARGS__; xSemaphoreGive(G.m); } while (0)

/* целият дял или началото му в PSRAM: направо от флаша не може над 16 MB, а и е бавно; *n = 0 → целият дял */
static void *danni(const char *ime, size_t ot, size_t *n) {
    const esp_partition_t *d = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, ime); if (!d) { ESP_LOGE(TAG, "няма дял %s", ime); return 0; }
    if (!*n) *n = d->size; if (ot + *n > d->size) return 0; void *p = heap_caps_aligned_alloc(64, *n, MALLOC_CAP_SPIRAM); if (p && esp_partition_read(d, ot, p, *n)) { heap_caps_free(p); p = 0; } return p;
}
static void izprati(StreamBufferHandle_t b, const void *p, size_t n, uint32_t pok) { const uint8_t *q = p; while (n && pok == G.pok) { size_t k = xStreamBufferSend(b, q, n, pdMS_TO_TICKS(100)); q += k; n -= k; } }
static void tishina(const rab *r, int ms) { static int16_t z[960] = {0}; int n = r->pot ? 22050 * 2 * ms / 1000 & ~1 : 48000 * 4 * ms / 1000 & ~3; while (n > 0) { int k = n > (int)sizeof z ? (int)sizeof z : n; izprati(r->pot ? r->pot : G.b, z, k, r->pok); n -= k; } }

static ton_nastr TON;
static int ton_ot(const char *q, ton_nastr *t) { ton_nastr n = {0}; if (sscanf(q, "%f,%f,%f,%f,%f,%f,%d", &n.nisko, &n.f, &n.g, &n.q, &n.vf, &n.vg, &n.kanali) != 7 || !(n.nisko >= 0 && n.nisko <= 2000 && n.f >= 0 && n.f <= 20000 && fabsf(n.g) <= 24 && n.q >= 0 && n.q <= 20 && n.vf >= 0 && n.vf <= 20000 && fabsf(n.vg) <= 24) || n.kanali < 0 || n.kanali > 3) return 0; *t = n; return 1; }
static void sintez(void *x) {
    static EXT_RAM_BSS_ATTR int32_t id[MAX_ZV]; static EXT_RAM_BSS_ATTR char pro[1200]; static EXT_RAM_BSS_ATTR float p48[SAAN_CHUNK * SAAN_HOP * 320 / 147 + 8]; static EXT_RAM_BSS_ATTR float ps[SAAN_CHUNK * SAAN_HOP * 320 / 147 + 8 + OGR_B]; static EXT_RAM_BSS_ATTR int16_t o[2 * (SAAN_CHUNK * SAAN_HOP * 320 / 147 + 8 + OGR_B)]; static pr_syst rs; static ogr_syst os; static ton_syst ts; ton_nastr tn = {0}; rab r;
    for (;;) {
        xQueueReceive(G.q, &r, portMAX_DELAY); if (r.pok != G.pok) { free(r.t); if (r.pot) G.potok_kraj = 1; continue; }
        G.rab_pok = r.pok; G.rabotq = r.pot ? 2 : 1; while (!r.pot && G.chisto != r.pok && r.pok == G.pok) vTaskDelay(1);     /* старият звук първо се изчиства */
        ZAKL(G.ot = r.ot; G.s.govori = 1; G.s.parcheta = G.s.zvuci = G.s.prekysvaniq = 0; G.s.parvi_ms = -1; G.s.sek_zvuk = G.s.sek_smqtane = 0; G.s.greshka[0] = 0);
        bg_podai(G.tx, r.t, r.n); int n; pr_nulirai(&rs); ogr_nulirai(&os); ZAKL(tn = TON); ton_nachalo(&ts, &tn, 48000); const float kl = tn.kanali == 2 ? 0 : 32767.f, kd = tn.kanali == 1 ? 0 : tn.kanali == 3 ? -32767.f : 32767.f;
        while (r.pok == G.pok) {
            int64_t t0 = esp_timer_get_time(); n = bg_sledva(G.tx, id, MAX_ZV, pro, sizeof pro); if (n <= 0) break;
            ZAKL(strlcpy(G.s.prochit, pro, sizeof G.s.prochit); ++G.s.parcheta; G.s.zvuci += n; if (G.tx->prelqlo) strlcpy(G.s.greshka, "абзацът е твърде дълъг след изписване на числата", sizeof G.s.greshka));
            size_t nuzhna = saan_stream_arena_peak(n); if (nuzhna > G.arena_n) { void *a = heap_caps_aligned_alloc(16, nuzhna + 4096, MALLOC_CAP_SPIRAM); if (!a) { ZAKL(strlcpy(G.s.greshka, "няма памет", sizeof G.s.greshka)); break; } heap_caps_free(G.arena); G.arena = a; G.arena_n = nuzhna + 4096; ESP_LOGW(TAG, "работната памет е преместена в PSRAM: %u байта", (unsigned)G.arena_n); }
            saan_arena a; saan_stream st; const float *p; int32_t m = 0; saan_arena_init(&a, G.arena, G.arena_n); saan_status s = saan_stream_init(&st, &G.w, &a, id, n, G.sv); int64_t sm = esp_timer_get_time() - t0; float sek = 0;
            while (s == SAAN_OK && r.pok == G.pok) {
                t0 = esp_timer_get_time(); s = saan_stream_pull_ptr(&st, &p, &m); if (s != SAAN_OK || m <= 0) { sm += esp_timer_get_time() - t0; break; } int k = m * SAAN_HOP; sek += k / 22050.f;
                if (r.pot) { for (int i = 0; i < k; ++i) { float v = p[i] * 32767.f; o[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)lrintf(v); } sm += esp_timer_get_time() - t0; izprati(r.pot, o, k * 2, r.pok); }
                else { int q = pr_mini(&rs, p, k, p48); ton_mini(&ts, p48, q); q = ogr_mini(&os, p48, q, ps); for (int i = 0; i < q; ++i) o[2 * i] = (int16_t)lrintf(ps[i] * kl), o[2 * i + 1] = (int16_t)lrintf(ps[i] * kd);          /* ограничителят пази под 0,97 */ sm += esp_timer_get_time() - t0; izprati(G.b, o, q * 4, r.pok); }
                if (r.pot) ZAKL(if (G.s.parvi_ms < 0) G.s.parvi_ms = (int)((esp_timer_get_time() - r.ot) / 1000)); vTaskDelay(1);        /* без почивка за 5 s стражът рестартира устройството */
            }
            ZAKL(G.s.sek_zvuk += sek; G.s.sek_smqtane += sm / 1e6f; G.s.pamet_nuzhna = (int)a.peak; if (s != SAAN_OK) snprintf(G.s.greshka, sizeof G.s.greshka, "синтез: %s", saan_strerror(s)));
            ESP_LOGI(TAG, "%.2f s звук за %.2f s (%.2f от реалното време), %d звука, памет %u", sek, sm / 1e6, sek > 0 ? sm / 1e6 / sek : 0, n, (unsigned)a.peak);
            tishina(&r, 200); vTaskDelay(1);
        }
        free(r.t); if (r.pot) G.potok_kraj = 1; G.rabotq = 0; if (r.pot) ZAKL(G.s.govori = 0);
    }
}
static void govoritel(void *x) {                                                                  /* пуска усилвателя само докато има звук, иначе се чува шум */
    static int16_t d[960]; int pusnat = 0, zapisi = 0; uint32_t pr0 = 0; uint32_t pok = 0; int sila = -1;
    for (;;) {
        if (G.iska_sila != sila) { sila = G.iska_sila; p4_audio_set_volume(G.zv, sila); }
        if (pok != G.pok) { uint32_t n = G.pok; while (G.rabotq == 1 && (int32_t)(G.rab_pok - n) < 0) xStreamBufferReceive(G.b, d, sizeof d, pdMS_TO_TICKS(10)); while (xStreamBufferReceive(G.b, d, sizeof d, 0)); G.chisto = pok = n; }
        size_t ima = xStreamBufferBytesAvailable(G.b);
        if (!pusnat) { if (ima >= PREDI_B || (ima && G.rabotq != 1)) { p4_audio_set_speaker_enabled(G.zv, !G.tih); vTaskDelay(pdMS_TO_TICKS(20)); pusnat = 1; zapisi = 0; } else { if (!ima && !G.rabotq && !uxQueueMessagesWaiting(G.q)) ZAKL(if (!G.rabotq) G.s.govori = 0); vTaskDelay(pdMS_TO_TICKS(10)); continue; } }
        size_t k = xStreamBufferReceive(G.b, d, sizeof d, pdMS_TO_TICKS(20)) & ~3u;
        if (k) { if (pok == G.pok) { if (G.rabotq != 2) ZAKL(if (G.s.parvi_ms < 0) G.s.parvi_ms = (int)((esp_timer_get_time() - G.ot) / 1000)); p4_audio_write(G.zv, d, k); uint32_t pz = p4_audio_prazni(); if (++zapisi > 8 && pz != pr0) ZAKL(G.s.i2s_prazni += (int)(pz - pr0)); pr0 = pz; } continue; }            /* първите 8 записа пълнят празния буфер на кодека */
        if (G.rabotq == 1 && pok == G.pok) { ZAKL(++G.s.prekysvaniq); while (G.rabotq == 1 && pok == G.pok && xStreamBufferBytesAvailable(G.b) < PREDI_B) { memset(d, 0, sizeof d); p4_audio_write(G.zv, d, sizeof d); } continue; }
        memset(d, 0, sizeof d); for (int i = 0; i < 20; ++i) p4_audio_write(G.zv, d, sizeof d);
        p4_audio_set_speaker_enabled(G.zv, false); pusnat = 0; if (!uxQueueMessagesWaiting(G.q) && !G.rabotq) ZAKL(G.s.govori = 0);
    }
}
static int podai(const char *t, size_t n, StreamBufferHandle_t pot) {
    char *k = heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM); if (!k) return -1; memcpy(k, t, n); k[n] = 0; rab r = {k, n, pot, G.pok, esp_timer_get_time()}; if (!G.sv || xQueueSend(G.q, &r, 0) != pdTRUE) { free(k); return -1; } return 0;
}
int glas_kazhi(const char *t, size_t n) { return podai(t, n, 0); }
int glas_potok(const char *t, size_t n, StreamBufferHandle_t pot) { G.potok_kraj = 0; return podai(t, n, pot); }
int glas_potok_kraj(void) { return G.potok_kraj; }
void glas_spri(void) { ++G.pok; }
int glas_gotov(void) { return G.sv != 0; }
void glas_sila(int v) { G.iska_sila = v < 0 ? 0 : v > 100 ? 100 : v; nvs_handle_t h; if (nvs_open("govori", NVS_READWRITE, &h) == ESP_OK) { nvs_set_i32(h, "sila", G.iska_sila); nvs_commit(h); nvs_close(h); } }
int glas_ton(const char *q) { ton_nastr t; if (!ton_ot(q, &t)) return 0; ZAKL(TON = t); nvs_handle_t h; if (nvs_open("govori", NVS_READWRITE, &h) == ESP_OK) { nvs_set_str(h, "ton", q); nvs_commit(h); nvs_close(h); } return 1; }
void glas_ton_chete(char *o, size_t n) { ton_nastr t; ZAKL(t = TON); snprintf(o, n, "%g,%g,%g,%g,%g,%g,%d", t.nisko, t.f, t.g, t.q, t.vf, t.vg, t.kanali); }
void glas_sastoqnie(glas_sast *s) { ZAKL(*s = G.s); s->sila = G.iska_sila; s->chaka = (int)uxQueueMessagesWaiting(G.q); }
int glas_prochit(const char *t, size_t n, int (*pishi)(void *, const char *, const char *), void *x) {
    if (!G.chete) return -1;
    xSemaphoreTake(G.mp, portMAX_DELAY); static EXT_RAM_BSS_ATTR int32_t id[MAX_ZV]; static EXT_RAM_BSS_ATTR char pro[1200], zv[2400]; bg_podai(G.tp, t, n); int k, br = 0;
    while ((k = bg_sledva(G.tp, id, MAX_ZV, pro, sizeof pro)) > 0) { size_t l = 0; for (int i = 1; i < k && l + 5 < sizeof zv; ++i) { const char *z = bg_zvuk(id[i]); size_t q = strlen(z); memcpy(zv + l, z, q); l += q; } zv[l] = 0; ++br; if (pishi(x, pro, zv)) break; }
    xSemaphoreGive(G.mp); return br;
}
/* бързото умножение срещу обикновеното върху самите тегла, после времето за дума от 8 букви; −1 = разминаване */
static int udar_proba(bg_udm *u) {
    if (!u->h) return 0; int h = u->h, k = 3 * h;
    for (int l = 0; l < u->sl; ++l) for (int d = 0; d < 2; ++d) for (int i = 0; i < k; ++i) {
        const int8_t *w = u->p[l][d].w, *v = u->p[l][d].wv; int j = (i * 7 + 1) % k; if (bg_udm_umn(w + i * h, w + j * h, h) != bg_udm_umn_c(w + i * h, w + j * h, h)) return -1;
        if (v && bg_udm_umn(v + i * 2 * h, v + j * 2 * h, 2 * h) != bg_udm_umn_c(v + i * 2 * h, v + j * 2 * h, 2 * h)) return -1;
    }
    static const uint8_t x[8] = {3, 17, 1, 19, 1, 19, 1, 14}; int64_t t = esp_timer_get_time(); for (int i = 0; i < 16; ++i) bg_udm_koq(u, x, 8, 0x54); return (int)((esp_timer_get_time() - t) / 16);
}
esp_err_t glas_start(i2c_master_bus_handle_t bus) {
    G.m = xSemaphoreCreateMutex(); G.mp = xSemaphoreCreateMutex(); G.q = xQueueCreate(8, sizeof(rab)); G.b = xStreamBufferCreateWithCaps(BUF_B, 1, MALLOC_CAP_SPIRAM); G.tx = heap_caps_malloc(sizeof(bg_tekst), MALLOC_CAP_SPIRAM); G.tp = heap_caps_malloc(sizeof(bg_tekst), MALLOC_CAP_SPIRAM); G.iska_sila = 80;
    nvs_handle_t h; if (nvs_open("govori", NVS_READONLY, &h) == ESP_OK) { int32_t v; if (nvs_get_i32(h, "sila", &v) == ESP_OK) G.iska_sila = v; char q[80]; size_t qn = sizeof q; if (nvs_get_str(h, "ton", q, &qn) == ESP_OK) ton_ot(q, &TON); nvs_close(h); }
    char l[20]; uint8_t *p = 0; void *tb, *w; size_t n, zn; uint32_t z = 0; saan_status e;
    do { obn_dqal(3, l, sizeof l); n = 0; tb = danni(l, 0, &n); if (!(G.chete = tb && !bg_otvori(G.tx, tb, n) && !bg_otvori(G.tp, tb, n))) { heap_caps_free(tb); strlcpy(G.s.greshka, "таблиците не са записани", sizeof G.s.greshka); ESP_LOGE(TAG, "%s: %s", l, G.s.greshka); } } while (!G.chete && obn_varni(3));
    if (!G.chete) return ESP_FAIL;
    if ((G.s.udar_us = udar_proba(&G.tx->um)) < 0) { strlcpy(G.s.greshka, "моделът за ударенията смята грешно", sizeof G.s.greshka); ESP_LOGE(TAG, "%s", G.s.greshka); G.chete = 0; return ESP_FAIL; }
    for (;;) {
        obn_dqal(2, l, sizeof l); zn = 64; w = 0; G.s.greshka[0] = 0; heap_caps_free(p); p = danni(l, 0, &zn); if (p) memcpy(&z, p + 8, 4);
        if (!p || memcmp(p, "BGM1", 4) || !(n = z) || !(w = danni(l, 64, &n))) strlcpy(G.s.greshka, "гласът не е записан", sizeof G.s.greshka); else if ((e = saan_weights_open(&G.w, w, z)) != SAAN_OK) snprintf(G.s.greshka, sizeof G.s.greshka, "тегла: %s", saan_strerror(e));
        if (!G.s.greshka[0]) break;
        ESP_LOGE(TAG, "%s: %s", l, G.s.greshka); heap_caps_free(w); if (!obn_varni(2)) return ESP_FAIL;
    }
    memcpy(G.s.model, p + 16, 32); G.s.int8 = p[12];
    G.arena_n = saan_stream_arena_peak(260) + 4096; G.arena = heap_caps_aligned_alloc(16, G.arena_n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); ESP_LOGI(TAG, "работна памет %u байта, %s", (unsigned)G.arena_n, G.arena ? "вътрешна" : "PSRAM"); if (!G.arena) G.arena = heap_caps_aligned_alloc(16, G.arena_n, MALLOC_CAP_SPIRAM);
#ifdef PROBA_KODEK
    { nvs_handle_t c; int32_t cv; if (nvs_open("govori", NVS_READONLY, &c) == ESP_OK) { if (nvs_get_i32(c, "chas", &cv) == ESP_OK) p4_audio_chas = cv; nvs_close(c); } }
#endif
    pr_nachalo(); ESP_RETURN_ON_ERROR(p4_audio_new(bus, &G.zv), TAG, "звук"); G.s.kodek = p4_audio_reg(G.zv, 2, -1) << 8 | p4_audio_reg(G.zv, 4, -1); memcpy(&G.sv, p + 4, 4);
    xTaskCreatePinnedToCore(sintez, "sintez", 16384, 0, 6, 0, 1); xTaskCreatePinnedToCore(govoritel, "govoritel", 6144, 0, 18, 0, 0); ESP_LOGI(TAG, "глас „%s“, %s, %u байта, скорост %.3f", G.s.model, G.s.int8 ? "int8" : "f32", (unsigned)z, G.sv); return ESP_OK;
}
#ifdef PROBA_KODEK
/* Пробна версия: регистрите на кодека, готов звук 48 kHz моно направо към него и слабото пренасяне от изхода му към празния вход за слушалки (десният канал на ADC, при изключен усилвател; левият, с микрофона, се изхвърля тук). */
int glas_reg(int r, int v) { return p4_audio_reg(G.zv, r, v); }
int glas_surov(int (*chete)(void *, void *, size_t), void *x) {
    static int16_t a[480], b[960]; if (G.rabotq || uxQueueMessagesWaiting(G.q)) return -1; uint32_t p = ++G.pok; G.rab_pok = p; G.rabotq = 1; while (G.chisto != p && p == G.pok) vTaskDelay(1); ZAKL(G.s.govori = 1; G.s.prekysvaniq = G.s.i2s_prazni = 0);
    size_t im = 0; for (;;) { int k = chete(x, (char *)a + im, sizeof a - im); if (k <= 0) break; im += k; size_t n = im / 2; for (size_t i = 0; i < n; ++i) b[2 * i] = b[2 * i + 1] = a[i]; izprati(G.b, b, n * 4, p); if (im & 1) ((char *)a)[0] = ((char *)a)[im - 1]; im &= 1; } G.rabotq = 0; return 0;
}
static int16_t *PV; static volatile size_t pv_n, pv_max; static void pv(void *x) { static int16_t d[960]; for (int i = 0; i < 8; ++i) p4_audio_read(G.zv, d, sizeof d); while (pv_n < pv_max) { if (p4_audio_read(G.zv, d, sizeof d)) { vTaskDelay(1); continue; } for (int i = 0; i < 480 && pv_n < pv_max; ++i) PV[pv_n++] = d[2 * i + 1]; } vTaskDelete(0); }
typedef struct { const char *p; size_t n; } pam; static int chete_pam(void *x, void *b, size_t n) { pam *m = x; if (n > m->n) n = m->n; memcpy(b, m->p, n); m->p += n; m->n -= n; return (int)n; }
/* p: 48 kHz моно; tih = с изключен усилвател и запис; sila 0–100; pga 0–14 */
const int16_t *glas_lab(const void *p, size_t n, int tih, int sila, int pga, size_t *br) {
    if (G.rabotq) return 0; pam m = {p, n}; int a = glas_reg(0x73, -1), sl = G.iska_sila; if (sila >= 0) G.iska_sila = sila; vTaskDelay(pdMS_TO_TICKS(60)); *br = 0;
    if (tih) { if (!PV) PV = heap_caps_malloc(48000 * 2 * 9, MALLOC_CAP_SPIRAM); if (!PV) return 0; G.tih = 1; glas_reg(0x73, (a & 0xf0) | (pga & 15)); pv_n = 0; pv_max = n / 2 + 28800; if (pv_max > 48000 * 9) pv_max = 48000 * 9; xTaskCreatePinnedToCore(pv, "pv", 4096, 0, 17, 0, 0); }
    int e = glas_surov(chete_pam, &m); if (tih) { while (pv_n < pv_max) vTaskDelay(pdMS_TO_TICKS(20)); glas_reg(0x73, a); *br = pv_n * 2; }
    while (xStreamBufferBytesAvailable(G.b)) vTaskDelay(pdMS_TO_TICKS(20)); vTaskDelay(pdMS_TO_TICKS(400)); G.tih = 0; G.iska_sila = sl; return e ? 0 : tih ? PV : p;
}
#endif
