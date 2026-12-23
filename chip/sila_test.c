/* gcc -O2 -o sila_test sila_test.c -lm; ./sila_test [звук.s16] [изход.s16]. Проверява: никога над тавана; тихото минава непроменено; резултатът не зависи от големината на парчетата. */
#include "sila.h"
#include <stdio.h>
#include <stdlib.h>
#define N 480000
static float x[N], a[N + OGR_B], b[N + OGR_B];
int main(int c, char **v) {
    int losho = 0; srand(5); ogr_syst s;
    for (int z = 0; z < 200; ++z) {
        float e = 0; for (int i = 0; i < N / 10; ++i) { if (rand() % 3000 == 0) e = rand() / (float)RAND_MAX * (z % 2 ? 3 : 0.3f); x[i] = e * (2.f * rand() / RAND_MAX - 1); }
        ogr_nulirai(&s); int n = ogr_mini(&s, x, N / 10, a), m = 0; float vr = 0; for (int i = 0; i < n; ++i) if (fabsf(a[i]) > vr) vr = fabsf(a[i]); if (vr > OGR_TAVAN + 1e-5f) { if (!losho++) printf("над тавана: %f\n", vr); }
        if (z % 2 == 0) for (int i = OGR_B; i < n; ++i) if (fabsf(a[i] - x[i - OGR_B] * OGR_USIL) > 1e-6f) { if (!losho++) printf("тихото е променено при %d\n", i); break; }
        ogr_nulirai(&s); for (int i = 0; i < N / 10;) { int k = 1 + rand() % 5000; if (k > N / 10 - i) k = N / 10 - i; m += ogr_mini(&s, x + i, k, b + m); i += k; } if (m != n || memcmp(a, b, n * sizeof *a)) { if (!losho++) printf("зависи от парчетата\n"); }
    }
    if (c > 1) { static short q[N]; FILE *f = fopen(v[1], "rb"); int n = fread(q, 2, N, f); fclose(f); double rx = 0, ry = 0; for (int i = 0; i < n; ++i) x[i] = q[i] / 32768.f; ogr_nulirai(&s); int m = ogr_mini(&s, x, n, a); int sv = 0; for (int i = OGR_B; i < m; ++i) { double u = x[i - OGR_B] * OGR_USIL; rx += u * u; ry += a[i] * a[i]; sv += fabs(u) > 0.02 && fabs(a[i]) < 0.98 * fabs(u); q[i] = (short)lrintf(a[i] * 32767); } printf("говор: +%.1f dB отгоре, свалено средно %.1f dB, пипнати проби %.0f %%\n", 20 * log10(OGR_USIL), 10 * log10(rx / ry), 100.0 * sv / m); if (c > 2) { f = fopen(v[2], "wb"); fwrite(q, 2, m, f); fclose(f); } }
    printf(losho ? "ИМА ГРЕШКИ: %d\n" : "всичко е вярно\n", losho); return losho > 0;
}
