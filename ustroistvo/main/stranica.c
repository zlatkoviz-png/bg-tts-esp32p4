/* Страницата за проби: http://govori.local — текстове, говорене, прочит, мерки. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "esp_timer.h"
#include "freertos/idf_additions.h"
#include "nvs.h"
#include "esp_system.h"
#include "govori.h"
#define NAI_MNOGO (128 * 1024)
#define PAPKA "/t"
static const char *TAG = "stranica";
extern const char html_0[] asm("_binary_stranica_html_start"), html_1[] asm("_binary_stranica_html_end");
static esp_err_t nq(httpd_req_t *r, const char *st, const char *k) { httpd_resp_set_status(r, st); httpd_resp_set_type(r, "text/plain; charset=utf-8"); return httpd_resp_sendstr(r, k); }
static char *tqlo(httpd_req_t *r, size_t *n) {
    if (!r->content_len || r->content_len > NAI_MNOGO) { nq(r, "413 Payload Too Large", r->content_len ? "Текстът е над 128 KB" : "Няма текст"); return 0; }
    char *b = heap_caps_malloc(r->content_len + 1, MALLOC_CAP_SPIRAM); if (!b) { nq(r, "500 Internal Server Error", "Няма памет"); return 0; } size_t k = 0;
    while (k < r->content_len) { int q = httpd_req_recv(r, b + k, r->content_len - k); if (q == HTTPD_SOCK_ERR_TIMEOUT) continue; if (q <= 0) { free(b); return 0; } k += q; } b[k] = 0; *n = k; return b;
}
static void js(char *o, size_t max, const char *s) {                                               /* низ за JSON */
    size_t l = 0; for (; *s && l + 7 < max; ++s) { unsigned char c = *s; if (c == '"' || c == '\\') { o[l++] = '\\'; o[l++] = c; } else if (c < 32) l += sprintf(o + l, "\\u%04x", c); else o[l++] = c; } o[l] = 0;
}
static int nomer(httpd_req_t *r, const char *kl) { char q[600], v[16]; return httpd_req_get_url_query_str(r, q, sizeof q) == ESP_OK && httpd_query_key_value(q, kl, v, sizeof v) == ESP_OK ? atoi(v) : -1; }
static void put(char *o, size_t n, int id) { snprintf(o, n, PAPKA "/%d.txt", id); }

