#pragma once
#include <stddef.h>
#include <stdint.h>
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "p4_lvgl.h"
/* глас */
typedef struct { int govori, chaka, parcheta, prekysvaniq, parvi_ms, sila, zvuci; float sek_zvuk, sek_smqtane; char prochit[1200]; char greshka[96]; char model[33]; int int8, pamet_nuzhna, i2s_prazni, kodek, udar_us; } glas_sast; /* udar_us: колко мисли моделът за ударенията върху дума от 8 букви; 0 = таблица */ /* kodek: регистри 0x02 и 0x04, трябва да са 4000 */                      /* i2s_prazni: колко пъти кодекът е останал без звук по средата на говора */
esp_err_t glas_start(i2c_master_bus_handle_t bus);
int glas_kazhi(const char *utf8, size_t n);                                                       /* на говорителя; 0 = прието */
int glas_potok(const char *utf8, size_t n, StreamBufferHandle_t pot);                             /* 22 050 Hz, 16 бита, моно; край = glas_potok_kraj */
int glas_potok_kraj(void);
void glas_spri(void);
int glas_gotov(void);
#ifdef PROBA_KODEK
int glas_reg(int r, int v); int glas_surov(int (*chete)(void *, void *, size_t), void *x); const int16_t *glas_lab(const void *p, size_t n, int tih, int sila, int pga, size_t *br);        /* само за пробна версия */
#endif
void glas_sila(int v);
int glas_ton(const char *q);                                                                         /* „nisko,f,g,q,vf,vg,kanali“, важи от следващия текст; пази се */
void glas_ton_chete(char *o, size_t n);
void glas_sastoqnie(glas_sast *s);
int glas_prochit(const char *utf8, size_t n, int (*pishi)(void *, const char *prochit, const char *zvuci), void *x);
/* обновяване по мрежата; вид: 1 програма, 2 глас, 3 таблици */
void obn_start(void);
void obn_dqal(int vid, char *o, size_t n);
int obn_varni(int vid);
void obn_potvyrdi(void);
void obn_sast(const char **tablici, int *potv);
const char *obn_priemi(size_t vsichko, int (*chete)(void *, void *, size_t), void *x);
/* страница, мрежа, екран */
esp_err_t stranica_start(void);
void mrezha_start(void);
void mrezha_adres(char *o, size_t n);                                                             /* „http://192.168.1.50“ или празно */
typedef struct { char ime[33]; int sila, zaklyuchena; } mr_mrezha;
int mrezha_skan(mr_mrezha *o, int max);                                                           /* брой, -1 = няма Wi-Fi модул */
int mrezha_sila(void);                                                                            /* dBm, 0 = без Wi-Fi */
int mrezha_ping(void), mrezha_vryshtaniq(void);                                                       /* 1 = рутерът отговаря, 0 = мълчи, -1 = още не е питан; колко пъти Wi-Fi е падал след старта */
int mrezha_wifi(const char *ime, const char *parola, int zapomni);                                /* 0 = свързан */
void ekran_start(i2c_master_bus_handle_t bus);
int ekran_zavyrti(int v);                                                                         /* 0 = права, 1 = обърната, 2 = смени, -1 = само пита; помни се */
