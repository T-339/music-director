/* md_json.c: the JSON reader (see md_json.h). A plain recursive-descent parser. */
#include "md_json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *s, *end, *start; char *err; size_t errlen; int depth; } P;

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
                return j;
            }
        }
        break;
    }
    }
    fail(p, "unexpected character");
    return NULL;
}

MdJson *md_json_parse(const char *text, size_t len, char *err, size_t errlen)
{
    P p;
    MdJson *j;
    p.s = p.start = text; p.end = text + len; p.err = err; p.errlen = errlen; p.depth = 0;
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
