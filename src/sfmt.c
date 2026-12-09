/* sfmt.c - tiny printf replacement (see sfmt.h) */
#include <stdarg.h>
#include <stddef.h>

#include "sfmt.h"

typedef struct {
    char *dst;
    int size;
    int n;
} out_t;

static void put_c(out_t *o, char c)
{
    if (o->n + 1 < o->size)
        o->dst[o->n] = c;
    o->n++;
}

static void put_s(out_t *o, const char *s, int maxlen)
{
    int k = 0;
    if (!s)
        s = "(null)";
    while (s[k] && (maxlen < 0 || k < maxlen)) {
        put_c(o, s[k]);
        k++;
    }
}

static void put_num(out_t *o, unsigned long v, int base, int neg)
{
    char tmp[12];
    int n = 0;

    if (neg)
        put_c(o, '-');
    if (v == 0) {
        put_c(o, '0');
        return;
    }
    while (v > 0 && n < (int)sizeof(tmp)) {
        unsigned int d = (unsigned int)(v % (unsigned long)base);
        tmp[n++] = (char)(d < 10u ? ('0' + (int)d) : ('a' + (int)d - 10));
        v /= (unsigned long)base;
    }
    while (n-- > 0)
        put_c(o, tmp[n]);
}

int cp_fmt(char *dst, int size, const char *fmt, ...)
{
    out_t o;
    va_list ap;

    o.dst = dst;
    o.size = size > 0 ? size : 0;
    o.n = 0;

    va_start(ap, fmt);
    while (fmt && *fmt) {
        if (*fmt != '%') {
            put_c(&o, *fmt++);
            continue;
        }
        fmt++;
        {
            int prec = -1;
            int neg = 0;
            unsigned long v;
            if (*fmt == '.') {
                fmt++;
                prec = 0;
                while (*fmt >= '0' && *fmt <= '9')
                    prec = prec * 10 + (*fmt++ - '0');
            }
            if (*fmt == '0') {            /* ignore zero padding */
                while (*fmt >= '0' && *fmt <= '9')
                    fmt++;
            }
            switch (*fmt) {
            case 's':
                put_s(&o, va_arg(ap, const char *), prec);
                break;
            case 'c':
                put_c(&o, (char)va_arg(ap, int));
                break;
            case 'd': {
                long sv = va_arg(ap, int);
                if (sv < 0) {
                    neg = 1;
                    v = (unsigned long)(-sv);
                } else {
                    v = (unsigned long)sv;
                }
                put_num(&o, v, 10, neg);
                break;
            }
            case 'u':
                put_num(&o, va_arg(ap, unsigned int), 10, 0);
                break;
            case 'x':
                put_num(&o, va_arg(ap, unsigned int), 16, 0);
                break;
            case '%':
                put_c(&o, '%');
                break;
            case 0:
                put_c(&o, '%');
                fmt--;
                break;
            default:
                put_c(&o, '%');
                put_c(&o, *fmt);
                break;
            }
        }
        if (*fmt)
            fmt++;
    }
    va_end(ap);

    if (o.size > 0) {
        int end = o.n < o.size ? o.n : o.size - 1;
        o.dst[end] = 0;
    }
    return o.n;
}
