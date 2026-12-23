/* Екранът 1280×800: адресът на страницата, какво се говори, няколко готови изречения, сила, Wi-Fi. */
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "govori.h"
#include "nvs.h"
extern const uint8_t shr_0[] asm("_binary_shrift_ttf_start"), shr_1[] asm("_binary_shrift_ttf_end");
static p4_lvgl_handle_t gui; static lv_font_t *f22, *f30, *f46; static lv_obj_t *adr, *tek, *mer, *sil, *prz, *spis, *par, *klav, *wst; static char izbrana[33]; static volatile int zaeto, obyrnat;
#define CV_FON 0x10151c
#define CV_KART 0x1b232e
#define CV_TEKST 0xeef2f6
#define CV_TIH 0x9aa8b7
#define CV_AKC 0x2f9e6e
static const char *const PROBI[][2] = {
    {"Представи се", "Здравейте! Аз съм български глас трениран от Златко Златков и Комел Софт Мултимедия ЕООД, със съдействието на инициативата Глас Бе Ге на фабриката за изкуствен интелект Брейн плюс плюс. Живея изцяло в този дисплей и не ми трябва интернет."},
    {"Час и дата", "Днес е 23.12.2026 г. Часът е 14:35. Срещата започва в 16 часа."},
    {"Измерване", "Температурата в склада е 21,5 °C, а влажността е 48%. Мощността на инвертора е 12,4 кВт."},
    {"Ударения", "Вълна^та удари брега. Въ^лната е мека. Искам да видя морето. Тя видя морето."},
    {"Предупреждение", "Внимание! Вратата на шкаф номер 7 е отворена. Моля, затворете я."}};
