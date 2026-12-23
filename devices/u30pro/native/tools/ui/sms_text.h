/* SMS-only Arabic/Persian shaping and a bounded RTL/LTR visual-order pass.
 * Input remains UTF-8 in storage; this header only prepares temporary LCD text.
 * The renderer has no font engine, so joining letters are mapped to Unicode
 * Arabic Presentation Forms already rasterized into ui/font.h.
 */
#ifndef U30PRO_SMS_TEXT_H
#define U30PRO_SMS_TEXT_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint32_t cp, iso, fin, ini, med;
} SmsArabicForm;

#define SMS_F(cp_, iso_, fin_, ini_, med_) {cp_, iso_, fin_, ini_, med_}
static const SmsArabicForm sms_arabic_forms[] = {
    SMS_F(0x0621,0xFE80,0,0,0), SMS_F(0x0622,0xFE81,0xFE82,0,0),
    SMS_F(0x0623,0xFE83,0xFE84,0,0), SMS_F(0x0624,0xFE85,0xFE86,0,0),
    SMS_F(0x0625,0xFE87,0xFE88,0,0), SMS_F(0x0626,0xFE89,0xFE8A,0xFE8B,0xFE8C),
    SMS_F(0x0627,0xFE8D,0xFE8E,0,0), SMS_F(0x0628,0xFE8F,0xFE90,0xFE91,0xFE92),
    SMS_F(0x0629,0xFE93,0xFE94,0,0), SMS_F(0x062A,0xFE95,0xFE96,0xFE97,0xFE98),
    SMS_F(0x062B,0xFE99,0xFE9A,0xFE9B,0xFE9C), SMS_F(0x062C,0xFE9D,0xFE9E,0xFE9F,0xFEA0),
    SMS_F(0x062D,0xFEA1,0xFEA2,0xFEA3,0xFEA4), SMS_F(0x062E,0xFEA5,0xFEA6,0xFEA7,0xFEA8),
    SMS_F(0x062F,0xFEA9,0xFEAA,0,0), SMS_F(0x0630,0xFEAB,0xFEAC,0,0),
    SMS_F(0x0631,0xFEAD,0xFEAE,0,0), SMS_F(0x0632,0xFEAF,0xFEB0,0,0),
    SMS_F(0x0633,0xFEB1,0xFEB2,0xFEB3,0xFEB4), SMS_F(0x0634,0xFEB5,0xFEB6,0xFEB7,0xFEB8),
    SMS_F(0x0635,0xFEB9,0xFEBA,0xFEBB,0xFEBC), SMS_F(0x0636,0xFEBD,0xFEBE,0xFEBF,0xFEC0),
    SMS_F(0x0637,0xFEC1,0xFEC2,0xFEC3,0xFEC4), SMS_F(0x0638,0xFEC5,0xFEC6,0xFEC7,0xFEC8),
    SMS_F(0x0639,0xFEC9,0xFECA,0xFECB,0xFECC), SMS_F(0x063A,0xFECD,0xFECE,0xFECF,0xFED0),
    SMS_F(0x0641,0xFED1,0xFED2,0xFED3,0xFED4), SMS_F(0x0642,0xFED5,0xFED6,0xFED7,0xFED8),
    SMS_F(0x0643,0xFED9,0xFEDA,0xFEDB,0xFEDC), SMS_F(0x0644,0xFEDD,0xFEDE,0xFEDF,0xFEE0),
    SMS_F(0x0645,0xFEE1,0xFEE2,0xFEE3,0xFEE4), SMS_F(0x0646,0xFEE5,0xFEE6,0xFEE7,0xFEE8),
    SMS_F(0x0647,0xFEE9,0xFEEA,0xFEEB,0xFEEC), SMS_F(0x0648,0xFEED,0xFEEE,0,0),
    SMS_F(0x0649,0xFEEF,0xFEF0,0,0), SMS_F(0x064A,0xFEF1,0xFEF2,0xFEF3,0xFEF4),
    /* Persian-specific letters */
    SMS_F(0x067E,0xFB56,0xFB57,0xFB58,0xFB59), SMS_F(0x0686,0xFB7A,0xFB7B,0xFB7C,0xFB7D),
    SMS_F(0x0698,0xFB8A,0xFB8B,0,0), SMS_F(0x06A9,0xFB8E,0xFB8F,0xFB90,0xFB91),
    SMS_F(0x06AF,0xFB92,0xFB93,0xFB94,0xFB95), SMS_F(0x06CC,0xFBFC,0xFBFD,0xFBFE,0xFBFF)
};
#undef SMS_F

typedef struct { uint32_t cp[4]; unsigned char n, level; } SmsTextCluster;

