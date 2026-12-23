/* 22 050 → 48 000 Hz (320/147), прозорец на Кайзер, 24 отвода на фаза. Състоянието се пази между парчетата. */
#ifndef PREOBR_H
#define PREOBR_H
#include <math.h>
#include <string.h>
#define PR_L 320
#define PR_M 147
#define PR_N 24
#ifndef PR_PAMET
#define PR_PAMET
#endif
static PR_PAMET float pr_h[PR_L][PR_N];
typedef struct { float z[2 * PR_N]; int k, f; } pr_syst;
static double pr_i0(double x) { double s = 1, t = 1; for (int i = 1; i < 40; ++i) { t *= x / (2 * i) * (x / (2 * i)); s += t; } return s; }
static void pr_nachalo(void) {
    const int T = PR_L * PR_N; const double c = (T - 1) / 2.0, fc = 0.455 / PR_L, b = 7.0;
    for (int i = 0; i < T; ++i) { double t = i - c, w = 2 * i / (double)(T - 1) - 1, s = fabs(t) < 1e-9 ? 2 * fc : sin(2 * 3.14159265358979 * fc * t) / (3.14159265358979 * t); pr_h[i % PR_L][i / PR_L] = (float)(s * PR_L * pr_i0(b * sqrt(1 - w * w)) / pr_i0(b)); }
    for (int f = 0; f < PR_L; ++f) { float s = 0; for (int n = 0; n < PR_N; ++n) s += pr_h[f][n]; for (int n = 0; n < PR_N; ++n) pr_h[f][n] /= s; }
}
static void pr_nulirai(pr_syst *r) { memset(r, 0, sizeof *r); }
/* връща брой изходни проби; o трябва да побира n*48000/22050 + 2 */
static int pr_mini(pr_syst *r, const float *x, int n, float *o) {
    int m = 0; for (int i = 0; i < n; ++i) { r->k = (r->k + PR_N - 1) % PR_N; r->z[r->k] = r->z[r->k + PR_N] = x[i]; const float *z = r->z + r->k;
        while (r->f < PR_L) { const float *h = pr_h[r->f]; float s = 0; for (int q = 0; q < PR_N; ++q) s += h[q] * z[q]; o[m++] = s; r->f += PR_M; } r->f -= PR_L; } return m;
}
#endif
