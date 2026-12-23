/* Ограничител за говорителя: усилва говора с OGR_USIL и сваля усилването само около върховете, така че нищо не се отрязва.
 * Блокове от OGR_B проби (2 ms) и закъснение един блок. Усилването на всяка граница между два блока е ≤ допустимото и за двата, а между границите върви по права → изходът никога не минава OGR_TAVAN. */
#ifndef SILA_H
#define SILA_H
#include <math.h>
#include <string.h>
#define OGR_B 96
#ifndef OGR_USIL
#define OGR_USIL 2.5f                  /* +8 dB */
#endif
#define OGR_TAVAN 0.97f
#define OGR_VRYSHT 1.014f              /* връщане: ~6 dB за 100 ms */
typedef struct { float z[OGR_B], n[OGR_B], dz, g; int k; } ogr_syst;        /* z = блокът, който чака; n = този, който се пълни; dz = допустимото за z; g = усилването в началото на z */
static void ogr_nulirai(ogr_syst *s) { memset(s, 0, sizeof *s); s->dz = s->g = 1; }
/* o побира n + OGR_B; o може да е различен масив от x; връща броя изходни проби (кратен на OGR_B) */
static int ogr_mini(ogr_syst *s, const float *x, int n, float *o) {
    int m = 0; for (int i = 0; i < n; ++i) { s->n[s->k++] = x[i] * OGR_USIL; if (s->k < OGR_B) continue; s->k = 0;
        float v = 0; for (int j = 0; j < OGR_B; ++j) { float a = fabsf(s->n[j]); if (a > v) v = a; }
        float dn = v > OGR_TAVAN ? OGR_TAVAN / v : 1, g = s->g * OGR_VRYSHT; if (g > 1) g = 1; if (g > s->dz) g = s->dz; if (g > dn) g = dn;
        const float st = (g - s->g) / OGR_B; for (int j = 0; j < OGR_B; ++j) o[m++] = s->z[j] * (s->g + st * j);
        s->g = g; s->dz = dn; memcpy(s->z, s->n, sizeof s->z); } return m;
}
#endif