static int sms_utf8_next(const unsigned char **p, uint32_t *cp)
{
    const unsigned char *s = *p;
    if (!*s) return 0;
    if (s[0] < 0x80) { *cp = s[0]; *p = s + 1; return 1; }
    if (s[0] >= 0xC2 && s[0] <= 0xDF && s[1] && (s[1] & 0xC0) == 0x80) {
        *cp = ((uint32_t)(s[0] & 0x1F) << 6) | (s[1] & 0x3F); *p = s + 2; return 1;
    }
    if (s[0] >= 0xE0 && s[0] <= 0xEF && s[1] && s[2] &&
        (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(s[0] & 15) << 12) | ((uint32_t)(s[1] & 63) << 6) | (s[2] & 63);
        if (v >= 0x800 && !(v >= 0xD800 && v <= 0xDFFF)) { *cp = v; *p = s + 3; return 1; }
    }
    if (s[0] >= 0xF0 && s[0] <= 0xF4 && s[1] && s[2] && s[3] &&
        (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(s[0] & 7) << 18) | ((uint32_t)(s[1] & 63) << 12) |
                     ((uint32_t)(s[2] & 63) << 6) | (s[3] & 63);
        if (v >= 0x10000 && v <= 0x10FFFF) { *cp = v; *p = s + 4; return 1; }
    }
    *cp = '?'; *p = s + 1; return 1;
}

static size_t sms_utf8_put(char *out, size_t cap, size_t at, uint32_t cp)
{
    unsigned char b[4]; size_t n;
    if (cp < 0x80) { b[0] = (unsigned char)cp; n = 1; }
    else if (cp < 0x800) { b[0] = 0xC0 | (cp >> 6); b[1] = 0x80 | (cp & 63); n = 2; }
    else if (cp < 0x10000) { b[0] = 0xE0 | (cp >> 12); b[1] = 0x80 | ((cp >> 6) & 63); b[2] = 0x80 | (cp & 63); n = 3; }
    else { b[0] = 0xF0 | (cp >> 18); b[1] = 0x80 | ((cp >> 12) & 63); b[2] = 0x80 | ((cp >> 6) & 63); b[3] = 0x80 | (cp & 63); n = 4; }
    if (at + n >= cap) return 0;
    memcpy(out + at, b, n); return at + n;
}

static const SmsArabicForm *sms_form(uint32_t cp)
{
    size_t lo = 0, hi = sizeof sms_arabic_forms / sizeof sms_arabic_forms[0];
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (sms_arabic_forms[mid].cp == cp) return &sms_arabic_forms[mid];
        if (sms_arabic_forms[mid].cp < cp) lo = mid + 1; else hi = mid;
    }
    return NULL;
}

/* bit 0: accepts a join from the preceding logical letter; bit 1: joins to the next */
static unsigned sms_join_type(uint32_t cp)
{
    const SmsArabicForm *f = sms_form(cp);
    if (!f) return 0;
    return f->ini ? 3u : (f->fin ? 1u : 0u);
}

