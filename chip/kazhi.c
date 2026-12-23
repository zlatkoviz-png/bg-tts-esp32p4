/* kazhi <тегла.bin> <sv> <c|p> : номера на звуци от stdin → float32 PCM 22050 на stdout. c = накуп, p = поточно (както на чипа) */
#include "src/saanotts_stream.h"
#include "src/saanotts.h"
#include <stdio.h>
#include <stdlib.h>
static _Alignas(16) uint8_t A[256u << 20];
int main(int n, char **v) {
    if (n < 4) return 2;
    FILE *f = fopen(v[1], "rb"); if (!f) return 2;
    fseek(f, 0, SEEK_END); size_t z = (size_t)ftell(f); rewind(f); void *b = aligned_alloc(16, (z + 15) / 16 * 16); if (fread(b, 1, z, f) != z) return 2;
    static int32_t id[4096]; int32_t k = 0; while (k < 4096 && scanf("%d", &id[k]) == 1) ++k;
    saan_weights w; saan_arena a; saan_status s = saan_weights_open(&w, b, z); saan_arena_init(&a, A, sizeof A); float sv = (float)atof(v[2]);
    if (s == SAAN_OK && v[3][0] == 'c') { saan_output o; s = saan_synthesize(&w, &a, id, k, sv, &o); if (s == SAAN_OK) fwrite(o.pcm, 4, (size_t)o.n_samples, stdout); }
    else if (s == SAAN_OK) {
        saan_stream t; static float p[SAAN_CHUNK * SAAN_HOP]; int32_t m; s = saan_stream_init(&t, &w, &a, id, k, sv);
        while (s == SAAN_OK && (s = saan_stream_pull(&t, p, &m)) == SAAN_OK && m > 0) fwrite(p, 4, (size_t)m * SAAN_HOP, stdout);
        fprintf(stderr, "памет %zu байта за %d звука\n", a.peak, k);
    }
    if (s != SAAN_OK) { fprintf(stderr, "грешка: %s\n", saan_strerror(s)); return 1; }
    return 0;
}