static esp_err_t h_html(httpd_req_t *r) { httpd_resp_set_type(r, "text/html; charset=utf-8"); httpd_resp_set_hdr(r, "Cache-Control", "no-cache"); return httpd_resp_send(r, html_0, html_1 - html_0); }
static esp_err_t h_sast(httpd_req_t *r) {
    static EXT_RAM_BSS_ATTR glas_sast s; static EXT_RAM_BSS_ATTR char p[2400], g[200], o[3400]; glas_sastoqnie(&s); js(p, sizeof p, s.prochit); js(g, sizeof g, s.greshka); obn_potvyrdi(); char ton[80]; glas_ton_chete(ton, sizeof ton); const char *t; int po; obn_sast(&t, &po);
    snprintf(o, sizeof o, "{\"govori\":%d,\"chaka\":%d,\"parcheta\":%d,\"prekysvaniq\":%d,\"parvi_ms\":%d,\"sila\":%d,\"zvuk\":%.2f,\"smqtane\":%.2f,\"prochit\":\"%s\",\"greshka\":\"%s\",\"model\":\"%s\",\"int8\":%d,\"rabotna\":%d,\"vatreshna\":%u,\"psram\":%u,\"nai_malko\":%u,\"versia\":\"%s\",\"tablici\":\"%s\",\"potvyrdeno\":%d,\"rabotil\":%d,\"wifi\":%d,\"ping\":%d,\"padaniq\":%d,\"i2s_prazni\":%d,\"kodek\":\"%04x\",\"ton\":\"%s\",\"obyrnat\":%d,\"udar_us\":%d}", s.govori, s.chaka, s.parcheta, s.prekysvaniq, s.parvi_ms, s.sila, s.sek_zvuk, s.sek_smqtane, p, g, s.model, s.int8, s.pamet_nuzhna, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), esp_app_get_description()->version, t, po, (int)(esp_timer_get_time() / 1000000), mrezha_sila(), mrezha_ping(), mrezha_vryshtaniq(), s.i2s_prazni, s.kodek, ton, ekran_zavyrti(-1), s.udar_us);
    httpd_resp_set_type(r, "application/json"); return httpd_resp_sendstr(r, o);
}
static esp_err_t h_kazhi(httpd_req_t *r) { size_t n; char *b = tqlo(r, &n); if (!b) return ESP_OK; int k = glas_kazhi(b, n); free(b); return k ? nq(r, "503 Service Unavailable", "Гласът не е готов или чакат твърде много текстове") : httpd_resp_sendstr(r, "ok"); }
static esp_err_t h_spri(httpd_req_t *r) { glas_spri(); return httpd_resp_sendstr(r, "ok"); }
static esp_err_t h_ton(httpd_req_t *r) { char q[200], v[80], u[80]; if (httpd_req_get_url_query_str(r, q, sizeof q) != ESP_OK || httpd_query_key_value(q, "v", v, sizeof v) != ESP_OK) return nq(r, "400 Bad Request", "Липсва v"); if (!glas_ton(v)) return nq(r, "400 Bad Request", "Очаквам седем числа със запетаи"); glas_ton_chete(u, sizeof u); return httpd_resp_sendstr(r, u); }
static esp_err_t h_zavyrti(httpd_req_t *r) { int v = nomer(r, "v"); if (v < 0 || v > 2) return nq(r, "400 Bad Request", "v е 0, 1 или 2"); return ekran_zavyrti(v) < 0 ? nq(r, "503 Service Unavailable", "Екранът не се завъртя") : httpd_resp_sendstr(r, "ok"); }
static esp_err_t h_sila(httpd_req_t *r) { int v = nomer(r, "v"); if (v < 0) return nq(r, "400 Bad Request", "Липсва v"); glas_sila(v); return httpd_resp_sendstr(r, "ok"); }
typedef struct { httpd_req_t *r; int k; } px;
static int pishi(void *x, const char *p, const char *z) { px *q = x; static EXT_RAM_BSS_ATTR char a[2500], b[2700], o[5300]; js(a, sizeof a, p); js(b, sizeof b, z); snprintf(o, sizeof o, "%s{\"p\":\"%s\",\"z\":\"%s\"}", q->k++ ? "," : "[", a, b); return httpd_resp_sendstr_chunk(q->r, o) != ESP_OK; }
static esp_err_t h_prochit(httpd_req_t *r) { size_t n; char *b = tqlo(r, &n); if (!b) return ESP_OK; httpd_resp_set_type(r, "application/json"); px q = {r, 0}; int k = glas_prochit(b, n, pishi, &q); free(b); if (k < 0) return nq(r, "503 Service Unavailable", "Таблиците за четене не са записани"); httpd_resp_sendstr_chunk(r, q.k ? "]" : "[]"); return httpd_resp_sendstr_chunk(r, 0); }
/* звукът към браузъра върви в отделна задача, за да не спира страницата */
typedef struct { httpd_req_t *r; char *b; size_t n; } pr; static _Atomic int potok_zaet;
static void potok(void *x) {
    pr *q = x; StreamBufferHandle_t s = xStreamBufferCreateWithCaps(64 * 1024, 1, MALLOC_CAP_SPIRAM); static char d[4096]; httpd_resp_set_type(q->r, "application/octet-stream");
    if (!s || glas_potok(q->b, q->n, s)) nq(q->r, "503 Service Unavailable", "Гласът е зает");
    else { int k = 1; for (;;) { size_t n = xStreamBufferReceive(s, d, sizeof d, pdMS_TO_TICKS(50)); if (n) { if (k && httpd_resp_send_chunk(q->r, d, n) != ESP_OK) { k = 0; glas_spri(); } } else if (glas_potok_kraj() && !xStreamBufferBytesAvailable(s)) break; } if (k) httpd_resp_send_chunk(q->r, 0, 0); }
    if (s) vStreamBufferDeleteWithCaps(s); free(q->b); httpd_req_async_handler_complete(q->r); free(q); potok_zaet = 0; vTaskDelete(0);
}
static esp_err_t h_zvuk(httpd_req_t *r) {
    if (potok_zaet) return nq(r, "503 Service Unavailable", "Още се прави предишният звук"); size_t n; char *b = tqlo(r, &n); if (!b) return ESP_OK; pr *q = malloc(sizeof *q); httpd_req_t *k; if (!q || httpd_req_async_handler_begin(r, &k) != ESP_OK) { free(q); free(b); return nq(r, "500 Internal Server Error", "Няма памет"); }
    *q = (pr){k, b, n}; potok_zaet = 1; if (xTaskCreate(potok, "potok", 6144, q, 5, 0) != pdPASS) { potok_zaet = 0; free(b); free(q); httpd_req_async_handler_complete(k); return ESP_FAIL; } return ESP_OK;
}
/* текстовете: <номер>.txt, първият ред е името */
static esp_err_t h_spisyk(httpd_req_t *r) {
    httpd_resp_set_type(r, "application/json"); DIR *d = opendir(PAPKA); struct dirent *e; int k = 0; char p[64], ime[200], j[420], o[520];
    while (d && (e = readdir(d))) { int id = atoi(e->d_name); if (id <= 0) continue; put(p, sizeof p, id); FILE *f = fopen(p, "r"); if (!f) continue; ime[0] = 0; if (fgets(ime, sizeof ime, f)) ime[strcspn(ime, "\r\n")] = 0; long a = ftell(f); fseek(f, 0, SEEK_END); long n = ftell(f) - a; fclose(f); js(j, sizeof j, ime); snprintf(o, sizeof o, "%s{\"id\":%d,\"ime\":\"%s\",\"n\":%ld}", k++ ? "," : "[", id, j, n); httpd_resp_sendstr_chunk(r, o); }
    if (d) closedir(d); httpd_resp_sendstr_chunk(r, k ? "]" : "[]"); return httpd_resp_sendstr_chunk(r, 0);
}
static esp_err_t h_tekst_get(httpd_req_t *r) { char p[64], b[1024]; put(p, sizeof p, nomer(r, "id")); FILE *f = fopen(p, "r"); if (!f) return nq(r, "404 Not Found", "Няма такъв текст"); httpd_resp_set_type(r, "text/plain; charset=utf-8"); size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) if (httpd_resp_send_chunk(r, b, n) != ESP_OK) break; fclose(f); return httpd_resp_send_chunk(r, 0, 0); }
static esp_err_t h_tekst_post(httpd_req_t *r) {                                                     /* тяло: първи ред име, после текстът */
    size_t n, ob = 0, za = 0; char *b = tqlo(r, &n), p[64], v[64]; if (!b) return ESP_OK; int id = nomer(r, "id"); struct stat st; if (id <= 0) for (id = 1; put(p, sizeof p, id), !stat(p, &st); ++id); else put(p, sizeof p, id);
    esp_spiffs_info("tekstove", &ob, &za); if (za + n + 8192 > ob) { free(b); return nq(r, "507 Insufficient Storage", "Няма място за повече текстове"); }
    snprintf(v, sizeof v, PAPKA "/nov.tmp"); FILE *f = fopen(v, "w"); size_t k = f ? fwrite(b, 1, n, f) : 0; if (f && fclose(f)) k = 0; free(b); if (k != n) { unlink(v); return nq(r, "500 Internal Server Error", "Записът не стана"); } unlink(p); if (rename(v, p)) return nq(r, "500 Internal Server Error", "Записът не стана"); snprintf(v, sizeof v, "{\"id\":%d}", id); httpd_resp_set_type(r, "application/json"); return httpd_resp_sendstr(r, v);
}
static esp_err_t h_tekst_del(httpd_req_t *r) { char p[64]; put(p, sizeof p, nomer(r, "id")); return unlink(p) ? nq(r, "404 Not Found", "Няма такъв текст") : httpd_resp_sendstr(r, "ok"); }
typedef struct { httpd_req_t *r; size_t ost; } fj;
static int chete_req(void *x, void *b, size_t n) { fj *f = x; for (int i = 0; i < 6; ++i) { int q = httpd_req_recv(f->r, b, n); if (q > 0) f->ost -= q; if (q != HTTPD_SOCK_ERR_TIMEOUT) return q; } return -1; }
#ifdef PROBA_KODEK
static esp_err_t h_reg(httpd_req_t *r) { char o[64]; int k = nomer(r, "r"), v = nomer(r, "v"); snprintf(o, sizeof o, "%02x=%02x", k, glas_reg(k, v)); return httpd_resp_sendstr(r, o); }
static void rst(void *x) { vTaskDelay(pdMS_TO_TICKS(500)); esp_restart(); }
static esp_err_t h_chas(httpd_req_t *r) { int v = nomer(r, "v"); if (v < 0 || v > 2) return nq(r, "400", "v=0..2"); nvs_handle_t h; if (nvs_open("govori", NVS_READWRITE, &h) == ESP_OK) { nvs_set_i32(h, "chas", v); nvs_commit(h); nvs_close(h); } xTaskCreate(rst, "rst", 3072, 0, 5, 0); return httpd_resp_sendstr(r, "рестарт"); }
static esp_err_t h_lab(httpd_req_t *r) {
    if (r->content_len < 2 || r->content_len > 800000) return nq(r, "400", "до 8 s"); fj f = {r, r->content_len}; char *b = heap_caps_malloc(f.ost, MALLOC_CAP_SPIRAM); if (!b) return nq(r, "500", "памет");
    size_t n = 0, m; while (f.ost) { int k = chete_req(&f, b + n, f.ost > 8192 ? 8192 : f.ost); if (k <= 0) { free(b); return ESP_FAIL; } n += k; } int tih = nomer(r, "tih"), pg = nomer(r, "pga"); const int16_t *p = glas_lab(b, n, tih > 0, nomer(r, "v"), pg < 0 ? 6 : pg, &m);
    esp_err_t e = !p ? nq(r, "503", "говори") : m ? httpd_resp_send(r, (const char *)p, m) : httpd_resp_sendstr(r, "ok"); free(b); return e;
}
#endif
static esp_err_t h_obnovi(httpd_req_t *r) { fj f = {r, r->content_len}; const char *g = obn_priemi(r->content_len, chete_req, &f); if (!g) return httpd_resp_sendstr(r, "Прието. Дисплеят се рестартира.");
    static char izhv[2048]; if (r->content_len < 5000000) while (f.ost) { int q = chete_req(&f, izhv, f.ost < sizeof izhv ? f.ost : sizeof izhv); if (q <= 0) break; }                    /* иначе браузърът не вижда причината за отказа */
    nq(r, "400 Bad Request", g); return ESP_FAIL; }
