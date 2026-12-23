/* Обновяване по мрежата: програма, глас, таблици. Всяко има две места; новото се записва в свободното и се включва чак
   след проверен подпис. Ако новото не потвърди, че работи, устройството се връща на старото.
   Пакет: 64 B заглавие | данни | 64 B подпис (ECDSA P-256 върху SHA-256 на заглавието и данните). Прави се с obnovi.py. */
#include <stdatomic.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "govori.h"
#include "nvs.h"
#include "psa/crypto.h"
#define BLOK 65536
static const char *TAG = "obnovi", *const IME[4] = {"", "", "glas", "tablici"};
extern const uint8_t kluch_0[] asm("_binary_kluch_bin_start");
typedef struct { char m[4]; uint8_t vid, r[3]; uint32_t n; char versia[32]; uint8_t ost[20]; } zagl; _Static_assert(sizeof(zagl) == 64, "заглавие");
static struct { int mqsto[4], opit[4]; char tablici[33]; _Atomic int potvyrdeno, chaka_app; } O;
static int vzemi(const char *k, int v) { nvs_handle_t h; int32_t x = v; if (nvs_open("obnovi", NVS_READONLY, &h) == ESP_OK) { nvs_get_i32(h, k, &x); nvs_close(h); } return x; }
static esp_err_t slozhi(const char *k, int v) { nvs_handle_t h; esp_err_t e = nvs_open("obnovi", NVS_READWRITE, &h); if (e) return e; if (!(e = nvs_set_i32(h, k, v))) e = nvs_commit(h); nvs_close(h); return e; }
static const char *kl(char *o, const char *a, int vid, int m) { if (m < 0) sprintf(o, "%s%d", a, vid); else sprintf(o, "%s%d_%d", a, vid, m); return o; }

static void strazh(void *x) { vTaskDelay(pdMS_TO_TICKS(300000)); if (!O.potvyrdeno) { ESP_LOGE(TAG, "новата програма не потвърди, че работи; връщам старата"); esp_ota_mark_app_invalid_rollback_and_reboot(); } vTaskDelete(0); }
void obn_start(void) {
    char k[16]; for (int v = 2; v <= 3; ++v) { O.mqsto[v] = vzemi(kl(k, "m", v, -1), 0) & 1; O.opit[v] = vzemi(kl(k, "o", v, -1), 0); if (O.opit[v] >= 3) obn_varni(v); else if (O.opit[v]) slozhi(kl(k, "o", v, -1), ++O.opit[v]); }
    nvs_handle_t h; size_t n = sizeof O.tablici; strcpy(O.tablici, "първи"); if (nvs_open("obnovi", NVS_READONLY, &h) == ESP_OK) { nvs_get_str(h, kl(k, "v", 3, O.mqsto[3]), O.tablici, &n); nvs_close(h); }
    esp_ota_img_states_t s; const esp_partition_t *p = esp_ota_get_running_partition(); O.chaka_app = esp_ota_get_state_partition(p, &s) == ESP_OK && s == ESP_OTA_IMG_PENDING_VERIFY; if (O.chaka_app) xTaskCreate(strazh, "strazh", 4096, 0, 3, 0); O.potvyrdeno = !O.chaka_app && !O.opit[2] && !O.opit[3];
    ESP_LOGI(TAG, "програма %s от %s%s, глас от %s_%d, таблици от %s_%d", esp_app_get_description()->version, p->label, O.chaka_app ? " (нова, чака потвърждение)" : "", IME[2], O.mqsto[2], IME[3], O.mqsto[3]);
}
void obn_dqal(int vid, char *o, size_t n) { snprintf(o, n, "%s_%d", IME[vid], O.mqsto[vid]); }
int obn_varni(int vid) {                                                                          /* към другото място, ако там има проверени данни */
    char k[16]; int d = !O.mqsto[vid]; if (!O.opit[vid] || !vzemi(kl(k, "d", vid, d), d == 0)) return 0; ESP_LOGE(TAG, "новите данни (%s_%d) не тръгнаха; връщам %s_%d", IME[vid], !d, IME[vid], d);
    slozhi(kl(k, "d", vid, !d), 0); O.mqsto[vid] = d; O.opit[vid] = 0; slozhi(kl(k, "m", vid, -1), d); slozhi(kl(k, "o", vid, -1), 0); return 1;
}
void obn_potvyrdi(void) {                                                                         /* вика се, когато страницата е отговорила и гласът е готов */
    if (O.potvyrdeno || !glas_gotov()) return; char k[16]; if (O.chaka_app) esp_ota_mark_app_valid_cancel_rollback(); for (int v = 2; v <= 3; ++v) if (O.opit[v]) { O.opit[v] = 0; slozhi(kl(k, "o", v, -1), 0); } O.potvyrdeno = 1; ESP_LOGI(TAG, "обновяването е потвърдено");
}
void obn_sast(const char **tablici, int *potv) { *tablici = O.tablici; *potv = O.potvyrdeno; }

