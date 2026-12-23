/* Новото умножение срещу стария ред на смятане: трябва да съвпада бит в бит. gcc -O2 -Isrc konv_test.c src/saanotts.c src/saanotts_int8.c src/fft.c -lm */
#include "saanotts_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
__attribute__((noinline)) static void star(float *y, const float *x, const float *W, const float *b,
                   int cin, int cout, int ksz, int T, int t0, int t1) {
    const int pad = ksz / 2;
    const int Ty = t1 - t0;
    
    for (int o = 0; o < cout; ++o) {
        float *yo = y + (size_t)o * Ty;
        const float bias = b ? b[o] : 0.0f;
        for (int t = 0; t < Ty; ++t) yo[t] = bias;
        for (int i = 0; i < cin; ++i) {
            const float *xi = x + (size_t)i * T;
            const float *wk = W + ((size_t)o * cin + i) * ksz;
            for (int k = 0; k < ksz; ++k) {
                const float wv = wk[k];
                if (wv == 0.0f) continue;
                const int sh = k - pad;
                int ta = sh < 0 ? -sh : 0;      /* このタップが [0, T) の中で有効な t */
                int tb = sh > 0 ? T - sh : T;
                if (ta < t0) ta = t0;           /* 出力範囲 [t0, t1) と交わす */
                if (tb > t1) tb = t1;
                for (int t = ta; t < tb; ++t) yo[t - t0] += wv * xi[t + sh];
            }
        }
    }
    
    
}


static float r(void) { return (rand() / (float)RAND_MAX - 0.5f) * 3; }
int main(void) {
    static float x[400 * 64], W[400 * 50 * 7], b[400], y1[50 * 64 + 1], y2[50 * 64 + 1]; int gr = 0, n = 0; const int K[] = {1, 3, 5, 7}; srand(3);
    for (int z = 0; z < 20000; ++z) {
        int k = K[rand() % 4], cin = 1 + rand() % (z % 10 ? 40 : 304), cout = 1 + rand() % 50, T = 1 + rand() % 40, t0 = rand() % T, t1 = t0 + 1 + rand() % (T - t0); int sb = rand() % 5;
        for (int i = 0; i < cin * T; ++i) x[i] = r(); for (int i = 0; i < cin * cout * k; ++i) W[i] = rand() % 50 ? r() : 0; for (int i = 0; i < cout; ++i) b[i] = r(); memset(y1, 0x55, sizeof y1); memset(y2, 0x55, sizeof y2);
        star(y1, x, W, sb ? b : 0, cin, cout, k, T, t0, t1); saan_conv1d_r(y2, x, W, sb ? b : 0, cin, cout, k, T, t0, t1); ++n; if (memcmp(y1, y2, sizeof y1)) { if (!gr++) printf("разлика: k=%d cin=%d cout=%d T=%d [%d,%d)\n", k, cin, cout, T, t0, t1); }
    }
    printf("%d проби, различни: %d\n", n, gr); return gr > 0;
}
