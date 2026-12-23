/* Ударение по буквите на думата: малък двупосочен GRU (един или два слоя), тегла int8. C99, без malloc, еднакво на компютъра и на чипа. */
#ifndef BG_UDAR_H
#define BG_UDAR_H
#include <stddef.h>
#include <stdint.h>
#define UDM_MAXH 256
#define UDM_MAXN 32                                                                          /* по-дългата дума се чете по последните 32 букви */
typedef struct { const int16_t *vh; const float *b, *mv, *ml, *bn; const int8_t *wv, *w; } bg_udm_sl;
typedef struct { int h, sl; bg_udm_sl p[2][2]; const float *o; int8_t m[(2 * UDM_MAXN + 1) * UDM_MAXH + 16]; } bg_udm;
int bg_udm_otvori(bg_udm *m, const void *b, size_t n);                                        /* 0 = добре; данните трябва да са подравнени на 16 байта */
int bg_udm_koq(bg_udm *m, const uint8_t *bukvi, int n, uint32_t glasni);                      /* bukvi: 1..30; glasni: бит за всяка гласна; връща мястото на буквата с ударението */
int32_t bg_udm_umn(const int8_t *a, const int8_t *b, int n);                                  /* за сверката: n кратно на 16, двете подравнени на 16 */
int32_t bg_udm_umn_c(const int8_t *a, const int8_t *b, int n);
#endif
