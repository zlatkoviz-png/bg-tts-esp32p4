/* Тон за малкия говорител: среже ниското (два пъти втори ред), едно наместване на средата и рафт за високото. Коефициенти по RBJ. Всичко на 0 = звукът не се пипа. */
#ifndef TON_H
#define TON_H
#include <math.h>
#include <string.h>
typedef struct { float nisko, f, g, q, vf, vg; int kanali; } ton_nastr;        /* nisko: Hz, под което се реже; f,g,q: среда (Hz, dB); vf,vg: високо (Hz, dB); kanali: 0 и двата, 1 само ляв, 2 само десен, 3 десният обърнат */
typedef struct { float b0, b1, b2, a1, a2, x1, x2, y1, y2; } ton_bk;
typedef struct { ton_bk b[4]; int n; } ton_syst;
static void ton_dobavi(ton_syst *s, double b0, double b1, double b2, double a0, double a1, double a2) { s->b[s->n++] = (ton_bk){(float)(b0 / a0), (float)(b1 / a0), (float)(b2 / a0), (float)(a1 / a0), (float)(a2 / a0), 0, 0, 0, 0}; }
static void ton_nachalo(ton_syst *s, const ton_nastr *t, float fs) {
    memset(s, 0, sizeof *s); const double pi = 3.14159265358979;
    if (t->nisko > 10) for (int i = 0; i < 2; ++i) { const double w = 2 * pi * t->nisko / fs, c = cos(w), a = sin(w) / (2 * (i ? 1.3066 : 0.5412)); ton_dobavi(s, (1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a); }        /* Бътъруърт, четвърти ред */
    if (t->g != 0 && t->f > 10 && t->q > 0) { const double A = pow(10, t->g / 40), w = 2 * pi * t->f / fs, c = cos(w), a = sin(w) / (2 * t->q); ton_dobavi(s, 1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A); }
    if (t->vg != 0 && t->vf > 10) { const double A = pow(10, t->vg / 40), w = 2 * pi * t->vf / fs, c = cos(w), a = sin(w) / 2 * sqrt(2), k = 2 * sqrt(A) * a; ton_dobavi(s, A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k), (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k); }
}
static void ton_mini(ton_syst *s, float *x, int n) { for (int j = 0; j < s->n; ++j) { ton_bk *b = s->b + j; for (int i = 0; i < n; ++i) { const float v = x[i], y = b->b0 * v + b->b1 * b->x1 + b->b2 * b->x2 - b->a1 * b->y1 - b->a2 * b->y2; b->x2 = b->x1; b->x1 = v; b->y2 = b->y1; b->y1 = y; x[i] = y; } } }
#endif