esp_err_t stranica_start(void) {
    const esp_vfs_spiffs_conf_t c = {.base_path = PAPKA, .partition_label = "tekstove", .max_files = 4, .format_if_mount_failed = true}; ESP_RETURN_ON_ERROR(esp_vfs_spiffs_register(&c), TAG, "дял за текстове");
    httpd_config_t k = HTTPD_DEFAULT_CONFIG(); k.stack_size = 12288; k.max_uri_handlers = 20; k.lru_purge_enable = true; httpd_handle_t s; ESP_RETURN_ON_ERROR(httpd_start(&s, &k), TAG, "сървър");
    const httpd_uri_t U[] = {{"/", HTTP_GET, h_html, 0}, {"/api/sast", HTTP_GET, h_sast, 0}, {"/api/kazhi", HTTP_POST, h_kazhi, 0}, {"/api/spri", HTTP_POST, h_spri, 0}, {"/api/sila", HTTP_POST, h_sila, 0}, {"/api/ton", HTTP_POST, h_ton, 0}, {"/api/zavyrti", HTTP_POST, h_zavyrti, 0},
#ifdef PROBA_KODEK
        {"/api/reg", HTTP_POST, h_reg, 0}, {"/api/chas", HTTP_POST, h_chas, 0}, {"/api/lab", HTTP_POST, h_lab, 0},
#endif
        {"/api/prochit", HTTP_POST, h_prochit, 0}, {"/api/zvuk", HTTP_POST, h_zvuk, 0}, {"/api/tekstove", HTTP_GET, h_spisyk, 0}, {"/api/tekst", HTTP_GET, h_tekst_get, 0}, {"/api/tekst", HTTP_POST, h_tekst_post, 0}, {"/api/tekst", HTTP_DELETE, h_tekst_del, 0}, {"/api/obnovi", HTTP_POST, h_obnovi, 0}};
    for (size_t i = 0; i < sizeof U / sizeof *U; ++i) ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s, &U[i]), TAG, "%s", U[i].uri); ESP_LOGI(TAG, "страницата е пусната"); return ESP_OK;
}
