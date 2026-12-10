/* md_json.c: the JSON reader (see md_json.h). A plain recursive-descent parser. */
#include "md_json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *s, *end, *start; char *err; size_t errlen; int depth, keep; } P;

static int fail(P *p, const char *what)
{
    if (p->err && p->errlen) snprintf(p->err, p->errlen, "JSON: %s at byte %ld", what, (long)(p->s - p->start));
    return -1;
}

static void ws(P *p) { while (p->s < p->end && (*p->s == ' ' || *p->s == '\t' || *p->s == '\n' || *p->s == '\r')) p->s++; }

static MdJson *node(MdJsonType t)
{
    MdJson *j = (MdJson *)calloc(1, sizeof(MdJson));
    if (j) j->type = t;
    return j;
}

static int hex4(const char *s, unsigned *out)
{
    unsigned v = 0;
    int i;
    for (i = 0; i < 4; i++) {
        char c = s[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else return -1;
    }
    *out = v;
    return 0;
}

static size_t utf8(unsigned c, char *o)
{
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c < 0x800) { o[0] = (char)(0xC0 | (c >> 6)); o[1] = (char)(0x80 | (c & 0x3F)); return 2; }
    if (c < 0x10000) { o[0] = (char)(0xE0 | (c >> 12)); o[1] = (char)(0x80 | ((c >> 6) & 0x3F)); o[2] = (char)(0x80 | (c & 0x3F)); return 3; }
    o[0] = (char)(0xF0 | (c >> 18)); o[1] = (char)(0x80 | ((c >> 12) & 0x3F)); o[2] = (char)(0x80 | ((c >> 6) & 0x3F)); o[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

/* a string, after its opening quote; the decoded text is never longer than the source */
static int string(P *p, char **out, size_t *outlen)
{
    const char *a = p->s;
    char *buf, *o;
    while (p->s < p->end && *p->s != '"') { if (*p->s == '\\') p->s++; p->s++; }
    if (p->s >= p->end) return fail(p, "unfinished string");
    buf = (char *)malloc((size_t)(p->s - a) + 1);
    if (!buf) return fail(p, "out of memory");
    o = buf;
    while (a < p->s) {
        char c = *a++;
        if (c != '\\') { *o++ = c; continue; }
        c = *a++;
        switch (c) {
        case 'n': *o++ = '\n'; break;
        case 't': *o++ = '\t'; break;
        case 'r': *o++ = '\r'; break;
        case 'b': *o++ = '\b'; break;
        case 'f': *o++ = '\f'; break;
        case 'u': {
            unsigned u, lo;
            if (p->s - a < 4 || hex4(a, &u)) { free(buf); return fail(p, "bad \\u escape"); }
            a += 4;
            if (u >= 0xD800 && u < 0xDC00 && p->s - a >= 6 && a[0] == '\\' && a[1] == 'u' && !hex4(a + 2, &lo) && lo >= 0xDC00 && lo < 0xE000) {
                u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                a += 6;
            }
            o += utf8(u, o);
            break;
        }
        default: *o++ = c; break;   /* \" \\ \/ */
        }
    }
    *o = 0;
    p->s++;   /* the closing quote */
    *out = buf; *outlen = (size_t)(o - buf);
    return 0;
}

static MdJson *value(P *p);

static MdJson *container(P *p, int obj)
{
    MdJson *j = node(obj ? MDJ_OBJ : MDJ_ARR), *last = NULL;
    char close = obj ? '}' : ']';
    if (!j) { fail(p, "out of memory"); return NULL; }
    if (++p->depth > 200) { fail(p, "nested too deeply"); md_json_free(j); return NULL; }
    p->s++;
    ws(p);
    if (p->s < p->end && *p->s == close) { p->s++; p->depth--; return j; }
    for (;;) {
        char *key = NULL; size_t kl;
        MdJson *v;
        ws(p);
        if (obj) {
            if (p->s >= p->end || *p->s != '"') { fail(p, "expected a name"); md_json_free(j); return NULL; }
            p->s++;
            if (string(p, &key, &kl)) { md_json_free(j); return NULL; }
            ws(p);
            if (p->s >= p->end || *p->s != ':') { free(key); fail(p, "expected ':'"); md_json_free(j); return NULL; }
            p->s++;
        }
        v = value(p);
        if (!v) { free(key); md_json_free(j); return NULL; }
        v->key = key;
        if (last) last->next = v; else j->child = v;
        last = v; j->len++;
        ws(p);
        if (p->s < p->end && *p->s == ',') { p->s++; continue; }
        if (p->s < p->end && *p->s == close) { p->s++; break; }
        fail(p, obj ? "expected ',' or '}'" : "expected ',' or ']'");
        md_json_free(j);
        return NULL;
    }
    p->depth--;
    return j;
}

static MdJson *value(P *p)
{
    MdJson *j;
    ws(p);
    if (p->s >= p->end) { fail(p, "unexpected end"); return NULL; }
    switch (*p->s) {
    case '{': return container(p, 1);
    case '[': return container(p, 0);
    case '"':
        if (!(j = node(MDJ_STR))) { fail(p, "out of memory"); return NULL; }
        p->s++;
        if (string(p, &j->str, &j->len)) { free(j); return NULL; }
        return j;
    case 't': if (p->end - p->s >= 4 && !memcmp(p->s, "true", 4)) { p->s += 4; return node(MDJ_TRUE); } break;
    case 'f': if (p->end - p->s >= 5 && !memcmp(p->s, "false", 5)) { p->s += 5; return node(MDJ_FALSE); } break;
    case 'n': if (p->end - p->s >= 4 && !memcmp(p->s, "null", 4)) { p->s += 4; return node(MDJ_NULL); } break;
    default: {
        char tmp[64], *e;
        size_t n = 0;
        while (p->s + n < p->end && n < sizeof tmp - 1 && strchr("+-0123456789.eE", p->s[n])) { tmp[n] = p->s[n]; n++; }
        tmp[n] = 0;
        if (n) {
            double d = strtod(tmp, &e);
            if (e == tmp + n) {
                if (!(j = node(MDJ_NUM))) { fail(p, "out of memory"); return NULL; }
                j->num = d; p->s += n;
                if (p->keep) {   /* the number's own text, to write it back exactly */
                    if (!(j->str = (char *)malloc(n + 1))) { free(j); fail(p, "out of memory"); return NULL; }
                    memcpy(j->str, tmp, n + 1); j->len = n;
                }
                return j;
            }
        }
        break;
    }
    }
    fail(p, "unexpected character");
    return NULL;
}

MdJson *md_json_parse(const char *text, size_t len, char *err, size_t errlen) { return md_json_parse_ex(text, len, 0, err, errlen); }

MdJson *md_json_parse_ex(const char *text, size_t len, int keep_numbers, char *err, size_t errlen)
{
    P p;
    MdJson *j;
    p.s = p.start = text; p.end = text + len; p.err = err; p.errlen = errlen; p.depth = 0; p.keep = keep_numbers;
    if (err && errlen) err[0] = 0;
    j = value(&p);
    if (!j) return NULL;
    ws(&p);
    if (p.s != p.end) { fail(&p, "extra text after the end"); md_json_free(j); return NULL; }
    return j;
}

void md_json_free(MdJson *j)
{
    while (j) {
        MdJson *n = j->next;
        md_json_free(j->child);
        free(j->str); free(j->key); free(j);
        j = n;
    }
}

const MdJson *md_json_get(const MdJson *o, const char *key)
{
    const MdJson *c;
    if (!o || o->type != MDJ_OBJ) return NULL;
    for (c = o->child; c; c = c->next) if (c->key && !strcmp(c->key, key)) return c;
    return NULL;
}

const MdJson *md_json_at(const MdJson *a, size_t i)
{
    const MdJson *c;
    if (!a || a->type != MDJ_ARR) return NULL;
    for (c = a->child; c && i; c = c->next) i--;
    return c;
}

double md_json_num(const MdJson *j, double fallback)
{
    if (j && j->type == MDJ_NUM) return j->num;
    if (j && j->type == MDJ_TRUE) return 1;
    if (j && j->type == MDJ_FALSE) return 0;
    return fallback;
}

const char *md_json_str(const MdJson *j) { return j && j->type == MDJ_STR ? j->str : NULL; }

int md_json_truthy(const MdJson *j)
{
    if (!j) return 0;
    switch (j->type) {
    case MDJ_NULL: case MDJ_FALSE: return 0;
    case MDJ_NUM: return j->num != 0 && j->num == j->num;
    case MDJ_STR: return j->len > 0;
    default: return 1;
    }
}

int md_json_is(const MdJson *j, MdJsonType t) { return j && j->type == t; }

/* ================================================================ writing, as JavaScript's JSON.stringify does */

typedef struct { char *b; size_t n, cap; int bad; } Out;
static void put(Out *o, const char *s, size_t n)
{
    if (o->bad) return;
    if (o->n + n + 1 > o->cap) {
        size_t c = o->cap ? o->cap : 4096;
        char *nb;
        while (o->n + n + 1 > c) c *= 2;
        nb = (char *)realloc(o->b, c);
        if (!nb) { o->bad = 1; return; }
        o->b = nb; o->cap = c;
    }
    memcpy(o->b + o->n, s, n); o->n += n; o->b[o->n] = 0;
}
static void puts_(Out *o, const char *s) { put(o, s, strlen(s)); }

/* Number.prototype.toString: the shortest digits that read back as the same number */
void md_json_num_text(double d, char out[32])
{
    char tmp[40], digits[24];
    int p, k = 0, e, n, i;
    char *q = out;
    if (d != d || d - d != 0) { strcpy(out, "null"); return; }   /* NaN and Infinity */
    if (d == 0) { strcpy(out, "0"); return; }
    for (p = 1; p <= 17; p++) { snprintf(tmp, sizeof tmp, "%.*e", p - 1, d); if (strtod(tmp, NULL) == d) break; }
    /* tmp is [-]d[.ddd]e[+-]xx */
    {
        const char *s = tmp;
        if (*s == '-') { *q++ = '-'; s++; }
        for (; *s && *s != 'e'; s++) if (*s != '.') digits[k++] = *s;
        e = atoi(s + 1);
    }
    while (k > 1 && digits[k - 1] == '0') k--;
    digits[k] = 0;
    n = e + 1;
    if (k <= n && n <= 21) { memcpy(q, digits, (size_t)k); q += k; for (i = k; i < n; i++) *q++ = '0'; }
    else if (0 < n && n <= 21) { memcpy(q, digits, (size_t)n); q += n; *q++ = '.'; memcpy(q, digits + n, (size_t)(k - n)); q += k - n; }
    else if (-6 < n && n <= 0) { *q++ = '0'; *q++ = '.'; for (i = 0; i < -n; i++) *q++ = '0'; memcpy(q, digits, (size_t)k); q += k; }
    else {
        *q++ = digits[0];
        if (k > 1) { *q++ = '.'; memcpy(q, digits + 1, (size_t)(k - 1)); q += k - 1; }
        q += sprintf(q, "e%c%d", n - 1 < 0 ? '-' : '+', n - 1 < 0 ? 1 - n : n - 1);
    }
    *q = 0;
}

/* a float setting as the fewest digits that read back as the same float (settings on the phone's slider steps, such
   as 1.05 or -2.5, come out as written there) */
void md_json_float_text(float f, char out[32])
{
    int p;
    if (f != f || f - f != 0) { strcpy(out, "null"); return; }
    if (f == 0) { strcpy(out, "0"); return; }
    for (p = 1; p <= 9; p++) { snprintf(out, 32, "%.*g", p, (double)f); if ((float)strtod(out, NULL) == f) break; }
    if (strchr(out, 'e')) { char t[32]; md_json_num_text((double)f, t); strcpy(out, t); }   /* not on any slider step: JavaScript's form */
}

static void put_str(Out *o, const char *s, size_t len)
{
    static const char hex[] = "0123456789abcdef";
    const unsigned char *u = (const unsigned char *)s, *end = u + len;
    put(o, "\"", 1);
    while (u < end) {
        const unsigned char *a = u;
        while (u < end && *u >= 0x20 && *u != '"' && *u != '\\' &&
               !(u[0] == 0xED && u + 1 < end && u[1] >= 0xA0)) u++;   /* a lone surrogate (ED A0..BF ..) is written as \u */
        put(o, (const char *)a, (size_t)(u - a));
        if (u >= end) break;
        if (*u == 0xED) {
            unsigned c = ((unsigned)(u[0] & 0x0F) << 12) | ((unsigned)(u[1] & 0x3F) << 6) | (u + 2 < end ? (unsigned)(u[2] & 0x3F) : 0);
            char esc[7] = { '\\', 'u', hex[c >> 12], hex[(c >> 8) & 15], hex[(c >> 4) & 15], hex[c & 15], 0 };
            puts_(o, esc);
            u += u + 2 < end ? 3 : 2;
            continue;
        }
        switch (*u) {
        case '"': puts_(o, "\\\""); break;
        case '\\': puts_(o, "\\\\"); break;
        case '\b': puts_(o, "\\b"); break;
        case '\f': puts_(o, "\\f"); break;
        case '\n': puts_(o, "\\n"); break;
        case '\r': puts_(o, "\\r"); break;
        case '\t': puts_(o, "\\t"); break;
        default: { char esc[7] = { '\\', 'u', '0', '0', hex[*u >> 4], hex[*u & 15], 0 }; puts_(o, esc); }
        }
        u++;
    }
    put(o, "\"", 1);
}

static void write_value(Out *o, const MdJson *j)
{
    const MdJson *c;
    char num[32];
    switch (j->type) {
    case MDJ_NULL: puts_(o, "null"); break;
    case MDJ_FALSE: puts_(o, "false"); break;
    case MDJ_TRUE: puts_(o, "true"); break;
    case MDJ_NUM:
        if (j->str) put(o, j->str, j->len);   /* the number's text as read (md_json_parse_ex) or as set */
        else { md_json_num_text(j->num, num); puts_(o, num); }
        break;
    case MDJ_STR: put_str(o, j->str ? j->str : "", j->str ? j->len : 0); break;
    case MDJ_ARR: case MDJ_OBJ:
        put(o, j->type == MDJ_ARR ? "[" : "{", 1);
        for (c = j->child; c; c = c->next) {
            if (c != j->child) put(o, ",", 1);
            if (j->type == MDJ_OBJ) { put_str(o, c->key ? c->key : "", c->key ? strlen(c->key) : 0); put(o, ":", 1); }
            write_value(o, c);
        }
        put(o, j->type == MDJ_ARR ? "]" : "}", 1);
        break;
    }
}

char *md_json_write(const MdJson *j, size_t *outlen)
{
    Out o = { NULL, 0, 0, 0 };
    write_value(&o, j);
    if (o.bad || !o.b) { free(o.b); return NULL; }
    if (outlen) *outlen = o.n;
    return o.b;
}

MdJson *md_json_new(MdJsonType t, const char *key)
{
    MdJson *j = node(t);
    if (j && key) {
        j->key = (char *)malloc(strlen(key) + 1);
        if (!j->key) { free(j); return NULL; }
        strcpy(j->key, key);
    }
    return j;
}

MdJson *md_json_copy(const MdJson *j, const char *key)
{
    MdJson *c, **tail;
    const MdJson *k;
    if (!j || !(c = md_json_new(j->type, key))) return NULL;
    c->num = j->num; c->len = j->len;
    if (j->str) {
        if (!(c->str = (char *)malloc(j->len + 1))) { md_json_free(c); return NULL; }
        memcpy(c->str, j->str, j->len); c->str[j->len] = 0;
    }
    for (k = j->child, tail = &c->child; k; k = k->next) {
        if (!(*tail = md_json_copy(k, k->key))) { md_json_free(c); return NULL; }
        tail = &(*tail)->next;
    }
    return c;
}

void md_json_append(MdJson *parent, MdJson *c)
{
    MdJson **tail;
    if (!parent || !c) return;
    for (tail = &parent->child; *tail; tail = &(*tail)->next) {}
    *tail = c; parent->len++;
}

int md_json_set_str(MdJson *j, const char *s, size_t len)
{
    char *b = (char *)malloc(len + 1);
    if (!b) return -1;
    memcpy(b, s, len); b[len] = 0;
    md_json_free(j->child); j->child = NULL;
    free(j->str);
    j->type = MDJ_STR; j->str = b; j->len = len;
    return 0;
}