static lv_obj_t *nadpis(lv_obj_t *r, const char *t, const lv_font_t *f, uint32_t c) { lv_obj_t *l = lv_label_create(r); lv_label_set_text(l, t); lv_obj_set_style_text_font(l, f, 0); lv_obj_set_style_text_color(l, lv_color_hex(c), 0); return l; }
static lv_obj_t *kopche(lv_obj_t *r, const char *t, uint32_t c, lv_event_cb_t cb, void *x) { lv_obj_t *b = lv_button_create(r); lv_obj_set_style_bg_color(b, lv_color_hex(c), 0); lv_obj_set_style_radius(b, 14, 0); lv_obj_set_style_shadow_width(b, 0, 0); lv_obj_set_style_pad_hor(b, 26, 0); lv_obj_set_height(b, 72); lv_obj_center(nadpis(b, t, f22, CV_TEKST)); lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, x); return b; }
static lv_obj_t *kutiq(lv_obj_t *r, uint32_t c) { lv_obj_t *o = lv_obj_create(r); lv_obj_set_style_bg_color(o, lv_color_hex(c), 0); lv_obj_set_style_border_width(o, 0, 0); lv_obj_set_style_radius(o, 18, 0); lv_obj_set_style_pad_all(o, 28, 0); return o; }
static void smeni(lv_obj_t *l, const char *t) { if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t); }                    /* същият текст не се рисува пак */
static void c_proba(lv_event_t *e) { const char *t = lv_event_get_user_data(e); glas_spri(); glas_kazhi(t, strlen(t)); }
static void c_spri(lv_event_t *e) { glas_spri(); }
static void c_sila(lv_event_t *e) { glas_sila(lv_slider_get_value(lv_event_get_target(e))); }
/* ── Wi-Fi ── */
static void wst_t(const char *t) { if (p4_lvgl_lock(gui, 1000)) { lv_label_set_text(wst, t); p4_lvgl_unlock(gui); } }
static void z_svyrzhi(void *x) { char p[65]; if (p4_lvgl_lock(gui, 1000)) { strlcpy(p, lv_textarea_get_text(par), sizeof p); p4_lvgl_unlock(gui); } else p[0] = 0; wst_t("Свързвам се…"); int k = mrezha_wifi(izbrana, p, 1); if (!k) { if (p4_lvgl_lock(gui, 1000)) { lv_obj_add_flag(prz, LV_OBJ_FLAG_HIDDEN); p4_lvgl_unlock(gui); } } else wst_t("Не се свърза. Проверете паролата."); zaeto = 0; vTaskDelete(0); }
static void svyrzhi(void) { if (!izbrana[0] || zaeto) return; zaeto = 1; xTaskCreate(z_svyrzhi, "svyrzhi", 6144, 0, 4, 0); }
static void c_klav(lv_event_t *e) { if (lv_event_get_code(e) == LV_EVENT_READY) svyrzhi(); }
static void c_izbor(lv_event_t *e) { strlcpy(izbrana, lv_label_get_text(lv_obj_get_child(lv_event_get_target(e), 0)), sizeof izbrana); lv_label_set_text_fmt(wst, "Парола за %s", izbrana); lv_textarea_set_text(par, ""); lv_obj_remove_flag(par, LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(klav, LV_OBJ_FLAG_HIDDEN); }
static void z_skan(void *x) { static mr_mrezha m[16]; int n = mrezha_skan(m, 16); if (p4_lvgl_lock(gui, 2000)) { lv_obj_clean(spis); lv_label_set_text(wst, n < 0 ? "Този дисплей е без Wi-Fi модул или модулът не отговаря. Използвайте мрежов кабел." : n ? "Изберете мрежа" : "Не намирам мрежи"); for (int i = 0; i < n; ++i) { lv_obj_t *b = kopche(spis, m[i].ime, CV_FON, c_izbor, 0); lv_obj_set_width(b, lv_pct(100)); } p4_lvgl_unlock(gui); } zaeto = 0; vTaskDelete(0); }
static void c_wifi(lv_event_t *e) { lv_obj_remove_flag(prz, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(par, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(klav, LV_OBJ_FLAG_HIDDEN); lv_obj_clean(spis); lv_label_set_text(wst, "Търся мрежи…"); if (!zaeto) { zaeto = 1; xTaskCreate(z_skan, "skan", 8192, 0, 4, 0); } }
static void c_zatvori(lv_event_t *e) { lv_obj_add_flag(prz, LV_OBJ_FLAG_HIDDEN); }
int ekran_zavyrti(int v) {
    if (v < 0 || !gui) return obyrnat;
    if (v > 1) v = !obyrnat;
    if (p4_lvgl_set_rotation(gui, v ? P4_LVGL_FLIPPED_ROTATION : P4_LVGL_DEFAULT_ROTATION) != ESP_OK) return -1;
    obyrnat = v; nvs_handle_t h; if (nvs_open("govori", NVS_READWRITE, &h) == ESP_OK) { nvs_set_i32(h, "zavyrti", v); nvs_commit(h); nvs_close(h); } return v;
}
static void z_zavyrti(void *x) { ekran_zavyrti(2); vTaskDelete(0); }
static void c_zavyrti(lv_event_t *e) { xTaskCreate(z_zavyrti, "zavyrti", 4096, 0, 4, 0); }
static void obnovi(lv_timer_t *t) {
    static glas_sast s; static char a[40], b[200]; glas_sastoqnie(&s); mrezha_adres(a, sizeof a); if (a[0]) snprintf(b, sizeof b, "%s  или  http://govori.local", a); smeni(adr, a[0] ? b : "Няма мрежа. Включете кабел или изберете Wi-Fi.");
    smeni(tek, s.greshka[0] ? s.greshka : s.prochit[0] ? s.prochit : "Изберете изречение отдолу или отворете страницата от телефон или компютър.");
    if (s.sek_smqtane > 0.01f) { snprintf(b, sizeof b, "%.1f пъти по-бързо от говора · първи звук след %d ms · прекъсвания %d", s.sek_zvuk / s.sek_smqtane, s.parvi_ms, s.prekysvaniq); *strchr(b, '.') = ','; smeni(mer, b); } else smeni(mer, s.model); if (!lv_slider_is_dragged(sil)) lv_slider_set_value(sil, s.sila, LV_ANIM_OFF);
}
void ekran_start(i2c_master_bus_handle_t bus) {
    if (p4_lvgl_start(bus, &gui) != ESP_OK) { ESP_LOGE("ekran", "екранът не тръгна; гласът и страницата работят без него"); return; } if (!p4_lvgl_lock(gui, 5000)) return;
    size_t n = shr_1 - shr_0; f22 = lv_tiny_ttf_create_data(shr_0, n, 24); f30 = lv_tiny_ttf_create_data(shr_0, n, 32); f46 = lv_tiny_ttf_create_data(shr_0, n, 46); lv_obj_t *e = lv_screen_active(); lv_obj_set_style_bg_color(e, lv_color_hex(CV_FON), 0); lv_obj_set_style_pad_all(e, 32, 0); lv_obj_remove_flag(e, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(nadpis(e, "Български глас", f46, CV_TEKST), LV_ALIGN_TOP_LEFT, 0, 0); adr = nadpis(e, "", f22, CV_TIH); lv_obj_align(adr, LV_ALIGN_TOP_LEFT, 0, 66); lv_obj_align(kopche(e, "Wi-Fi", CV_KART, c_wifi, 0), LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_t *k = kutiq(e, CV_KART); lv_obj_set_size(k, lv_pct(100), 380); lv_obj_align(k, LV_ALIGN_TOP_LEFT, 0, 118); tek = nadpis(k, "", f30, CV_TEKST); lv_obj_set_width(tek, lv_pct(100)); lv_label_set_long_mode(tek, LV_LABEL_LONG_WRAP); lv_obj_set_style_text_line_space(tek, 14, 0);
    mer = nadpis(e, "", f22, CV_TIH); lv_obj_align(mer, LV_ALIGN_TOP_LEFT, 0, 516);
    lv_obj_t *r = lv_obj_create(e); lv_obj_remove_style_all(r); lv_obj_set_size(r, lv_pct(100), 80); lv_obj_align(r, LV_ALIGN_TOP_LEFT, 0, 564); lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW); lv_obj_set_style_pad_column(r, 16, 0); for (size_t i = 0; i < sizeof PROBI / sizeof *PROBI; ++i) kopche(r, PROBI[i][0], CV_KART, c_proba, (void *)PROBI[i][1]);
    lv_obj_align(kopche(e, "Спри", 0xa33a3a, c_spri, 0), LV_ALIGN_BOTTOM_RIGHT, 0, 0); lv_obj_align(nadpis(e, "Сила", f22, CV_TIH), LV_ALIGN_BOTTOM_LEFT, 0, -22); sil = lv_slider_create(e); lv_obj_set_size(sil, 760, 16); lv_slider_set_range(sil, 0, 100); lv_obj_set_style_bg_color(sil, lv_color_hex(0x33404f), LV_PART_MAIN); lv_obj_set_style_bg_opa(sil, LV_OPA_COVER, LV_PART_MAIN); lv_obj_set_style_bg_color(sil, lv_color_hex(CV_AKC), LV_PART_INDICATOR); lv_obj_set_style_bg_color(sil, lv_color_hex(CV_TEKST), LV_PART_KNOB); lv_obj_align(sil, LV_ALIGN_BOTTOM_LEFT, 96, -28); lv_obj_add_event_cb(sil, c_sila, LV_EVENT_RELEASED, 0);
    prz = kutiq(lv_layer_top(), CV_KART); lv_obj_set_size(prz, lv_pct(100), lv_pct(100)); lv_obj_set_style_radius(prz, 0, 0); lv_obj_remove_flag(prz, LV_OBJ_FLAG_SCROLLABLE); wst = nadpis(prz, "", f30, CV_TEKST); lv_obj_set_width(wst, 740); lv_label_set_long_mode(wst, LV_LABEL_LONG_WRAP); lv_obj_t *zt = kopche(prz, "Затвори", CV_FON, c_zatvori, 0); lv_obj_align(zt, LV_ALIGN_TOP_RIGHT, 0, 0); lv_obj_align_to(kopche(prz, "Завърти екрана", CV_FON, c_zavyrti, 0), zt, LV_ALIGN_OUT_LEFT_MID, -16, 0); spis = kutiq(prz, CV_KART); lv_obj_set_size(spis, 460, 610); lv_obj_align(spis, LV_ALIGN_TOP_LEFT, 0, 120); lv_obj_set_style_pad_all(spis, 0, 0); lv_obj_set_flex_flow(spis, LV_FLEX_FLOW_COLUMN);
    par = lv_textarea_create(prz); lv_textarea_set_one_line(par, true); lv_textarea_set_max_length(par, 64); lv_obj_set_width(par, 730); lv_obj_set_style_text_font(par, f30, 0); lv_obj_align(par, LV_ALIGN_TOP_LEFT, 490, 120); klav = lv_keyboard_create(prz); lv_keyboard_set_textarea(klav, par); lv_obj_set_size(klav, 730, 420); lv_obj_set_style_text_font(klav, &lv_font_montserrat_28, 0); lv_obj_align(klav, LV_ALIGN_TOP_LEFT, 490, 210); lv_obj_add_event_cb(klav, c_klav, LV_EVENT_ALL, 0); lv_obj_add_flag(prz, LV_OBJ_FLAG_HIDDEN);
    lv_timer_create(obnovi, 250, 0); p4_lvgl_unlock(gui); p4_lvgl_set_backlight(gui, 80); nvs_handle_t h; int32_t z = 0; if (nvs_open("govori", NVS_READONLY, &h) == ESP_OK) { nvs_get_i32(h, "zavyrti", &z); nvs_close(h); } if (z == 1 && p4_lvgl_set_rotation(gui, P4_LVGL_FLIPPED_ROTATION) == ESP_OK) obyrnat = 1;
}
