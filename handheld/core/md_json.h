/* md_json.h: a small JSON reader for md-core (plain C99), enough for the web app's backup files.
 * It reads the whole text into a tree in one go (memory comes from malloc, so call it outside the audio
 * callback) and the tree is then read with the helpers below. */
#ifndef MD_JSON_H
#define MD_JSON_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { MDJ_NULL, MDJ_FALSE, MDJ_TRUE, MDJ_NUM, MDJ_STR, MDJ_ARR, MDJ_OBJ } MdJsonType;

typedef struct MdJson {
    MdJsonType type;
    double num;                 /* MDJ_NUM */
    char *str;                  /* MDJ_STR: the text, decoded to UTF-8 and ended with a 0; MDJ_NUM: its own text, or NULL */
    size_t len;                 /* MDJ_STR: bytes; MDJ_ARR and MDJ_OBJ: how many items */
    char *key;                  /* the item's name, when it is inside an object */
    struct MdJson *child;       /* first item of an array or object */
    struct MdJson *next;        /* the next item in the same array or object */
} MdJson;

/* Read a JSON text. Returns NULL if it isn't valid JSON (err, if given, says where). */
MdJson *md_json_parse(const char *text, size_t len, char *err, size_t errlen);
/* The same, and with keep_numbers each number also keeps its own text (in str and len), which md_json_write writes
 * back as it was. Some C libraries (uClibc on the RG280V) don't read every number back to exactly the same value,
 * so this is how a backup is written again without changing the numbers it doesn't mean to. */
MdJson *md_json_parse_ex(const char *text, size_t len, int keep_numbers, char *err, size_t errlen);
void md_json_free(MdJson *j);

/* Reading. All of them accept NULL (an item that isn't there) and then give the fallback. */
const MdJson *md_json_get(const MdJson *obj, const char *key);   /* an object's item by name */
const MdJson *md_json_at(const MdJson *arr, size_t i);           /* an array's item by number */
double md_json_num(const MdJson *j, double fallback);            /* a number */
const char *md_json_str(const MdJson *j);                        /* a string, or NULL */
int md_json_truthy(const MdJson *j);   /* as JavaScript decides "if (x)": false, 0, "", null and missing are 0 */
int md_json_is(const MdJson *j, MdJsonType t);

/* Writing. md_json_write gives the text JSON.stringify would (no spaces, numbers in JavaScript's shortest form,
 * the same escapes), so a tree read and written again comes out as the same text. Free the result with free(). */
char *md_json_write(const MdJson *j, size_t *outlen);
void md_json_num_text(double d, char out[32]);        /* a number as JavaScript writes it */
void md_json_float_text(float f, char out[32]);       /* a float setting as the fewest digits that are that float */
/* Changing a tree: a new item (with a name, for an object; link it in yourself), and a string's text. */
MdJson *md_json_new(MdJsonType t, const char *key);
int md_json_set_str(MdJson *j, const char *s, size_t len);
/* A deep copy of j (numbers keep their own text), named key (or unnamed with NULL). NULL if out of memory. */
MdJson *md_json_copy(const MdJson *j, const char *key);
/* Add c at the end of an array or object. */
void md_json_append(MdJson *parent, MdJson *c);

#ifdef __cplusplus
}
#endif
#endif