static int sms_mark(uint32_t cp)
{
    return (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670 ||
           (cp >= 0x06D6 && cp <= 0x06DC) ||
           (cp >= 0x06DF && cp <= 0x06E4) ||
           (cp >= 0x06E7 && cp <= 0x06E8) ||
           (cp >= 0x06EA && cp <= 0x06ED);
}

static int sms_rtl_letter(uint32_t cp)
{
    if ((cp >= 0x0660 && cp <= 0x0669) || (cp >= 0x06F0 && cp <= 0x06F9) ||
        (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670 ||
        (cp >= 0x06D6 && cp <= 0x06ED)) return 0;
    /* Do not classify Arabic punctuation (comma, semicolon, question mark,
     * decimal/group separators, etc.) as strong RTL letters. They are
     * neutrals and must resolve from their surrounding text runs.
     */
    return sms_form(cp) != NULL || cp == 0x0640 ||
           (cp >= 0xFB50 && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF);
}
static int sms_line_has_rtl(const char *src)
{
    const unsigned char *p = (const unsigned char *)src;
    uint32_t cp;
    while (*p) {
        if (!sms_utf8_next(&p, &cp)) break;
        if (sms_rtl_letter(cp)) return 1;
    }
    return 0;
}
static int sms_ltr(uint32_t cp)
{
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
           (cp >= 0x00C0 && cp <= 0x02AF) || (cp >= 0x1E00 && cp <= 0x1EFF);
}
static int sms_digit(uint32_t cp)
{
    return (cp >= '0' && cp <= '9') || (cp >= 0x0660 && cp <= 0x0669) ||
           (cp >= 0x06F0 && cp <= 0x06F9);
}

static void sms_reverse_clusters(SmsTextCluster *v, size_t a, size_t b)
{
    while (a < b) {
        SmsTextCluster t = v[a]; v[a] = v[b]; v[b] = t;
        ++a; --b;
    }
}

/* Shape one already-wrapped SMS line and return it in visual order.
 * Latin and numeric runs remain LTR; Arabic/Persian letters are joined first.
 * U+200C (ZWNJ) is invisible and blocks joining across its position.
 */
static int sms_visual_line(const char *src, char *dst, size_t cap)
{
    SmsTextCluster v[424]; size_t n = 0;
    const unsigned char *p = (const unsigned char *)src;
    int has_rtl = 0;
    uint32_t cp;

    if (!cap) return 0;
    dst[0] = 0;
    while (*p && n < sizeof v / sizeof v[0]) {
        if (!sms_utf8_next(&p, &cp)) break;
        if (sms_mark(cp) && n && v[n - 1].n < 4) {
            v[n - 1].cp[v[n - 1].n++] = cp;
            continue;
        }
        if (cp == 0x200C) {
            v[n] = (SmsTextCluster){{0x200C,0,0,0},1,1}; ++n; continue;
        }
        v[n] = (SmsTextCluster){{cp,0,0,0},1,1};
        if (sms_rtl_letter(cp)) has_rtl = 1;
        ++n;
    }
    if (!has_rtl) {
        size_t at = 0;
        for (size_t i = 0; i < n; ++i)
            for (unsigned j = 0; j < v[i].n; ++j) {
                at = sms_utf8_put(dst, cap, at, v[i].cp[j]);
                if (!at) { dst[0] = 0; return 0; }
            }
        dst[at] = 0; return (int)at;
    }

    /* Contextual Arabic forms are selected in logical order. */
    for (size_t i = 0; i < n; ++i) {
        uint32_t base = v[i].cp[0];
        const SmsArabicForm *f = sms_form(base);
        if (!f) continue;
        int prev = 0, next = 0;
        for (size_t j = i; j > 0;) {
            --j;
            uint32_t q = v[j].cp[0];
            if (q == 0x200C) break;
            if (sms_mark(q)) continue;
            unsigned jt = sms_join_type(q);
            prev = (jt & 2u) && (sms_join_type(base) & 1u);
            break;
        }
        for (size_t j = i + 1; j < n; ++j) {
            uint32_t q = v[j].cp[0];
            if (q == 0x200C) break;
            if (sms_mark(q)) continue;
            unsigned jt = sms_join_type(q);
            next = (sms_join_type(base) & 2u) && (jt & 1u);
            break;
        }
        v[i].cp[0] = prev ? (next && f->med ? f->med : f->fin) :
                       (next && f->ini ? f->ini : f->iso);
    }

    /* Resolve simple SMS bidi levels: RTL=1, embedded LTR/digits=2.
     * Neutrals inherit matching neighbours, otherwise the paragraph base.
     */
    for (size_t i = 0; i < n; ++i) {
        uint32_t q = v[i].cp[0];
        v[i].level = sms_rtl_letter(q) ? 1 : (sms_ltr(q) || sms_digit(q) ? 2 : 0);
    }
    for (size_t i = 0; i < n; ++i) if (!v[i].level) {
        int left = -1, right = -1;
        for (size_t j = i; j > 0;) { --j; if (v[j].level) { left = v[j].level; break; } }
        for (size_t j = i + 1; j < n; ++j) if (v[j].level) { right = v[j].level; break; }
        if (left > 0 && left == right) v[i].level = (unsigned char)left;
        else if (left == 2 && right < 0) v[i].level = 2;
        else if (right == 2 && left < 0) v[i].level = 2;
        else v[i].level = 1;
    }
    /* UAX #9 L2 for the levels used above: reverse level-2 runs, then paragraph. */
    for (size_t i = 0; i < n;) {
        if (v[i].level < 2) { ++i; continue; }
        size_t j = i;
        while (j + 1 < n && v[j + 1].level >= 2) ++j;
        sms_reverse_clusters(v, i, j); i = j + 1;
    }
    if (n) sms_reverse_clusters(v, 0, n - 1);

    size_t at = 0;
    for (size_t i = 0; i < n; ++i) {
        if (v[i].cp[0] == 0x200C) continue;
        for (unsigned j = 0; j < v[i].n; ++j) {
            at = sms_utf8_put(dst, cap, at, v[i].cp[j]);
            if (!at) { dst[0] = 0; return 0; }
        }
    }
    dst[at] = 0;
    return (int)at;
}
#endif
