/* Български текст → номера на звуците за модела. C99, без malloc, еднакво на компютъра и на чипа.
 * Правилата за звуците, съчетанията и числата следват bgmtts3 (frontend/, MIT); ударенията са от таблица („udar“) или от малък модел („udm“, bg_udar.c). */
#ifndef BG_TEKST_H
#define BG_TEKST_H
#include "bg_udar.h"
#include <stddef.h>
#include <stdint.h>
#define BG_VHOD 2048                      /* знаци в един абзац; по-дългият се реже в края на изречение */
#define BG_IZHOD 16384                    /* същият абзац, след като числата са изписани с думи */
#define BG_NESHTA 1024                    /* думи и знаци в едно парче */
#define BG_PARCHE 260                     /* най-много знаци в едно парче за говорене */
typedef struct { const uint8_t *p; uint32_t n; } bg_red;
typedef struct { uint8_t vid; uint16_t ot, n; } bg_neshto;                                   /* 0 интервал, 1 дума, 2 препинателен знак */
typedef struct {
    bg_red udar, chisla, krai, darzhi, mnogo, dumi, akr_bg, akr_lat, en, dvoini, udm; bg_udm um;
    const char *t, *kr;                                                                       /* остатъкът от подадения текст */
    uint16_t s[BG_VHOD + 8], o[BG_IZHOD + 8]; int ns, no, po; int prelqlo;
    bg_neshto e[BG_NESHTA + 4]; int ne;
} bg_tekst;
int bg_otvori(bg_tekst *c, const void *tablici, size_t n);                                    /* 0 = добре */
void bg_podai(bg_tekst *c, const char *utf8, size_t n);                                       /* текстът трябва да остане в паметта */
int bg_sledva(bg_tekst *c, int32_t *id, int max, char *prochit, size_t pmax);                 /* брой звуци на следващото парче, 0 = край; prochit = как е прочетено */
const char *bg_zvuk(int32_t id);                                                              /* номер → знак, за показване */
#endif