static int podpis(const uint8_t h[32], const uint8_t s[64]) {
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT; psa_set_key_type(&a, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1)); psa_set_key_bits(&a, 256); psa_set_key_usage_flags(&a, PSA_KEY_USAGE_VERIFY_HASH); psa_set_key_algorithm(&a, PSA_ALG_ECDSA(PSA_ALG_SHA_256)); psa_key_id_t k;
    if (psa_import_key(&a, kluch_0, 65, &k) != PSA_SUCCESS) return 0; psa_status_t r = psa_verify_hash(k, PSA_ALG_ECDSA(PSA_ALG_SHA_256), h, 32, s, 64); psa_destroy_key(k); return r == PSA_SUCCESS;
}
static void restart(void *x) { vTaskDelay(pdMS_TO_TICKS(1200)); esp_restart(); }
/* chete(x, къде, колко) връща прочетените байтове или <= 0; резултат 0 = прието и следва рестарт, иначе причина */
const char *obn_priemi(size_t vsichko, int (*chete)(void *, void *, size_t), void *x) {
    static _Atomic int zaeto; int ne = 0; if (!atomic_compare_exchange_strong(&zaeto, &ne, 1)) return "Вече върви обновяване"; const char *g = 0; zagl z; uint8_t h[32], s[64]; size_t k = 0, hn; char kk[16]; esp_ota_handle_t oh = 0; const esp_partition_t *d = 0; uint8_t *b = 0; psa_hash_operation_t op = PSA_HASH_OPERATION_INIT;
#define KRAJ(t) do { g = t; goto kraj; } while (0)
#define VSICHKO(p, n) do { size_t c_ = 0; while (c_ < (n)) { int q_ = chete(x, (uint8_t *)(p) + c_, (n) - c_); if (q_ <= 0) KRAJ("Връзката прекъсна. Старото остава."); c_ += q_; } } while (0)
    if (vsichko <= 128) KRAJ("Това не е файл за обновяване"); VSICHKO(&z, 64); if (memcmp(z.m, "BGU1", 4) || z.vid < 1 || z.vid > 3 || z.n != vsichko - 128 || z.versia[31]) KRAJ("Това не е файл за обновяване");
    char l[20]; if (z.vid == 1) d = esp_ota_get_next_update_partition(0); else { snprintf(l, sizeof l, "%s_%d", IME[z.vid], !O.mqsto[z.vid]); d = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, l); } if (!d || z.n > d->size) KRAJ("Файлът е по-голям от мястото за него");
    if (!O.potvyrdeno) KRAJ("Предишното обновяване още не е потвърдено. Опитайте след минута."); if (!(b = malloc(16384)) || psa_crypto_init() || psa_hash_setup(&op, PSA_ALG_SHA_256) || psa_hash_update(&op, (uint8_t *)&z, 64)) KRAJ("Няма памет"); glas_spri(); ESP_LOGI(TAG, "%s: %u байта, версия %s", d->label, (unsigned)z.n, z.versia);
    if (z.vid == 1) { if (esp_ota_begin(d, OTA_WITH_SEQUENTIAL_WRITES, &oh)) KRAJ("Записът не започна"); } else if (slozhi(kl(kk, "d", z.vid, !O.mqsto[z.vid]), 0)) KRAJ("Записът не започна");
    while (k < z.n) { size_t q = z.n - k < 16384 ? z.n - k : 16384; VSICHKO(b, q); if (psa_hash_update(&op, b, q)) KRAJ("Проверката не стана"); if (z.vid == 1) { if (esp_ota_write(oh, b, q)) KRAJ("Файлът е повреден или не е за този дисплей"); } else if ((k % BLOK == 0 && esp_partition_erase_range(d, k, BLOK)) || esp_partition_write(d, k, b, q)) KRAJ("Записът не стана. Старото остава."); k += q; }
    VSICHKO(s, 64); if (psa_hash_finish(&op, h, 32, &hn) || !podpis(h, s)) KRAJ("Подписът не е верен. Старото остава.");
    if (z.vid == 1) { esp_err_t e = esp_ota_end(oh); oh = 0; if (e || esp_ota_set_boot_partition(d)) KRAJ("Програмата не е за този дисплей. Старата остава."); }
    else { int m = !O.mqsto[z.vid]; nvs_handle_t n; if (nvs_open("obnovi", NVS_READWRITE, &n) == ESP_OK) { nvs_set_str(n, kl(kk, "v", z.vid, m), z.versia); nvs_commit(n); nvs_close(n); } if (slozhi(kl(kk, "d", z.vid, m), 1) || slozhi(kl(kk, "o", z.vid, -1), 1) || slozhi(kl(kk, "m", z.vid, -1), m)) KRAJ("Записът не стана. Старото остава."); }
    ESP_LOGI(TAG, "прието; рестарт"); xTaskCreate(restart, "restart", 3072, 0, 5, 0);
kraj:
    if (g) { ESP_LOGW(TAG, "отказ: %s", g); if (oh) esp_ota_abort(oh); zaeto = 0; } psa_hash_abort(&op); free(b); return g;
}
