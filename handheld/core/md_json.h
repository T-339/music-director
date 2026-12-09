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
    char *str;                  /* MDJ_STR: the text, decoded to UTF-8 and ended with a 0 */
    size_t len;                 /* MDJ_STR: bytes; MDJ_ARR and MDJ_OBJ: how many items */
    char *key;                  /* the item's name, when it is inside an object */
    struct MdJson *child;       /* first item of an array or object */
    struct MdJson *next;        /* the next item in the same array or object */
} MdJson;

/* Read a JSON text. Returns NULL if it isn't valid JSON (err, if given, says where). */
MdJson *md_json_parse(const char *text, size_t len, char *err, size_t errlen);
void md_json_free(MdJson *j);

/* Reading. All of them accept NULL (an item that isn't there) and then give the fallback. */
const MdJson *md_json_get(const MdJson *obj, const char *key);   /* an object's item by name */
const MdJson *md_json_at(const MdJson *arr, size_t i);           /* an array's item by number */
double md_json_num(const MdJson *j, double fallback);            /* a number */
const char *md_json_str(const MdJson *j);                        /* a string, or NULL */
int md_json_truthy(const MdJson *j);   /* as JavaScript decides "if (x)": false, 0, "", null and missing are 0 */
int md_json_is(const MdJson *j, MdJsonType t);

#ifdef __cplusplus
}
#endif
#endif
