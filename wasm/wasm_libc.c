/* SPDX-License-Identifier: MPL-2.0
 * Minimal freestanding libc helpers (snprintf, strncpy, strlen) for wasm32 builds of HD-0815. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

size_t strlen(const char *s)
{
    size_t n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

char *strncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = '\0';
    return dst;
}

typedef __builtin_va_list va_list;
#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_arg(ap, type) __builtin_va_arg(ap, type)
#define va_end(ap) __builtin_va_end(ap)

typedef struct { char *buf; size_t cap; size_t len; } out_t;

static void emit_ch(out_t *o, char c)
{
    if (o->cap > 0 && o->len + 1 < o->cap) o->buf[o->len] = c;
    o->len++;
}

static void emit_str(out_t *o, const char *s)
{
    if (!s) s = "(null)";
    while (*s) emit_ch(o, *s++);
}

static void emit_uint_padded(out_t *o, uint64_t v, int width, char pad)
{
    char tmp[24];
    int n = 0;
    do { tmp[n++] = (char)('0' + (v % 10)); v /= 10; } while (v && n < 24);
    while (n < width) { emit_ch(o, pad); width--; }
    while (n > 0) emit_ch(o, tmp[--n]);
}

static void emit_int(out_t *o, int64_t v, int plus, int width, char pad)
{
    int neg = v < 0;
    uint64_t mag = neg ? ((uint64_t)(-(v + 1)) + 1u) : (uint64_t)v;
    int has_sign = neg || plus;
    if (has_sign && pad == '0') {
        emit_ch(o, neg ? '-' : '+');
        if (width > 0) width--;
        emit_uint_padded(o, mag, width, '0');
    } else {
        if (has_sign) {
            emit_ch(o, neg ? '-' : '+');
            if (width > 0) width--;
        }
        emit_uint_padded(o, mag, width, pad);
    }
}

static void emit_float(out_t *o, double v, int prec, int plus)
{
    if (v != v) { emit_str(o, "NaN"); return; }
    int neg = 0;
    if (v < 0.0) { neg = 1; v = -v; }
    if (prec < 0) prec = 0;
    if (prec > 6) prec = 6;
    uint64_t scale = 1;
    for (int i = 0; i < prec; i++) scale *= 10;
    uint64_t scaled = (uint64_t)(v * (double)scale + 0.5);
    uint64_t whole = scaled / scale;
    uint64_t frac = scaled % scale;
    if (neg && (whole > 0 || frac > 0)) emit_ch(o, '-');
    else if (plus) emit_ch(o, '+');
    emit_uint_padded(o, whole, 0, ' ');
    if (prec > 0) {
        emit_ch(o, '.');
        uint64_t div = scale / 10;
        for (int i = 0; i < prec; i++) { emit_ch(o, (char)('0' + (frac / div) % 10)); div /= 10; }
    }
}

int snprintf(char *str, size_t size, const char *fmt, ...)
{
    out_t o = { str, size, 0 };
    va_list ap;
    va_start(ap, fmt);
    while (*fmt) {
        if (*fmt != '%') { emit_ch(&o, *fmt++); continue; }
        fmt++;
        if (*fmt == '%') { emit_ch(&o, '%'); fmt++; continue; }
        int plus = 0;
        char pad = ' ';
        if (*fmt == '+') { plus = 1; fmt++; }
        if (*fmt == '0') { pad = '0'; fmt++; }
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        int prec = 6;
        if (*fmt == '.') {
            fmt++; prec = 0;
            while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); fmt++; }
        }
        char spec = *fmt ? *fmt++ : '\0';
        switch (spec) {
        case 's': emit_str(&o, va_arg(ap, const char *)); break;
        case 'c': emit_ch(&o, (char)va_arg(ap, int)); break;
        case 'd': case 'i': emit_int(&o, (int64_t)va_arg(ap, int), plus, width, pad); break;
        case 'f': emit_float(&o, va_arg(ap, double), prec, plus); break;
        default: emit_ch(&o, spec); break;
        }
    }
    va_end(ap);
    if (size > 0) {
        size_t term = o.len < size ? o.len : size - 1;
        str[term] = '\0';
    }
    return (int)o.len;
}
