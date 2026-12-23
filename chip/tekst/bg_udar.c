#include "bg_udar.h"
#include <string.h>
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#define VH_ML (1.0f / 1024)                                                                   /* входната таблица е int16 с тази стъпка */
static const uint8_t *vzemi(const uint8_t **p, size_t n) { const uint8_t *r = *p; *p += n + 15 & ~(size_t)15; return r; }
int bg_udm_otvori(bg_udm *m, const void *b, size_t n) {
    const uint8_t *p = b; memset(m, 0, sizeof *m); if (n < 16 || memcmp(p, "UDM2", 4) || (uintptr_t)b & 15) return -1;
    int h = p[4] | p[5] << 8, sl = p[6]; if (h < 16 || h > UDM_MAXH || h & 15 || sl < 1 || sl > 2) return -1;
#define KR(x) ((size_t)(x) + 15 & ~(size_t)15)
    size_t H = h, ob = KR(12 * H) + KR(4 * H) + 3 * H * H, z = 16 + 2 * (KR(31 * 6 * H) + ob) + (sl > 1 ? 2 * (2 * KR(12 * H) + 6 * H * H + ob) : 0) + 8 * H; if (n < z) return -1; p += 16;
    for (int s = 0; s < sl; ++s) for (int d = 0; d < 2; ++d) {
        bg_udm_sl *q = &m->p[s][d]; if (!s) q->vh = (const void *)vzemi(&p, 31 * 6 * H); else { q->b = (const void *)vzemi(&p, 12 * H); q->mv = (const void *)vzemi(&p, 12 * H); q->wv = (const void *)vzemi(&p, 6 * H * H); }
        q->ml = (const void *)vzemi(&p, 12 * H); q->bn = (const void *)vzemi(&p, 4 * H); q->w = (const void *)vzemi(&p, 3 * H * H);
    }
    m->o = (const void *)p; m->sl = sl; m->h = h; return 0;
}
/* tanh с дробно приближение; сигмоидата е през нея */
static inline float th(float x) { if (x > 4.97f) return 1; if (x < -4.97f) return -1; float q = x * x; return x * (135135 + q * (17325 + q * (378 + q))) / (135135 + q * (62370 + q * (3150 + 28 * q))); }
static inline float sg(float x) { return 0.5f + 0.5f * th(0.5f * x); }
int32_t bg_udm_umn_c(const int8_t *a, const int8_t *b, int n) { int32_t s = 0; for (int i = 0; i < n; ++i) s += a[i] * b[i]; return s; }
#if CONFIG_IDF_TARGET_ESP32P4 && !defined(BG_UDAR_BEZ_PIE)
static inline int32_t umn(const int8_t *a, const int8_t *b, int n) {                          /* по 16 умножения наведнъж; последната група е без четене напред; „cr“: командите приемат само x8–x15 */
    int32_t r; int k = (n >> 4) - 1;
    __asm__ volatile("esp.zero.xacc\n esp.vld.128.ip q0, %[a], 16\n esp.vld.128.ip q1, %[b], 16\n beqz %[k], 2f\n"
        "1: esp.vmulas.s8.xacc.ld.ip q0, %[a], 16, q0, q1\n esp.vld.128.ip q1, %[b], 16\n addi %[k], %[k], -1\n bnez %[k], 1b\n"
        "2: esp.vmulas.s8.xacc q0, q1\n esp.movx.r.xacc.l %[r]\n" : [r] "=cr"(r), [a] "+cr"(a), [b] "+cr"(b), [k] "+r"(k) : : "memory");
    return r;
}
#else
#define umn bg_udm_umn_c
#endif
int32_t bg_udm_umn(const int8_t *a, const int8_t *b, int n) { return umn(a, b, n); }
/* една буква: s е състоянието, q същото в int8, x входът от долния слой в int8 */
static void krachka(const bg_udm_sl *p, int h, const int16_t *v, const int8_t *x, float *s, int8_t *q) {
    float a[3]; for (int i = 0; i < h; ++i) {
        for (int g = 0; g < 3; ++g) { int j = g * h + i; a[g] = v ? v[j] * VH_ML : p->b[j] + p->mv[j] * umn(p->wv + j * 2 * h, x, 2 * h); }
        float r = sg(a[0] + p->ml[i] * umn(p->w + i * h, q, h)), z = sg(a[1] + p->ml[h + i] * umn(p->w + (h + i) * h, q, h));
        s[i] = z * s[i] + (1 - z) * th(a[2] + r * (p->ml[2 * h + i] * umn(p->w + (2 * h + i) * h, q, h) + p->bn[i]));
    }
    for (int i = 0; i < h; ++i) { float t = s[i] * 127; q[i] = (int8_t)(t < 0 ? t - 0.5f : t + 0.5f); }
}
int bg_udm_koq(bg_udm *m, const uint8_t *x, int n, uint32_t gl) {
    float t[UDM_MAXN] = {0}, s[UDM_MAXH]; int h = m->h; if (n > UDM_MAXN) n = UDM_MAXN;
    int8_t *M = (int8_t *)((uintptr_t)m->m + 15 & ~(uintptr_t)15), *q = M + 2 * n * h;
    for (int l = 0; l < m->sl; ++l) for (int d = 0; d < 2; ++d) {
        int gore = l == m->sl - 1; memset(s, 0, sizeof s); memset(q, 0, h);
        for (int k = 0; k < n; ++k) {
            int j = d ? n - 1 - k : k; if (gore && (d ? !(gl & ((2u << j) - 1)) : !(gl >> j))) break;      /* по-нататък няма гласни */
            krachka(&m->p[l][d], h, l ? 0 : m->p[0][d].vh + 3 * h * (x[j] <= 30 ? x[j] : 0), M + 2 * j * h, s, q);
            if (!gore) memcpy(M + (2 * j + d) * h, q, h); else if (gl >> j & 1) { float a = 0; for (int i = 0; i < h; ++i) a += m->o[d * h + i] * s[i]; t[j] += a; }
        }
    }
    int k = -1; for (int j = 0; j < n; ++j) if (gl >> j & 1 && (k < 0 || t[j] > t[k])) k = j; return k;
}
