#include "bg_tekst.h"
#include <string.h>
#include <stdio.h>
typedef uint16_t U;
enum { GRAVE = 0x300, OSTRO = 0x301, BEZ = 0x331 };
static const char *const Z[42] = {"$", ";", ":", ",", ".", "!", "?", "—", "\"", " ", "a", "b", "d", "f", "i", "j", "k", "l", "m", "n", "p", "r", "s", "t", "u", "v", "x", "z", "ɔ", "ʤ", "ɛ", "ɡ", "ɫ", "ʦ", "ʃ", "ʧ", "ɤ", "ʒ", "ˈ", "ˌ", "ʲ", "'"};
enum { zA = 10, zB, zD, zF, zI, zJ, zK, zL, zM, zN, zP, zR, zS, zT, zU, zV, zX, zZ, zO, zDZH, zE, zG, zLT, zTS, zSH, zCH, zY, zZH, z1, z2, zJJ, zDZ = 60, zT_S = 61 };
const char *bg_zvuk(int32_t i) { return i >= 0 && i < 42 ? Z[i] : "?"; }

/* ── знаци ── */
static int cif(int c) { return c >= '0' && c <= '9'; }
static int kir(int c) { return c >= 0x400 && c <= 0x4ff; }
static int kirgol(int c) { return (c >= 0x410 && c <= 0x42f) || c == 0x40d || c == 0x400; }
static int latm(int c) { return c >= 'a' && c <= 'z'; }
static int latg(int c) { return c >= 'A' && c <= 'Z'; }
static int lat(int c) { return latm(c) || latg(c) || (c >= 0xc0 && c <= 0x24f && c != 0xd7 && c != 0xf7); }
static int znak(int c) { return c == GRAVE || c == OSTRO || c == BEZ; }
static int duma(int c) { return cif(c) || kir(c) || lat(c) || c == '_' || znak(c); }
static int praz(int c) { return c == ' ' || c == 0xa0 || c == '\t' || c == '\n' || c == '\r' || c == 0x202f || c == 0x2009; }
static int golqma(int c) { return kirgol(c) || latg(c); }
static int malka(int c) { return c >= 0x410 && c <= 0x42f ? c + 32 : c == 0x40d ? 0x45d : c == 0x400 ? 0x450 : latg(c) ? c + 32 : c; }
static int gl(int c) { return c == 0x430 || c == 0x435 || c == 0x438 || c == 0x43e || c == 0x443 || c == 0x44a || c == 0x44e || c == 0x44f || c == 0x45d || c == 0x450; }   /* аеиоуъюяѝѐ */
static int utf(const char **p, const char *k) {
    const uint8_t *s = (const uint8_t *)*p; int c = *s, n = c < 0x80 ? 1 : c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1; if (s + n > (const uint8_t *)k) { *p = k; return ' '; }
    if (n > 1) { c &= 0xff >> (n + 1); for (int i = 1; i < n; ++i) c = c << 6 | (s[i] & 63); } else if (c >= 0x80) c = ' ';
    *p += n; return c > 0xffff ? ' ' : c;
}
static size_t uputf(char *o, int c) { if (c < 0x80) { o[0] = (char)c; return 1; } if (c < 0x800) { o[0] = (char)(0xc0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); return 2; } o[0] = (char)(0xe0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
/* сравнява знаците от a (вече малки) с UTF-8 низ */
static int rav(const U *a, int n, const char *b) { const char *k = b + strlen(b); int i = 0; while (b < k) { int c = utf(&b, k); if (i >= n || a[i] != c) return 0; ++i; } return i == n; }
static int v_spisyk(const U *a, int n, const char *sp) { const char *k = sp + strlen(sp); while (sp < k) { const char *e = sp; while (e < k && *e != ' ') ++e; const char *p = sp; int i = 0, ok = 1; while (p < e) { int c = utf(&p, e); if (i >= n || a[i] != c) { ok = 0; break; } ++i; } if (ok && i == n) return 1; sp = e + 1; } return 0; }

/* ── таблици ── */
static uint32_t le(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
int bg_otvori(bg_tekst *c, const void *b, size_t n) {
    const uint8_t *p = b; memset(c, 0, sizeof *c); if (n < 16 || memcmp(p, "BGT1", 4)) return -1;
    static const char *const I[] = {"udar", "chisla", "krai", "darzhi", "mnogo", "dumi", "akr_bg", "akr_lat", "en", "dvoini", "udm"}; bg_red *r[] = {&c->udar, &c->chisla, &c->krai, &c->darzhi, &c->mnogo, &c->dumi, &c->akr_bg, &c->akr_lat, &c->en, &c->dvoini, &c->udm};
    uint32_t k = le(p + 4); if (16 + 16 * (size_t)k > n) return -1;
    for (uint32_t i = 0; i < k; ++i) for (int j = 0; j < 11; ++j) if (!strncmp((const char *)p + 16 + 16 * i, I[j], 8)) { uint32_t o = le(p + 24 + 16 * i), m = le(p + 28 + 16 * i); if ((size_t)o + m > n) return -1; r[j]->p = p + o; r[j]->n = m; }
    if (c->udm.p && bg_udm_otvori(&c->um, c->udm.p, c->udm.n)) return -3;
    return (c->udar.p || c->um.h) && c->krai.p ? 0 : -2;
}
static uint64_t mix(uint64_t h) { h ^= h >> 33; h *= 0xff51afd7ed558ccdULL; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ULL; return h ^ h >> 33; }
static int bukva(int c) { if (c == 0x44a) return 27; if (c == 0x44c) return 28; if (c == 0x44e) return 29; if (c == 0x44f) return 30; return c >= 0x430 && c <= 0x449 ? c - 0x430 + 1 : c; }
#define FNV0 0xcbf29ce484222325ULL
#define FNV(h, x) (((h) ^ (uint64_t)(x)) * 0x100000001b3ULL)
static uint64_t hesh(const U *w, int n) { uint64_t h = FNV0; while (n--) h = FNV(h, bukva(w[n])); return mix(h) >> 24; }
static uint64_t k5(const uint8_t *p) { return (uint64_t)p[0] << 32 | (uint64_t)p[1] << 24 | (uint64_t)p[2] << 16 | (uint64_t)p[3] << 8 | p[4]; }
static const uint8_t *tyrsi(bg_red r, int d, uint64_t h, int sm) { int a = 0, b = (int)(r.n / d) - 1; while (a <= b) { int m = (a + b) / 2; uint64_t x = k5(r.p + m * d) >> sm; if (x == h) return r.p + m * d; if (x < h) a = m + 1; else b = m - 1; } return 0; }
static int ima(bg_red r, const U *w, int n) { return tyrsi(r, 5, hesh(w, n), 0) != 0; }
static int udarenie(bg_tekst *c, const U *w, int n, int g) {                              /* най-дългата позната наставка решава; мястото е от края */
    if (c->um.h) { uint8_t b[32]; uint32_t m = 0; int o = n > 32 ? n - 32 : 0, i = 0; for (int j = o; j < n; ++j) { int q = bukva(w[j]); b[j - o] = (uint8_t)(q > 0 && q <= 30 ? q : 0); if (gl(w[j])) m |= 1u << (j - o); } int k = o + bg_udm_koq(&c->um, b, n - o, m); for (int j = 0; j < k; ++j) i += gl(w[j]) != 0; return i; }
    uint64_t H[34]; int k = 0; uint64_t h = FNV0; H[k++] = h; for (int i = n - 1; i >= 0 && k < 32; --i) H[k++] = h = FNV(h, bukva(w[i])); if (k == n + 1) H[k++] = FNV(h, 0);
    while (k--) { const uint8_t *p = tyrsi(c->udar, 5, mix(H[k]) >> 28, 4); if (p) { int i = g - 1 - (p[4] & 15); return i < 0 ? 0 : i; } } return g - 1;
}
static int red_tsv(bg_red r, const char *k, int n, const char **v) {                             /* двоично търсене в подреден текст „ключ<TAB>стойност“ */
    const char *p = (const char *)r.p; int a = 0, b = (int)r.n;
    while (a < b) { int m = (a + b) / 2; while (m > a && p[m - 1] != '\n') --m; int e = m; while (e < b && p[e] != '\n') ++e; int t = m; while (t < e && p[t] != '\t') ++t;
        int l = t - m, q = memcmp(p + m, k, l < n ? l : n); if (!q) q = l - n; if (!q) { *v = p + t + 1; return e - t - 1; } if (q < 0) a = e + 1; else b = m; } return -1;
}

/* ── писане в изхода ── */
static void pz(bg_tekst *c, int x) { if (c->no < BG_IZHOD) c->o[c->no++] = (U)x; else c->prelqlo = 1; }
static void pn(bg_tekst *c, const char *s, int n) { const char *k = s + n; while (s < k) pz(c, utf(&s, k)); }
static void ps(bg_tekst *c, const char *s) { pn(c, s, (int)strlen(s)); }

/* ── числа ── */
enum { gM, gF, gN, gP };
static const char *const ED[3][10] = {{"нула", "един", "два", "три", "четири", "пет", "шест", "седем", "осем", "девет"}, {"нула", "една", "две", "три", "четири", "пет", "шест", "седем", "осем", "девет"}, {"нула", "едно", "две", "три", "четири", "пет", "шест", "седем", "осем", "девет"}};
static const char *const NAD[10] = {"десет", "единайсет", "дванайсет", "тринайсет", "четиринайсет", "петнайсет", "шестнайсет", "седемнайсет", "осемнайсет", "деветнайсет"};
static const char *const DES[10] = {"", "", "двайсет", "трийсет", "четирсет", "педесет", "шейсет", "седемдесет", "осемдесет", "деведесет"};
static const char *const STO[10] = {"", "сто", "двеста", "триста", "четри стотин", "пет стотин", "шест стотин", "седем стотин", "осем стотин", "девет стотин"};
typedef struct { const char *s[12]; int n; } Ch;
static void do1000(Ch *q, int n, int g) { int h = n / 100, t = n / 10 % 10, u = n % 10; if (h) q->s[q->n++] = STO[h]; if (t == 1) q->s[q->n++] = NAD[u]; else { if (t) q->s[q->n++] = DES[t]; if (u) q->s[q->n++] = ED[g][u]; } }
static void sglobi(bg_tekst *c, const Ch *q, int i_) { for (int i = 0; i < q->n; ++i) { if (i) ps(c, i_ && i == q->n - 1 ? " и " : " "); ps(c, q->s[i]); } }
static void broi(bg_tekst *c, uint64_t n, int g) {
    if (g == gP) g = gN;
    if (!n) { ps(c, "нула"); return; }
    static const struct { uint64_t z; const char *e, *m; int g; } G[4] = {{1000000000000ULL, "един трилион", " трилиона", gM}, {1000000000ULL, "един милиард", " милиарда", gM}, {1000000ULL, "един милион", " милиона", gM}, {1000ULL, "хиляда", " хиляди", gF}};
    int br = 0, sys_i = 0; Ch low = {{0}, 0}; do1000(&low, (int)(n % 1000), g); uint64_t r = n; int posl = -1; for (int i = 0; i < 4; ++i) { if (r / G[i].z) posl = i; r %= G[i].z; } r = n; int obshto = 0; { uint64_t x = n; for (int i = 0; i < 4; ++i) { if (x / G[i].z) ++obshto; x %= G[i].z; } }
    for (int i = 0; i < 4; ++i) { uint64_t k = r / G[i].z; r %= G[i].z; if (!k) continue; Ch q = {{0}, 0}; if (k > 1) do1000(&q, (int)k, G[i].g);
        if (br) ps(c, !low.n && i == posl && !(obshto > 1 && k > 1 && q.n > 1) ? " и " : " ");
        if (k == 1) ps(c, G[i].e); else { sglobi(c, &q, 1); ps(c, G[i].m); } ++br; sys_i = i; }
    (void)sys_i; if (!low.n) return; if (br) ps(c, low.n == 1 ? " и " : " "); sglobi(c, &low, 1);
}
static void cifri(bg_tekst *c, const U *s, int n) { int k = 0; for (int i = 0; i < n; ++i) if (cif(s[i])) { if (k++) pz(c, ' '); ps(c, ED[gN][s[i] - '0']); } }
static uint64_t chis(const U *s, int n) { uint64_t v = 0; for (int i = 0; i < n; ++i) if (cif(s[i])) v = v * 10 + (s[i] - '0'); return v; }
static int brcif(const U *s, int n) { int k = 0; for (int i = 0; i < n; ++i) k += cif(s[i]); return k; }
static void broi_s(bg_tekst *c, const U *s, int n, int g) { if (brcif(s, n) >= 13) cifri(c, s, n); else broi(c, chis(s, n), g); }
static void redno(bg_tekst *c, int n, int g) {
    static const char *const E[10] = {"", "първ", "втор", "трет", "четвърт", "пет", "шест", "седм", "осм", "девет"}, *const T[10] = {"десет", "единайст", "дванайст", "тринайст", "четиринайст", "петнайст", "шестнайст", "седемнайст", "осемнайст", "деветнайст"}, *const D[10] = {"", "", "двайсет", "трийсет", "четиридесет", "петдесет", "шейсет", "седемдесет", "осемдесет", "деветдесет"}, *const S[10] = {"", "стот", "двестот", "тристот", "четиристот", "петстот", "шестстот", "седемстот", "осемстот", "деветстот"}, *const K[4] = {"и", "а", "о", "и"}, *const Q[4] = {"ен", "на", "но", "ни"}, *const H[4] = {"хиляден", "хилядна", "хилядно", "хилядни"};
    if (n <= 0 || n > 9999) { broi(c, (uint64_t)(n < 0 ? 0 : n), gN); return; }
    int th = n / 1000, h = n / 100 % 10, r = n % 100, t = r / 10, u = r % 10, k = 0;
    if (!r && !h) { if (th > 1) ps(c, ED[gF][th]); ps(c, H[g]); return; }
    if (th) { if (th > 1) { ps(c, ED[gF][th]); ps(c, " хиляди"); } else ps(c, "хиляда"); ++k; }
    if (!r) { if (k) ps(c, " и "); ps(c, S[h]); ps(c, Q[g]); return; }
    if (h) { if (k) ps(c, " "); ps(c, STO[h]); ++k; }
    if (t > 1 && u) { if (k) ps(c, " "); ps(c, DES[t]); ++k; }
    if (k) ps(c, " и ");
    ps(c, t == 1 ? T[u] : u ? E[u] : D[t]); ps(c, K[g]);
}
static void desetiletie(bg_tekst *c, int n) {                                                    /* 90-те → деветдесет(те) */
    int a = c->no; broi(c, (uint64_t)n, gN); static const char *const X[4][2] = {{"четирсет", "четиридесет"}, {"педесет", "петдесет"}, {"деведесет", "деветдесет"}, {"четри стотин", "четиристотин"}};
    for (int i = 0; i < 4; ++i) { int l = 0; const char *p = X[i][0], *k = p + strlen(p); while (p < k) { utf(&p, k); ++l; } if (c->no - a >= l && rav(c->o + c->no - l, l, X[i][0])) { c->no -= l; ps(c, X[i][1]); return; } }
    if (c->no - a > 7 && rav(c->o + c->no - 7, 7, " стотин")) { c->no -= 7; ps(c, "стотин"); }
}
static void drob(bg_tekst *c, const U *s, int n) { int k = 0; while (n && *s == '0') { if (k++) pz(c, ' '); ps(c, "нула"); ++s; --n; } if (n) { if (k) pz(c, ' '); broi_s(c, s, n, gN); } }

/* ── четене на входа ── */
#define S(i) ((i) >= 0 && (i) < c->ns ? c->s[i] : 0)
static int pr(bg_tekst *c, int p) { while (praz(S(p))) ++p; return p; }
static int lit(bg_tekst *c, int p, const char *t, int bezreg) {                            /* интервалът в образеца е „може и да го няма“; връща новото място или -1 */
    const char *k = t + strlen(t); while (t < k) { int x = utf(&t, k); if (x == ' ') { if (praz(S(p))) ++p; continue; } int y = S(p); if (y != x && !(bezreg && malka(y) == x)) return -1; ++p; } return p;
}
static int kraid(bg_tekst *c, int p) { while (cif(S(p))) ++p; return p; }
static int predna(bg_tekst *c, int p, U *w, int max, int *ot) { int e = p; while (e > 0 && praz(S(e - 1))) --e; if (e == p) return 0; int a = e; while (a > 0 && kir(S(a - 1))) --a; if (a == e || (a > 0 && duma(S(a - 1))) || e - a > max) return 0; for (int i = a; i < e; ++i) w[i - a] = (U)malka(S(i)); if (ot) *ot = a; return e - a; }
static int godina(bg_tekst *c, int p) { return kraid(c, p) - p == 4 && (S(p) == '1' || (S(p) == '2' && S(p + 1) == '0')); }
static int kraj_tekst(bg_tekst *c, int p) { return pr(c, p) >= c->ns; }
static void tochka(bg_tekst *c, int p) { int q = pr(c, p); if (q >= c->ns || (q > p && golqma(S(q)))) pz(c, '.'); }
static void sled_g(bg_tekst *c, int p) { int q = pr(c, p); if (q >= c->ns) pz(c, '.'); else if (q > p && golqma(S(q))) pz(c, ','); }                    /* „… 2026 г. Вълната“: край ли е на изречение, не се знае → кратка пауза */
static const char *const MES[12] = {"януари", "февруари", "март", "април", "май", "юни", "юли", "август", "септември", "октомври", "ноември", "декември"};
typedef struct { const char *z, *e, *m; int g; const char *sam; } Ed;                             /* знак, единствено, множествено, род, само (без число) */
static const Ed EDI[] = {
    {"кв. м.", "квадратен метър", "квадратни метра", gM, "квадратни метри"}, {"кв. км", "квадратен километър", "квадратни километра", gM, "квадратни километри"}, {"кв. м", "квадратен метър", "квадратни метра", gM, "квадратни метри"}, {"куб. м", "кубичен метър", "кубични метра", gM, "кубични метри"},
    {"км/ч", "километър в час", "километра в час", gM, "километри в час"}, {"km/h", "километър в час", "километра в час", gM, "километри в час"}, {"м/сек", "метър в секунда", "метра в секунда", gM, "метри в секунда"}, {"м/с", "метър в секунда", "метра в секунда", gM, "метри в секунда"},
    {"кВтч", "киловатчас", "киловатчаса", gM, "киловатчаса"}, {"kWh", "киловатчас", "киловатчаса", gM, "киловатчаса"}, {"кВт", "киловат", "киловата", gM, "киловати"}, {"kW", "киловат", "киловата", gM, "киловати"},
    {"км²", "квадратен километър", "квадратни километра", gM, "квадратни километри"}, {"км2", "квадратен километър", "квадратни километра", gM, "квадратни километри"}, {"см²", "квадратен сантиметър", "квадратни сантиметра", gM, "квадратни сантиметри"}, {"см2", "квадратен сантиметър", "квадратни сантиметра", gM, "квадратни сантиметри"}, {"см³", "кубичен сантиметър", "кубични сантиметра", gM, "кубични сантиметри"}, {"см3", "кубичен сантиметър", "кубични сантиметра", gM, "кубични сантиметри"},
    {"м²", "квадратен метър", "квадратни метра", gM, "квадратни метри"}, {"м2", "квадратен метър", "квадратни метра", gM, "квадратни метри"}, {"м³", "кубичен метър", "кубични метра", gM, "кубични метри"}, {"м3", "кубичен метър", "кубични метра", gM, "кубични метри"},
    {"млрд.", "милиард", "милиарда", gM, 0}, {"млн.", "милион", "милиона", gM, 0}, {"мин.", "минута", "минути", gF, 0}, {"сек.", "секунда", "секунди", gF, 0}, {"евро", "евро", "евро", gN, 0}, {"лв.", "лев", "лева", gM, 0}, {"лв", "лев", "лева", gM, 0}, {"гр.", "грам", "грама", gM, 0}, {"гр", "грам", "грама", gM, 0}, {"дка", "декар", "декара", gM, 0}, {"°C", "градус", "градуса", gM, 0}, {"°С", "градус", "градуса", gM, 0},
    {"км", "километър", "километра", gM, 0}, {"кг", "килограм", "килограма", gM, 0}, {"см", "сантиметър", "сантиметра", gM, 0}, {"мм", "милиметър", "милиметра", gM, 0}, {"мл", "милилитър", "милилитра", gM, 0}, {"мг", "милиграм", "милиграма", gM, 0}, {"ха", "хектар", "хектара", gM, 0}, {"г.", "година", "години", gF, 0}, {"ч.", "часа", "часа", gM, 0},
    {"%", "процент", "процента", gM, 0}, {"€", "евро", "евро", gN, 0}, {"$", "долар", "долара", gM, 0}, {"°", "градус", "градуса", gM, 0}, {"м", "метър", "метра", gM, 0}, {"л", "литър", "литра", gM, 0}, {0, 0, 0, 0, 0}};
static int sled_ed(int x) { return !x || praz(x) || x == '.' || x == ',' || x == ';' || x == ':' || x == '!' || x == '?' || x == ')' || x == '/'; }
static int edinica(bg_tekst *c, int p, const Ed **e) { for (const Ed *x = EDI; x->z; ++x) { int q = lit(c, p, x->z, 0); if (q > 0 && sled_ed(S(q))) { *e = x; return q; } } return -1; }
static int hilqdi(int w, int mark, int f, int nula) { return mark == '.' && f == 3 && w <= 3 && !nula; }
static void s_edinica(bg_tekst *c, int a, int b, int f, int fk, const Ed *e) {                   /* [a,b) цяло, [f,fk) дроб или f<0 */
    int pari = !strncmp(e->z, "лв", 4) || !strcmp(e->z, "€") || !strcmp(e->z, "евро") || !strcmp(e->z, "$"); uint64_t n;
    if (f >= 0 && pari && fk - f == 2 && chis(c->s + f, 2)) { int k = (int)chis(c->s + f, 2), lev = !strncmp(e->z, "лв", 4); n = chis(c->s + a, b - a); if (n) { broi(c, n, e->g); pz(c, ' '); ps(c, n == 1 ? e->e : e->m); ps(c, " и "); } broi(c, (uint64_t)k, lev ? gF : gM); pz(c, ' '); ps(c, lev ? (k == 1 ? "стотинка" : "стотинки") : (k == 1 ? "цент" : "цента")); return; }
    if (f >= 0 && hilqdi(b - a, S(b), fk - f, S(a) == '0')) { n = chis(c->s + a, b - a) * 1000 + chis(c->s + f, 3); f = -1; } else n = chis(c->s + a, b - a);
    if (f >= 0 && chis(c->s + f, fk - f)) { broi(c, n, gN); ps(c, " цяло и "); drob(c, c->s + f, fk - f); pz(c, ' '); ps(c, e->m); return; }
    if (brcif(c->s + a, b - a) >= 13) cifri(c, c->s + a, b - a); else broi(c, n, e->g);
    pz(c, ' '); ps(c, n == 1 ? e->e : e->m);
}
static int grupi(bg_tekst *c, int p) {                                                     /* край на числото, вкл. „10 000“ */
    int e = kraid(c, p); if (e - p > 3) return e; int k = e; while ((S(k) == ' ' || S(k) == 0xa0) && kraid(c, k + 1) - k - 1 == 3) k += 4; return k > e && !duma(S(k)) ? k : e;
}
static int god_dot(bg_tekst *c, int p) { int q; if (praz(S(p))) ++p; q = lit(c, p, "год.", 0); if (q < 0) q = lit(c, p, "г.", 0); return q; }
static void grupa_tel(bg_tekst *c, int a, int b) { int k = 0; while (a < b && S(a) == '0') { if (k++) pz(c, ' '); ps(c, "нула"); ++a; } if (a < b) { if (k) pz(c, ' '); broi(c, chis(c->s + a, b - a), gN); } }
static int telefon(bg_tekst *c, int p) {
    int e; if (p > 1 && (S(p - 1) == ' ' || S(p - 1) == 0xa0) && cif(S(p - 2))) return -1;
    if (S(p) == '0' && (S(p + 1) == '8' || S(p + 1) == '9') && kraid(c, p) - p == 10 && !duma(S(p + 10))) { grupa_tel(c, p, p + 4); ps(c, ", "); grupa_tel(c, p + 4, p + 7); ps(c, ", "); grupa_tel(c, p + 7, p + 10); return p + 10; }
    if (S(p) == '+') { e = lit(c, p, "+359", 0); if (e < 0) return -1; } else { if (S(p) != '0') return -1; e = kraid(c, p); if (e - p < 2 || e - p > 4) return -1; }
    int g[5][2], k = 0, q = e, br = S(p) == '+' ? 0 : e - p; while (k < 4 && (S(q) == ' ' || S(q) == 0xa0 || S(q) == '-' || S(q) == '/')) { int d = kraid(c, q + 1); if (d - q - 1 < 2 || d - q - 1 > 4) break; g[k][0] = q + 1; g[k][1] = d; br += d - q - 1; ++k; q = d; }
    if (!k || br < 8 || duma(S(q))) return -1;
    if (S(p) == '+') { ps(c, "плюс "); broi(c, 359, gN); } else grupa_tel(c, p, e);
    for (int i = 0; i < k; ++i) { ps(c, ", "); grupa_tel(c, g[i][0], g[i][1]); } return q;
}
static int chislo(bg_tekst *c, int p) {                                                          /* число на място p → новото място */
    int e = kraid(c, p), d = e - p, q, r; U w[24]; int nw, v = d <= 9 ? (int)chis(c->s + p, d) : -1, pred = S(p - 1);
    if ((q = telefon(c, p)) > 0) return q;
    if (d <= 2 && S(e) == '.') {                                                                 /* 15.10.2026 и 15.X.2026 */
        int m = 0, me = kraid(c, e + 1); if (me - e - 1 >= 1 && me - e - 1 <= 2) m = (int)chis(c->s + e + 1, me - e - 1);
        if (m >= 1 && m <= 12 && S(me) == '.' && kraid(c, me + 1) - me - 1 == 4) { r = me + 5; redno(c, v, gM); pz(c, ' '); ps(c, MES[m - 1]); pz(c, ' '); redno(c, (int)chis(c->s + me + 1, 4), gF); ps(c, " година"); if ((q = god_dot(c, r)) > 0) { sled_g(c, q); return q; } return r; }
    }
    if (d <= 2 && praz(S(e))) { int m = pr(c, e); for (int i = 0; i < 12; ++i) if ((q = lit(c, m, MES[i], 0)) > 0 && !duma(S(q))) {
        redno(c, v, gM); pz(c, ' '); ps(c, MES[i]); r = pr(c, q); if (r > q && kraid(c, r) - r == 4) { pz(c, ' '); redno(c, (int)chis(c->s + r, 4), gF); ps(c, " година"); r += 4; if ((q = god_dot(c, r)) > 0) { sled_g(c, q); return q; } q = pr(c, r); if ((q = lit(c, q, "година", 0)) > 0 && !duma(S(q))) return q; return r; } return q; } }
    nw = predna(c, p, w, 20, 0); int god = nw && v_spisyk(w, nw, "година годината години годините");
    if (godina(c, p)) { int a = pr(c, e), b = a, z = S(a); if (z == '-' || z == 0x2013 || z == 0x2014) b = a + 1; else if (a > e) { if ((q = lit(c, a, "или", 0)) > 0 || (q = lit(c, a, "и", 0)) > 0 || (q = lit(c, a, "до", 0)) > 0) b = praz(S(q)) ? q : a; }
        if (b > a) { b = pr(c, b); if (godina(c, b) && !duma(S(b + 4))) { q = god_dot(c, b + 4); if (q > 0 || (god && w[nw - 1] != 0x430)) { redno(c, v, gF); for (int i = e; i < b; ++i) pz(c, S(i)); redno(c, (int)chis(c->s + b, 4), gF); if (q > 0) { ps(c, " година"); sled_g(c, q); return q; } return b + 4; } } } }
    if (d == 3 || d == 4) {
        r = praz(S(e)) ? e + 1 : e; if ((q = lit(c, r, "г.", 0)) > 0) { redno(c, v, gF); ps(c, " година"); sled_g(c, q); return q; }
        r = pr(c, e); if (r > e && lit(c, r, "година", 0) > 0) { redno(c, v, gF); return e; }
        if (god && !duma(S(e))) { redno(c, v, gF); return e; }
    }
    if (godina(c, p) && nw && !duma(S(e))) { r = pr(c, e); int x = S(r); if (v_spisyk(w, nw, "през в във от до след преди около към между") && (r >= c->ns || x == '.' || x == ',' || x == ';' || x == ':' || x == '!' || x == '?' || x == ')' || x == ']' || x == 0xbb || x == 0x201c || x == 0x201d || x == 0x2014 || x == 0x2013)) { redno(c, v, gF); return e; }
        if (rav(w, nw, "през") && S(e) != '-') { static const char *const NE[] = {"%", "души", "човека", "километра", "метра", "лв", "лева", "евро", "долара", "години", "часа", "дни", "пъти", 0}; int ne = 0; for (int i = 0; NE[i]; ++i) ne |= lit(c, r, NE[i], 0) > 0; if (!ne) { redno(c, v, gF); return e; } } }
    if (d >= 2 && d <= 4 && (q = lit(c, e, "-те", 0)) > 0 && !duma(S(q))) { desetiletie(c, v); ps(c, "те"); return q; }
    if (d <= 2 && S(e) == ':' && kraid(c, e + 1) - e - 1 == 2) { int m = (int)chis(c->s + e + 1, 2); q = e + 3; r = lit(c, praz(S(q)) ? q + 1 : q, "ч.", 0); broi(c, (uint64_t)v, gM); if (r > 0) ps(c, " часа"); if (m) { ps(c, " и "); broi(c, (uint64_t)m, gF); if (r > 0) ps(c, m == 1 ? " минута" : " минути"); } if (r > 0) { tochka(c, r); return r; } return q; }
    int okb = pred != '.' && pred != ',';
    if (okb && d <= 2 && (S(e) == '.' || S(e) == ',') && kraid(c, e + 1) - e - 1 == 2) { int m = (int)chis(c->s + e + 1, 2); q = e + 3; r = lit(c, praz(S(q)) ? q + 1 : q, "ч.", 0); int z = pr(c, q); if (v <= 24 && m <= 59) {
        if (r > 0) { broi(c, (uint64_t)v, gM); ps(c, " часа"); if (m) { ps(c, " и "); broi(c, (uint64_t)m, gF); ps(c, m == 1 ? " минута" : " минути"); } tochka(c, r); return r; }
        if (z > q && (((r = lit(c, z, "часа", 0)) > 0 && !duma(S(r))) || ((r = lit(c, z, "час", 0)) > 0 && !duma(S(r))) || ((r = lit(c, z, "часът", 0)) > 0 && !duma(S(r))))) { broi(c, (uint64_t)v, gM); if (m) { ps(c, " и "); broi(c, (uint64_t)m, gF); } return q; } } }
    if (S(e) == '-') { static const struct { const char *s; int g; const char *k; } SU[] = {{"ният", gP, "ят"}, {"ния", gP, "я"}, {"ият", gM, "ят"}, {"ия", gM, "я"}, {"ят", gM, "ят"}, {"я", gM, "я"}, {"ти", gM, ""}, {"ви", gM, ""}, {"ри", gM, ""}, {"ми", gM, ""}, {"ен", gM, ""}, {"ра", gF, ""}, {"та", gF, ""}, {"ва", gF, ""}, {"ма", gF, ""}, {"на", gF, ""}, {"во", gN, ""}, {"то", gN, ""}, {"мо", gN, ""}, {"ро", gN, ""}, {"но", gN, ""}, {"ни", gP, ""}, {"и", gM, ""}, {"а", gF, ""}, {"о", gN, ""}, {0, 0, 0}};
        for (int i = 0; SU[i].s; ++i) if ((q = lit(c, e + 1, SU[i].s, 0)) > 0 && !duma(S(q))) { if (v < 0) broi_s(c, c->s + p, d, gN); else redno(c, v, SU[i].g); ps(c, SU[i].k); return q; } }
    if (okb) {
        int b = grupi(c, p), f = -1, fk = b; const Ed *x; if ((S(b) == '.' || S(b) == ',') && cif(S(b + 1))) { f = b + 1; fk = kraid(c, f); }
        for (int opit = 0; opit < 2; ++opit) { int z = opit ? b : fk; if (opit && f < 0) break; q = edinica(c, praz(S(z)) ? z + 1 : z, &x); if (q > 0) { s_edinica(c, p, b, opit ? -1 : f, fk, x); if (x->z[strlen(x->z) - 1] == '.') tochka(c, q); return q; } }
        if (f > 0 && !duma(S(fk)) && !((S(fk) == '.' || S(fk) == ',') && cif(S(fk + 1)))) {
            int wh = (int)chis(c->s + p, b - p), fr = (int)chis(c->s + f, fk - f > 4 ? 4 : fk - f); U w2[4]; int n2 = predna(c, p, w2, 3, 0);
            if (!(S(b) == '.' && b - p <= 2 && fk - f <= 2 && wh >= 1 && wh <= 31 && fr >= 1 && fr <= 12 && S(fk) == '.' && n2 && rav(w2, n2, "на"))) {
                if (hilqdi(b - p, S(b), fk - f, S(p) == '0')) broi(c, chis(c->s + p, b - p) * 1000 + chis(c->s + f, 3), gN); else { broi_s(c, c->s + p, b - p, gN); ps(c, " цяло и "); drob(c, c->s + f, fk - f); } return fk; } }
        if (!duma(S(b))) { broi_s(c, c->s + p, b - p, gN); return b; }
    }
    if (d <= 4) broi(c, chis(c->s + p, d), gN); else cifri(c, c->s + p, d);
    if (kir(S(e)) || lat(S(e))) pz(c, ' ');
    return e;
}

/* ── съкращения ── */
typedef struct { const char *z, *d; int u; } Sk;                                                 /* u: 1 = после интервал, 2 = после интервал и главна */
static const Sk SK[] = {{"т. е.", "тоест", 0}, {"т. нар.", "така наречен", 0}, {"и т. н.", "и така нататък", 0}, {"и др.", "и други", 0}, {"пр. н. е.", "преди новата ера", 0}, {"сл. Хр.", "след Христа", 0}, {"пр. Хр.", "преди Христа", 0}, {"д-р", "доктор", 3}, {"проф.", "професор", 0}, {"доц.", "доцент", 0}, {"инж.", "инженер", 0}, {"ул.", "улица", 0}, {"бул.", "булевард", 0}, {"гр.", "град", 0}, {"с.", "село", 2}, {"обл.", "област", 0}, {"млн.", "милиона", 0}, {"млрд.", "милиарда", 0}, {"хил.", "хиляди", 0}, {"вкл.", "включително", 0}, {"напр.", "например", 0}, {"стр.", "страница", 0}, {"чл.", "член", 0}, {"ал.", "алинея", 0}, {"ет.", "етаж", 1}, {"ап.", "апартамент", 1}, {"бл.", "блок", 1}, {"вх.", "вход", 1}, {0, 0, 0}};
static int sykr(bg_tekst *c, int p) { for (const Sk *x = SK; x->z; ++x) { int q = lit(c, p, x->z, 0); if (q < 0 && x->u == 3) q = lit(c, p, "Д-р", 0); if (q < 0) continue; if (x->u == 3 && duma(S(q))) continue; if ((x->u == 1 || x->u == 2) && !praz(S(q))) continue; if (x->u == 2 && !kirgol(S(pr(c, q)))) continue; ps(c, x->d); if (x->u != 3 && kraj_tekst(c, q)) pz(c, '.'); return q; } return -1; }
static const char *const BUK[30] = {"а", "бе", "ве", "ге", "де", "е", "же", "зе", "и", "й", "ка", "ле", "ме", "не", "о", "пе", "ре", "се", "те", "у", "фе", "ха", "це", "че", "ше", "ще", "ъ", "ь", "ю", "я"};
static void posl_ud(bg_tekst *c, int a) { int k = -1; for (int i = a; i < c->no; ++i) { if (gl(c->o[i])) k = i; if (c->o[i] == GRAVE) return; } if (k < 0) return; int d = c->o[k] == 0x438 && (k == a || !kir(c->o[k - 1])) ? OSTRO : GRAVE; pz(c, 0); if (c->prelqlo) return; memmove(c->o + k + 2, c->o + k + 1, sizeof(U) * (size_t)(c->no - k - 2)); c->o[k + 1] = (U)d; }
static void po_bukvi(bg_tekst *c, int p, int n) { int a = 0; for (int i = 0; i < n; ++i) { int x = malka(S(p + i)); if (i) pz(c, ' '); a = c->no; int j = x == 0x44e ? 28 : x == 0x44f ? 29 : x == 0x44a ? 26 : x == 0x44c ? 27 : x == 0x45d ? 8 : x - 0x430; if (j >= 0 && j < 30) ps(c, BUK[j]); } posl_ud(c, a); }
static int chetivo(const U *w, int n) {                                                          /* може ли съкращението да се прочете като дума (БАН, НАТО) */
    static const char ON[] = "б бд бл бр в вб вг вгл вгн вгр вд вдл вж вз взр вк вкл вл вм вн вп впл впр вр вс всл всм вст вт втв втр вц вч вш г гв гл гм гн гр д дв дж дз дл дн др ж жв жл жр з зв здр зл зм зн зр й к кв кл км кн кр кс л м мл мн мр н нр п пл пн пр пс пт пч р с сб сбл сбр св свл свр сг сгл сгр сд сдр ск скв скл скр сл см смр сн сп спл спр ср ст стр сф сх схв схр сц сч т тв тл тр ф фл фр х хв хвр хл хр ц цв цр ч чл чр ш шв шк шл шм шп щ щр";
    int i = 0, v = 0; for (int k = 0; k < n; ++k) v += gl(w[k]); if (n < 3 || !v) return 0; while (i < n && !gl(w[i])) ++i; if (i && !v_spisyk(w, i, ON)) return 0; int e = n; while (e && !gl(w[e - 1])) --e; if (n - e > 2) return 0;
    for (int k = i; k < n;) { int j = k, g = gl(w[k]); while (j < n && gl(w[j]) == g) ++j; if (!g && j - k > 2) return 0; if (g) for (int a = k; a < j; ++a) for (int b = a + 1; b < j; ++b) if (w[a] == w[b]) return 0; k = j; }
    return !(n == 3 && gl(w[0]) && !gl(w[1]) && !gl(w[2]));
}

/* ── латиница ── */
static const char *const LB[26] = {"ей", "би", "си", "ди", "и", "еф", "джи", "ейч", "ай", "джей", "кей", "ел", "ем", "ен", "о", "пи", "кю", "ар", "ес", "ти", "ю", "ви", "дабълю", "екс", "уай", "зет"};
static void lat_bukvi(bg_tekst *c, const char *w, int n) { int a = c->no, i = 0; for (; i < n && w[i] >= 'A' && w[i] <= 'Z'; ++i) { if (i) pz(c, ' '); a = c->no; if (w[i] == 'W') ps(c, "да\u0300бълю"); else ps(c, LB[w[i] - 'A']); } if (i == n) posl_ud(c, a); else { uint64_t v = 0; for (; i < n; ++i) v = v * 10 + (uint64_t)(w[i] - '0'); pz(c, ' '); broi(c, v, gM); } }
static void lat_duma(bg_tekst *c, const char *w, int n) {
    char m[64] = {0}; const char *v; if (n > 63) n = 63; int l, gol = 1; for (int i = 0; i < n; ++i) { m[i] = w[i] >= 'A' && w[i] <= 'Z' ? (char)(w[i] + 32) : w[i]; if (!(w[i] >= 'A' && w[i] <= 'Z')) gol = 0; }
    if (c->en.p && (l = red_tsv(c->en, m, n, &v)) >= 0) { pn(c, v, l); return; }
    if (n > 2 && m[n - 1] == 's' && m[n - 2] == '\'') { if (c->en.p && (l = red_tsv(c->en, m, n - 2, &v)) >= 0) { pn(c, v, l); ps(c, "с"); return; } }
    if (gol && n >= 2 && n <= 5) { lat_bukvi(c, w, n); return; }
    for (int i = 1; i < n; ++i) { int a = w[i - 1], b = w[i], b1 = i + 1 < n ? w[i + 1] : 0; if ((latm(a) && latg(b)) || (latg(a) && latg(b) && latm(b1))) { lat_duma(c, w, i); pz(c, ' '); lat_duma(c, w + i, n - i); return; } }
    static const char *const T2[][2] = {{"sh", "ш"}, {"ch", "ч"}, {"zh", "ж"}, {"ts", "ц"}, {"ya", "я"}, {"yu", "ю"}, {"ph", "ф"}, {"th", "т"}, {"oo", "у"}, {"ee", "и"}, {"ck", "к"}, {"qu", "кв"}, {0, 0}}; static const char *const T1[26] = {"а", "б", "к", "д", "е", "ф", "г", "х", "и", "дж", "к", "л", "м", "н", "о", "п", "к", "р", "с", "т", "у", "в", "у", "кс", "и", "з"};
    int gl_ = 0; for (int i = 0; i < n; ++i) gl_ |= strchr("aeiouy", m[i]) != 0; if (!gl_ && n <= 5) { char g[8]; int k = 0; for (int i = 0; i < n; ++i) if (latm(m[i])) g[k++] = (char)(m[i] - 32); lat_bukvi(c, g, k); return; }     /* www, bg, tv: по букви */
    for (int i = 0; i < n;) { int k = 0; for (int j = 0; T2[j][0]; ++j) if (i + 1 < n && m[i] == T2[j][0][0] && m[i + 1] == T2[j][0][1]) { ps(c, T2[j][1]); i += 2; k = 1; break; } if (!k) { if (latm(m[i])) ps(c, T1[m[i] - 'a']); ++i; } }
}
static int rimsko(const U *w, int n) { static const char *const R[] = {"", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX"}; int x = 0, i = 0; while (i < n && i < 3 && w[i] == 'X') { ++x; ++i; } for (int k = 0; k < 10; ++k) if (rav(w + i, n - i, R[k])) return x * 10 + k; return 0; }
static int latinica(bg_tekst *c, int p) {
    int e = p, b = 0, gg = 1; char w[64]; U r[12]; int pred = S(p - 1); while ((lat(S(e)) || cif(S(e)) || ((S(e) == '\'' || S(e) == 0x2019) && lat(S(e + 1)))) && e - p < 60) { int x = S(e); w[b++] = x == 0x2019 ? '\'' : x < 128 ? (char)x : 'e'; ++e; } w[b] = 0;
    int k = 0; while (k < b && k < 9 && (w[k] == 'I' || w[k] == 'V' || w[k] == 'X')) { r[k] = (U)w[k]; ++k; } int v = k == b ? rimsko(r, k) : 0;
    if (v && !duma(S(e)) && pred != '+') { U a[24], d[24]; int na = predna(c, p, a, 20, 0), q = pr(c, e), nd = 0; int ot = 0; na = predna(c, p, a, 20, &ot); while (nd < 20 && kir(S(q + nd))) { d[nd] = (U)malka(S(q + nd)); ++nd; } if (q == e) nd = 0;
        static const char ME[] = "глава част том книга клас действие песен раздел", FE[] = "глава част книга серия песен сцена картина точка година световна олимпиада", NE[] = "действие издание поле ниво място";
        if (b > 1 || (na > 1 && kirgol(S(ot)) && !kirgol(S(ot + 1))) || v_spisyk(a, na, ME) || v_spisyk(d, nd, ME) || rav(d, nd, "век") || (rav(d, nd, "в") && S(q + 1) == '.')) {
            int g = v_spisyk(a, na, FE) || v_spisyk(d, nd, FE) ? gF : v_spisyk(a, na, NE) || v_spisyk(d, nd, NE) ? gN : nd >= 3 && (d[nd - 1] == 0x430 || d[nd - 1] == 0x44f) && !(d[0] == 0x432 && d[1] == 0x435 && d[2] == 0x43a) ? gF : gM; redno(c, v, g); return e; } }
    int bk = 0; while (bk < b && latg(w[bk])) ++bk; int cf = bk; while (cf < b && cif(w[cf])) ++cf; gg = cf == b && ((bk >= 2 && bk <= 6 && b - bk <= 3) || (bk == 1 && b > 1 && b - bk <= 3));
    if (gg && pred != '-') { const char *t; int l; if (!strcmp(w, "OK")) { ps(c, "оке\u0300й"); return e; } if (c->akr_lat.p && (l = red_tsv(c->akr_lat, w, b, &t)) >= 0) { pn(c, t, l); return e; }
        int g = 0, ch = b >= 4 && bk == b, s = 0; for (int i = 0; i < bk; ++i) { int y = strchr("AEIOUY", w[i]) != 0; g += y; s = y ? 0 : s + 1; if (s >= 3) ch = 0; }
        if ((ch && g >= 2) || (bk == b && strstr(" STOP SALE HELP WOW LOVE GAME OVER FREE OPEN CLOSED EXIT BOSS PUSH PULL YES NEW HELLO THE END SORRY PLEASE POLICE TAXI HOTEL ", w) && b > 2)) { for (int i = 0; i < b; ++i) w[i] = (char)(w[i] + 32); lat_duma(c, w, b); return e; }
        lat_bukvi(c, w, b); return e; }
    for (int i = 0; i < b;) { int j = i, d = cif(w[i]); while (j < b && cif(w[j]) == d) ++j; if (i) pz(c, ' '); if (d) { uint64_t n = 0; for (int q = i; q < j && q < i + 15; ++q) n = n * 10 + (uint64_t)(w[q] - '0'); broi(c, n, gN); } else lat_duma(c, w + i, j - i); i = j; }
    return e;
}

/* ── изговорни числителни (единадесет → единайсет) ── */
static int izgovor(bg_tekst *c, int p, int e) {
    U w[24]; int n = e - p; if (n < 7 || n > 20) return 0; for (int i = 0; i < n; ++i) w[i] = (U)malka(S(p + i));
    static const char *const X[][2] = {{"двадесет", "двайсет"}, {"тридесет", "трийсет"}, {"четиридесет", "четирсет"}, {"петдесет", "педесет"}, {"шестдесет", "шейсет"}, {"деветдесет", "деведесет"}, {"четиристотин", "четри стотин"}, {"петстотин", "пет стотин"}, {"шестстотин", "шест стотин"}, {"седемстотин", "седем стотин"}, {"осемстотин", "осем стотин"}, {"деветстотин", "девет стотин"}, {0, 0}};
    for (int i = 0; X[i][0]; ++i) if (rav(w, n, X[i][0])) { ps(c, X[i][1]); return 1; }
    static const char *const O[] = {"един", "два", "три", "четири", "пет", "шест", "седем", "осем", "девет", 0}; static const char *const K[] = {"и", "а", "о", "ия", "ият", "ата", "ото", "ите", 0};
    for (int i = 0; O[i]; ++i) { int l = 0; const char *q = O[i], *k = q + strlen(q); while (q < k) { utf(&q, k); ++l; } if (n < l + 6 || !rav(w, l, O[i])) continue; int d = n >= l + 7 && rav(w + l, 7, "надесет") ? 7 : rav(w + l, 6, "найсет") ? 6 : 0; if (!d) continue; if (n == l + d) { ps(c, O[i]); ps(c, "найсет"); return 1; }
        for (int j = 0; K[j]; ++j) if (rav(w + l + d, n - l - d, K[j])) { ps(c, O[i]); ps(c, "найст"); ps(c, K[j]); return 1; } } return 0;
}

/* ── целият абзац: числа, съкращения, чужди думи → само български думи и препинателни знаци ── */
static void izpishi(bg_tekst *c) {
    c->no = c->po = 0; c->prelqlo = 0; int p = 0, q;
    while (p < c->ns) {
        int x = S(p), pred = S(p - 1), nach = !duma(pred) && pred != '+';
        if (cif(x)) { p = chislo(c, p); continue; }
        if (x == '+' && nach && (q = telefon(c, p)) > 0) { p = q; continue; }
        if (x == '+') { int b = S(p + 1); if (gl(malka(b)) && (!pred || !duma(pred) || kir(pred))) pz(c, '+'); else if (!kir(pred) && !kir(b)) ps(c, " плюс "); ++p; continue; }
        if (x == '^') { if (c->no && gl(malka(c->o[c->no - 1]))) pz(c, GRAVE); ++p; continue; }                                   /* вълна^ */
        if ((x == 0x20ac || x == '$') && nach) { int a = praz(S(p + 1)) ? p + 2 : p + 1; if (cif(S(a))) { int b = grupi(c, a), f = -1, fk = b; if ((S(b) == '.' || S(b) == ',') && cif(S(b + 1))) { f = b + 1; fk = kraid(c, f); } const Ed *y = EDI; while (strcmp(y->z, x == '$' ? "$" : "€")) ++y; s_edinica(c, a, b, f, fk, y); p = fk; continue; } }
        if (x == '=') { ps(c, " равно "); ++p; continue; } if (x == '@') { ps(c, " кльомба "); ++p; continue; } if (x == '#') { ps(c, " диез "); ++p; continue; } if (x == '&') { ps(c, " и "); ++p; continue; }
        if (x == 0x2116) { ps(c, "номер "); ++p; while (praz(S(p))) ++p; continue; }
        if (x == '.' && cif(pred) && cif(S(p + 1))) { ps(c, " точка "); ++p; continue; }                                         /* версия 2.9.0 */
        if (x == '.' && lat(pred) && lat(S(p + 1))) { ps(c, " точка "); ++p; continue; }                                         /* www.innosmart.bg */
        if (nach || pred == '/') { const Ed *y; int a = x == '/' ? (praz(S(p + 1)) ? p + 2 : p + 1) : p; if ((x == '/' || (pred != '.' && pred != ',')) && (kir(S(a)) || lat(S(a))) && (q = edinica(c, a, &y)) > 0 && y->sam) { U w[8]; int n; if (x == '/') { ps(c, " на "); ps(c, y->e); } else { n = predna(c, p, w, 6, 0); ps(c, n && (rav(w, n, "на") || rav(w, n, "за")) ? y->e : y->sam); } p = q; continue; } }
        if (kir(x) && nach) {
            int e = p, g = 0, rim = 1; if ((q = sykr(c, p)) > 0) { p = q; continue; }
            while (kir(S(e)) || znak(S(e)) || S(e) == 'X' || S(e) == 'I' || S(e) == 'V') { g += kirgol(S(e)); if (S(e) != 0x425 && S(e) != 'X' && S(e) != 'I' && S(e) != 'V') rim = 0; ++e; } int n = e - p;
            if (rim && n >= 2 && n <= 7) { U r[8]; for (int i = 0; i < n; ++i) r[i] = S(p + i) == 0x425 ? 'X' : S(p + i); int v = rimsko(r, n); if (v) { redno(c, v, gM); p = e; continue; } }
            e = p; while (kir(S(e)) || znak(S(e)) || S(e) == '+' || S(e) == '^') ++e; n = e - p;
            if (g == n && n >= 2 && n <= 6 && !duma(S(e))) { char k[32]; U m[8]; size_t l = 0; for (int i = 0; i < n; ++i) { l += uputf(k + l, S(p + i)); m[i] = (U)malka(S(p + i)); } const char *t; int z;
                if (c->akr_bg.p && (z = red_tsv(c->akr_bg, k, (int)l, &t)) >= 0) pn(c, t, z); else if ((n >= 4 && c->dumi.p && ima(c->dumi, m, n)) || chetivo(m, n)) for (int i = 0; i < n; ++i) pz(c, m[i]); else po_bukvi(c, p, n); p = e; continue; }
            if (n == 1 && kirgol(x) && !gl(malka(x)) && x != 0x412 && x != 0x421 && x != 0x42c) { po_bukvi(c, p, 1); p = e; continue; }
            if ((x == 0x412 || x == 0x421) && n == 1 && (pred == 0x201e || pred == 0x201c || pred == '"' || pred == 0xab) && (S(e) == 0x201c || S(e) == 0x201d || S(e) == '"' || S(e) == 0xbb)) { po_bukvi(c, p, 1); p = e; continue; }
            if (izgovor(c, p, e)) { p = e; continue; }
            int gs = 0, mv = 0; for (int i = 1; i < n; ++i) { gs += kirgol(S(p + i)); mv += kirgol(S(p + i)) && gl(malka(S(p + i))); }                            /* вълнА: една главна гласна вътре = ударение */
            for (int i = 0; i < n; ++i) { int y = S(p + i); if (y == '^') { if (i && gl(malka(S(p + i - 1)))) pz(c, GRAVE); continue; } if (y == 0x450 || y == 0x400) { pz(c, 0x435); pz(c, GRAVE); continue; } if (y == 0x45d || y == 0x40d) { pz(c, 0x438); pz(c, GRAVE); continue; }
                if (y == 0x44b) y = 0x438; else if (y == 0x44d) y = 0x435; else if (y == 0x451 || y == 0x401) { pz(c, i && !gl(malka(S(p + i - 1))) ? 0x44c : 0x439); y = 0x43e; } else if (y == 0x456 || y == 0x457) y = 0x438; else if (y == 0x454) y = 0x435; else if (znak(y)) ; else if ((y > 0x451 && y != 0x45d) || (y < 0x410 && y != 0x40d)) continue;
                pz(c, y); if (i && gs == 1 && mv == 1 && kirgol(y)) pz(c, GRAVE); }
            p = e; continue;
        }
        if (lat(x) && !lat(pred)) { p = latinica(c, p); continue; }
        if (x == 0x201e || x == 0x201c || x == 0x201d || x == 0xab || x == 0xbb) x = '"'; else if (x == 0x2018 || x == 0x2019) x = '\''; else if (x == 0x2013) x = 0x2014; else if (x == 0x2010 || x == 0x2011) x = '-';
        pz(c, praz(x) || !(kir(x) || znak(x) || x == 0x2014 || x == 0x2026 || (x < 128 && strchr(".,!?;:-\"'()", x))) ? ' ' : x); ++p;
    }
}

/* ── дума → звуци ── */
typedef struct { uint8_t z, g, m, u; } Zv;                                                       /* звук, гласна?, мек?, ударена? */
static int obez(int z) { switch (z) { case zB: return zP; case zD: return zT; case zG: return zK; case zV: return zF; case zZ: return zS; case zZH: return zSH; case zDZ: return zT_S; case zDZH: return zCH; default: return z; } }
static int ozv(int z) { switch (z) { case zP: return zB; case zT: return zD; case zK: return zG; case zF: return zV; case zS: return zZ; case zSH: return zZH; case zT_S: case zTS: return zDZ; case zCH: return zDZH; default: return z; } }
static int zvu(int z) { return obez(z) != z; }
static int bezz(int z) { return ozv(z) != z || z == zX; }
static int syska(int z) { return z == zZH || z == zSH || z == zCH || z == zDZH; }
static int syg(int c) { static const uint8_t T[32] = {0, zB, zV, zG, zD, 0, zZH, zZ, 0, zJ, zK, zL, zM, zN, 0, zP, zR, zS, zT, 0, zF, zX, zTS, zCH, zSH, 0, 0, 0, 0, 0, 0, 0}; return c >= 0x430 && c <= 0x44f ? T[c - 0x430] : 0; }
static int otsechki(const U *w, int n, uint32_t ud, int y, Zv *z, int max) {
    int k = 0, vi = 0, ng = 0; for (int i = 0; i < n; ++i) ng += gl(w[i]);
    for (int i = 0; i < n && k < max - 2; ++i) { int c = w[i];
        if (c == 0x434 && (w[i + 1] == 0x436 || w[i + 1] == 0x437) && i + 1 < n) { z[k++] = (Zv){w[i + 1] == 0x436 ? zDZH : zDZ, 0, 0, 0}; ++i; continue; }
        if (c == 0x442 && ((i + 2 < n && w[i + 1] == 0x441 && w[i + 2] == 0x43a) || (i + 3 < n && w[i + 1] == 0x441 && w[i + 2] == 0x442 && w[i + 3] == 0x432)) && !(i && w[i - 1] == 0x43e)) { z[k++] = (Zv){zTS, 0, 0, 0}; ++i; continue; }
        if (gl(c)) { int u = vi < 31 && (ud >> vi & 1); ++vi; if (c == 0x44e || c == 0x44f) { if (k && !z[k - 1].g && z[k - 1].z != zJ && i && w[i - 1] != 0x44c) { if (!syska(z[k - 1].z)) z[k - 1].m = 1; } else z[k++] = (Zv){zJ, 0, 0, 0}; }
            int q = c == 0x430 || c == 0x44f ? (y && vi == ng ? zY : zA) : c == 0x435 || c == 0x450 ? zE : c == 0x438 || c == 0x45d ? zI : c == 0x43e ? zO : c == 0x44a ? zY : zU; z[k++] = (Zv){(uint8_t)q, 1, 0, (uint8_t)u}; continue; }
        if (c == 0x44c) { if (k && !z[k - 1].g) { if (!syska(z[k - 1].z)) z[k - 1].m = 1; } else z[k++] = (Zv){zJ, 0, 0, 0}; continue; }
        if (c == 0x449) { z[k++] = (Zv){zSH, 0, 0, 0}; z[k++] = (Zv){zT, 0, 0, 0}; continue; }
        int s = syg(c); if (s) z[k++] = (Zv){(uint8_t)s, 0, 0, 0}; }
    return k;
}
static int shumna(int z) { return zvu(z) || bezz(z); }
static void upodobi(Zv *z, int k, int sled) { for (int i = k - 1; i >= 0; --i) { int s = z[i].z; if (!z[i].g && shumna(s)) { if (sled < 0 || (sled && bezz(sled))) s = obez(s); else if (sled && zvu(sled) && sled != zV) s = ozv(s); z[i].z = (uint8_t)s; sled = s; } else sled = 0; } }   /* sled: -1 пауза, 0 гласна или сонор */
typedef struct { int32_t *id; int n, max; char *pro; size_t l, pm; } Iz;
static void dp(Iz *o, int x) { if (o->pro && o->l + 4 < o->pm) { o->l += uputf(o->pro + o->l, x); o->pro[o->l] = 0; } }
static void di(Iz *o, int z) { if (o->n < o->max) o->id[o->n++] = z; }
static void zvuci(Iz *o, const U *w, int n, uint32_t ud, int y, const U *sl, int nsl) {
    Zv z[96], f[96]; int k = otsechki(w, n > 40 ? 40 : n, ud, y, z, 96), sled = -1, m = 0;
    if (sl) { int q = otsechki(sl, nsl > 40 ? 40 : nsl, 0, 0, f, 96); if (q) { upodobi(f, q, 0); sled = !f[0].g && shumna(f[0].z) ? f[0].z : 0; } else sled = 0; }
    upodobi(z, k, sled);
    for (int i = 0; i + 1 < k; ++i) if (!z[i].g && !z[i + 1].g && !z[i].m) { int b = z[i + 1].z; if (z[i].z == zS && (b == zSH || b == zCH)) z[i].z = zSH; else if (z[i].z == zZ && (b == zZH || b == zDZH)) z[i].z = zZH; }
    for (int i = 0; i < k; ++i) { int a = z[i].z, pz_ = m && !f[m - 1].g ? f[m - 1].z : 0; if (i + 1 < k && !z[i].g && !z[i].m && !z[i + 1].g) { int b = z[i + 1].z, ss = pz_ == zS || pz_ == zSH; if (a == zT && ss && (b == zN || b == zL) && !(pz_ == zSH && b == zL)) continue; if (a == zD && pz_ == zZ && (b == zN || b == zD)) continue; if (a == zT && ss && b == zT && !z[i + 1].m) continue; } f[m++] = z[i]; }
    int vn = -1, posl = -1; for (int i = 0; i < 32; ++i) if (ud >> i & 1) posl = i;
    for (int i = 0; i < m; ++i) { int s = f[i].z; if (f[i].g) { ++vn; if (f[i].u) di(o, vn == posl ? z1 : z2); di(o, s); continue; }
        if (s == zL && !f[i].m && !(i + 1 < m && f[i + 1].g && (f[i + 1].z == zE || f[i + 1].z == zI))) s = zLT;
        if (s == zDZ) { di(o, zD); di(o, zZ); } else if (s == zT_S) { di(o, zT); di(o, zS); } else di(o, s);
        if (f[i].m) di(o, zJJ); }
}

/* ── ударение по съседите ── */
static const char PRI[] = "в с във със под над пред след без през из от зад", KLI[] = "то ий и а но че да ще ли не бе ма де та пък се си ме те го я ги ни ви му им ми ти ѝ й съм е сме сте са в във с със на за от до по при без към през след под над пред у из щом",
    BROQ[] = "един една едно два две три четири пет шест седем осем девет десет единайсет дванайсет тринайсет четиринайсет петнайсет шестнайсет седемнайсет осемнайсет деветнайсет двайсет трийсет четирсет педесет шейсет седемдесет осемдесет деведесет сто двеста триста стотин хиляда хиляди няколко колко толкова",
    CHID[] = "два две три четири пет шест седем осем девет десет единайсет дванайсет тринайсет четиринайсет петнайсет шестнайсет седемнайсет осемнайсет деветнайсет двайсет трийсет четирсет педесет шейсет седемдесет осемдесет деведесет сто двеста триста стотин хиляда хиляди няколко двама трима четирима петима шестима двата двете трите четирите петте шестте седемте осемте деветте десетте",
    KCHL[] = "бега беса бика бита брега века вида вика вира вкуса врага вълка върха глада гласа глъча гнева гнета града греха грима гърба гърка гърма деня дзена дима дола дома дроба духа дъба дъжда дълга дъха ека звука звъна зида зоосвета зъба класа кръга леда лова лъва лъха лъча меда меха мига мира мраза мъжа мъха носа плата плача плета плода полугласа полуденя полукръга праха радиочаса реда ръба света сина слуха смеха снега срама стиха страха студа съда съня тила тима типа тора труда трудоденя трудочаса трупа търга ума хлада цвета цвика часа чина човекоденя човекочаса чука шума яда",
    NEPR[] = "съм си е сме сте са само единствено толкова дотолкова много малко повече достатъчно прекалено съвсем напълно изцяло пълно особено точно просто чак така тук там сега днес вчера утре вече още винаги веднага отново често случайно лично силно направо далеч далече добре зле лошо всички всичко всеки всяка всяко един една едно едни друг друга друго други такъв такава такова такива някой някакъв нещо за на в във от с със по до при без към през след под над пред между срещу около заради според върху у че защото като както когато колкото където и аз той тя ние това този тази тези онзи онази онова онези мен мене теб тебе него нея нас вас тях",
    SLTE[] = "се са си го я ги му им ни ви ми ти ще не бяха били биха", KYSI[] = "се си ме те го я ги ни ви му им ми ти не";
typedef struct { U w[48]; int n, g; uint32_t ud; int imau, bez, ostro_i, grav_i; } Du;                  /* думата без знаци; поставените на ръка ударения */
static void razbor(bg_tekst *c, int k, Du *d) {
    memset(d, 0, sizeof *d); const bg_neshto *e = &c->e[k]; int plus = 0; for (int i = 0; i < e->n; ++i) { int x = c->o[e->ot + i]; if (x == '+') { plus = 1; continue; } if (x == BEZ) { d->bez = 1; continue; }
        if (x == GRAVE || x == OSTRO) { if (d->g) { d->ud |= 1u << (d->g - 1); d->imau = 1; } if (x == GRAVE) d->grav_i = 1; else d->ostro_i = 1; continue; } x = malka(x); if (d->n >= 46) continue; d->w[d->n++] = (U)x; if (gl(x)) { if (plus) { d->ud |= 1u << d->g; d->imau = 1; } if (d->g < 30) ++d->g; } plus = 0; }
}
static int sysed(bg_tekst *c, int k, int st, Du *d) { int j = k + 2 * st; if (j < 0 || j >= c->ne || c->e[k + st].vid != 0 || c->e[j].vid != 1) return 0; razbor(c, j, d); return 1; }
static int chast(const U *w, int n, const char *l) { return n && v_spisyk(w, n, l); }
static int klas(bg_tekst *c, int k) {                                                      /* d = след „да/ще“, n = в началото, o = другаде */
    int j = k; Du q; if (!sysed(c, k, -1, &q)) return 'n'; for (int t = 0; t < 4; ++t) { if (!sysed(c, j, -1, &q)) return 'o'; if (chast(q.w, q.n, "да ще")) return 'd'; if (!chast(q.w, q.n, "се си ме те го я ги ни ви му им ми ти не й ѝ и")) return 'o'; j -= 2; } return 'o';
}
static int chasa(bg_tekst *c, int k) {                                                     /* в 15 часА, в колко часА; два чАса */
    int j = k, n = 0; Du q; while (sysed(c, j, -1, &q) && (chast(q.w, q.n, CHID) || chast(q.w, q.n, "и един едно една колко минути"))) { j -= 2; ++n; } return n && sysed(c, j, -1, &q) && chast(q.w, q.n, "в във към до от около между") ? 1 : 0;
}
static void duma_zv(bg_tekst *c, int k, Iz *o) {
    Du d, a, b; razbor(c, k, &d); if (!d.n) return; int imb = sysed(c, k, 1, &b), ima_ = sysed(c, k, -1, &a), idx = -1, bez = d.bez, n = d.g, poc = k + 1 < c->ne && c->e[k + 1].vid == 2 && c->o[c->e[k + 1].ot] == '-' && k + 2 < c->ne && c->e[k + 2].vid == 1; uint32_t ud = d.ud;
    int v_krai = ima(c->krai, d.w, d.n);
    if (!d.imau && !bez) {
        if (chast(d.w, d.n, "според като ала")) bez = 1;
        else if (n == 1) {
            if (poc && chast(d.w, d.n, "по най")) idx = 0;
            else if (rav(d.w, d.n, "не") && imb && !(b.imau && b.g == 1) && (chast(b.w, b.n, NEPR) || (chast(b.w, b.n, "по най") && k + 3 < c->ne && c->e[k + 3].vid == 2 && c->o[c->e[k + 3].ot] == '-'))) idx = 0;
            else if (rav(d.w, d.n, "след") && imb && rav(b.w, b.n, "като")) idx = 0;
            else if (rav(d.w, d.n, "сто") && imb && b.g && !chast(b.w, b.n, BROQ) && !chast(b.w, b.n, "и милион милиона милиард милиарда трилион трилиона")) idx = 0;
            else if (rav(d.w, d.n, "те") && imb && chast(b.w, b.n, SLTE)) idx = 0;
            else if (!chast(d.w, d.n, KLI)) idx = 0;
        } else if (n > 1) {
            const uint8_t *p; int ta = d.n >= 3 && d.w[d.n - 2] == 0x442 && d.w[d.n - 1] == 0x430;
            if (ta && !gl(d.w[d.n - 3]) && !(d.n >= 5 && rav(d.w + d.n - 5, 5, "раста")) && v_krai) idx = n - 1;
            else if (n == 2 && ima_ && chast(a.w, a.n, CHID) && !rav(d.w, d.n, "часа") && chast(d.w, d.n, KCHL)) idx = 0;
            else if (rav(d.w, d.n, "сина") && !(ima_ && chast(a.w, a.n, CHID))) idx = n - 1;
            else if ((p = tyrsi(c->chisla, 6, hesh(d.w, d.n), 0))) idx = p[5];
            else if (rav(d.w, d.n, "часа")) idx = chasa(c, k);
            else { idx = udarenie(c, d.w, d.n, n); if ((p = tyrsi(c->dvoini, 6, hesh(d.w, d.n), 0))) { int q = klas(c, k), v = q == 'd' ? p[5] >> 4 : q == 'n' ? p[5] & 15 : 15; if (v != 15) idx = v; } }
            if (idx >= n) idx = n - 1;
        }
        if (idx >= 0) ud = 1u << idx;
    } else if (d.imau && n == 1 && rav(d.w, d.n, "и") && d.grav_i) ud = 0;                              /* ѝ: местоимението, без ударение */
    if (ud && !(ud & (ud - 1)) && c->mnogo.p) { const uint8_t *p = tyrsi(c->mnogo, 9, hesh(d.w, d.n), 0); int i = 0; while (!(ud >> i & 1)) ++i; if (p) for (int q = 5; q < 9; q += 2) if (p[q] != 0xff) { int x = p[q] >> 4, y = p[q] & 15, t = p[q + 1] >> 4, l = t == 15 ? y : t; if (l == i) { ud = 1u << x | 1u << y | (t == 15 ? 0 : 1u << t); break; } } }
    int y = 0, kraina = n && (n == 1 || (ud >> (n - 1) & 1)); if (kraina && v_krai && !(ima_ && chast(a.w, a.n, BROQ) && chast(d.w, d.n, KCHL))) y = 1;
    if (kraina && !y && ima(c->darzhi, d.w, d.n)) { int j = k; for (int t = 0; t < 4; ++t) { Du q; if (!sysed(c, j, -1, &q)) break; if (chast(q.w, q.n, "ще да")) { y = 1; break; } if (!chast(q.w, q.n, KYSI)) break; j -= 2; } }
    for (int i = 0, g = 0; i < d.n; ++i) { int q = d.w[i]; if (gl(q)) { if (n > 1 && g < 31 && (ud >> g & 1)) q -= q >= 0x450 ? 80 : 32; ++g; } dp(o, q); }                 /* прочитът: ударената гласна е главна */
    int lepi = (!n || chast(d.w, d.n, PRI)) && imb; zvuci(o, d.w, d.n, ud, y, lepi ? b.w : 0, b.n);
}

/* ── парчета ── */
void bg_podai(bg_tekst *c, const char *t, size_t n) { c->t = t; c->kr = t + n; c->no = c->po = 0; if (n >= 3 && !memcmp(t, "\xef\xbb\xbf", 3)) c->t += 3; }
static int abzac(bg_tekst *c) {                                                                   /* следващият ред от текста; дългият се реже след край на изречение */
    for (;;) { if (c->t >= c->kr) return 0; int n = 0, br = 0, bi = 0; const char *bt = 0, *it = 0; while (c->t < c->kr && n < BG_VHOD) { int x = utf(&c->t, c->kr); if (x == '\n') { br = 1; break; } if (x == 0xad || x == 0xfeff || x == 0x200b) continue; if (x == 0x306 && n && (malka(c->s[n - 1]) == 0x438)) { c->s[n - 1] = (U)(c->s[n - 1] + 1); continue; } c->s[n++] = (U)x; if (praz(x) && n > 1) { int y = c->s[n - 2]; if (y == '.' || y == '!' || y == '?' || y == 0x2026) { bt = c->t; br = 0; bi = n; } it = c->t; } }
        if (!br && c->t < c->kr) { if (bt) { c->t = bt; n = bi; } else if (it) { while (n && !praz(c->s[n - 1])) --n; c->t = it; } } while (n && praz(c->s[n - 1])) --n; int i = 0; while (i < n && praz(c->s[i])) ++i; if (i == n) continue; memmove(c->s, c->s + i, sizeof(U) * (size_t)(n - i)); c->ns = n - i; izpishi(c); return 1; }
}
static int kr_izr(int x) { return x == '.' || x == '!' || x == '?' || x == 0x2026; }
int bg_sledva(bg_tekst *c, int32_t *id, int max, char *pro, size_t pm) {
    for (;;) {
        while (c->po < c->no && praz(c->o[c->po])) ++c->po;
        if (c->po >= c->no) { if (!abzac(c)) return 0; continue; }
        int a = c->po, p = a, e; for (;;) { while (p < c->no && !kr_izr(c->o[p]) && p - a < BG_PARCHE) ++p; if (p - a >= BG_PARCHE && p < c->no && !kr_izr(c->o[p])) { int q = p, z = -1; while (q > a + 60) { int x = c->o[q]; if (x == ',' || x == ';' || x == ':' || x == 0x2014) { z = q + 1; break; } --q; } if (z < 0) { q = p; while (q > a + 60 && c->o[q] != ' ') --q; z = q > a + 60 ? q : p; } p = z; break; }
            while (p < c->no && kr_izr(c->o[p])) ++p; if (p < c->no && c->o[p] == '"') ++p; if (p - a >= 20 || p >= c->no) break; }
        e = p; c->po = e; c->ne = 0; int ima_d = 0;
        for (int i = a; i < e && c->ne < BG_NESHTA;) { int x = c->o[i]; if (praz(x) || x == '(' || x == ')') { if (praz(x) && c->ne && c->e[c->ne - 1].vid) c->e[c->ne++] = (bg_neshto){0, (uint16_t)i, 1}; ++i; continue; } if (kir(x) || x == '+') { int j = i; while (j < e && (kir(c->o[j]) || znak(c->o[j]) || c->o[j] == '+')) ++j; c->e[c->ne++] = (bg_neshto){1, (uint16_t)i, (uint16_t)(j - i)}; ima_d = 1; i = j; continue; } if (!znak(x)) c->e[c->ne++] = (bg_neshto){2, (uint16_t)i, 1}; ++i; }
        while (c->ne && !c->e[c->ne - 1].vid) --c->ne;
        if (!ima_d) continue;
        if (pro && pm) pro[0] = 0;
        Iz o = {id, 0, max, pm ? pro : 0, 0, pm}; di(&o, 0);
        for (int k = 0; k < c->ne; ++k) { if (c->e[k].vid == 1) { duma_zv(c, k, &o); continue; } if (!c->e[k].vid) { di(&o, 9); dp(&o, ' '); continue; } int x = c->o[c->e[k].ot], z = x == ';' ? 1 : x == ':' ? 2 : x == ',' ? 3 : x == '.' ? 4 : x == '!' ? 5 : x == '?' ? 6 : x == 0x2014 ? 7 : x == '"' ? 8 : x == '-' ? 9 : x == '\'' ? 41 : -1; if (z >= 0) di(&o, z); dp(&o, x); }
        return o.n;
    }
}
