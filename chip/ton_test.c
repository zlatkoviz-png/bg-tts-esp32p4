/* gcc -O2 -o ton_test ton_test.c -lm: чиста синусоида през тона срещу очакваното усилване */
#include "ton.h"
#include <stdio.h>
static float mer(const ton_nastr *t, float f) { static float x[48000]; ton_syst s; ton_nachalo(&s, t, 48000); for (int i = 0; i < 48000; ++i) x[i] = sinf(2 * 3.14159265f * fmodf(f * i / 48000, 1)); ton_mini(&s, x, 20000); ton_mini(&s, x + 20000, 28000); double e = 0; for (int i = 24000; i < 48000; ++i) e += x[i] * x[i]; return 10 * log10(e / 12000); }
#define OK(n, a, b, d) do { float a_ = (a); int k = fabsf(a_ - (b)) <= (d); l += !k; printf("%s %s: %.1f dB (очаквано %.1f)\n", k ? "да" : "НЕ", n, a_, (float)(b)); } while (0)
int main(void) { int l = 0; ton_nastr nula = {0}, n = {.nisko = 300}, s = {.f = 600, .g = -8, .q = 1}, v = {.vf = 2500, .vg = 6};
    OK("без промяна 100", mer(&nula, 100), 0, .02); OK("ниско 300: при 300", mer(&n, 300), -3, .2); OK("при 150", mer(&n, 150), -24.1, .5); OK("при 1500", mer(&n, 1500), 0, .1); OK("среда при 600", mer(&s, 600), -8, .1); OK("при 6000", mer(&s, 6000), 0, .3); OK("високо при 12000", mer(&v, 12000), 6, .2); OK("при 2500", mer(&v, 2500), 3, .2); OK("при 200", mer(&v, 200), 0, .1);
    puts(l ? "ИМА ГРЕШКИ" : "всичко е вярно"); return l > 0; }
