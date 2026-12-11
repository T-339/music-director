/* gm_decode.c: the Ogg Vorbis decoder the tools give md-core for the sample pack (md_gm_open), with stb_vorbis.
 * gm_open_pack() opens the pack the tools use: -gm's path, else $MD_GM, else build/md-gm.pack. */
#include "md_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

int gm_decode(const unsigned char *ogg, int bytes, int16_t **pcm)
{
    int ch = 0, rate = 0, n, i;
    short *out = NULL;
    n = stb_vorbis_decode_memory(ogg, bytes, &ch, &rate, &out);
    if (n <= 0 || !out || ch < 1) { free(out); return -1; }
    if (ch > 1) {   /* the recordings are mono; mix down anything that isn't */
        for (i = 0; i < n; i++) { int k, s = 0; for (k = 0; k < ch; k++) s += out[i * ch + k]; out[i] = (short)(s / ch); }
    }
    *pcm = (int16_t *)out;
    return n;
}

int gm_open_pack(const char *path)
{
    const char *p = path ? path : getenv("MD_GM");
    if (!p) p = "build/md-gm.pack";
    if (!*p || !strcmp(p, "none")) return 0;
    return md_gm_open(p, gm_decode);
}
