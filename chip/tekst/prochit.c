/* prochit <tablici.bin> : текст от stdin → „прочит<TAB>звуци“ на ред; с втори аргумент „-n“ → номерата на звуците */
#include "bg_tekst.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static bg_tekst C; static char T[1 << 22], P[4096]; static int32_t I[2048];
int main(int n, char **v) {
    FILE *f = fopen(v[1], "rb"); if (!f) return 2; fseek(f, 0, SEEK_END); size_t z = (size_t)ftell(f); rewind(f); void *b = malloc(z); if (fread(b, 1, z, f) != z) return 2; int r = bg_otvori(&C, b, z); if (r) { fprintf(stderr, "таблици: %d\n", r); return 1; }
    int redove = n > 2 && (!strcmp(v[2], "-r") || !strcmp(v[2], "-p")), pr = redove && v[2][1] == 'p'; size_t k = 0;
    if (redove) { while (fgets(T, sizeof T, stdin)) { bg_podai(&C, T, strlen(T)); int m, p = 0; while ((m = bg_sledva(&C, I, 2048, P, sizeof P)) > 0) { if (p++) putchar(pr ? ' ' : '|'); if (pr) fputs(P, stdout); else for (int i = 1; i < m; ++i) fputs(bg_zvuk(I[i]), stdout); } putchar('\n'); } return 0; }
    k = fread(T, 1, sizeof T - 1, stdin); bg_podai(&C, T, k); int m;
    while ((m = bg_sledva(&C, I, 2048, P, sizeof P)) > 0) { if (n > 2) { for (int i = 0; i < m; ++i) printf("%d ", I[i]); putchar('\n'); } else { printf("%s\t", P); for (int i = 1; i < m; ++i) fputs(bg_zvuk(I[i]), stdout); putchar('\n'); } } return 0;
}
