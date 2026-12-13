/* md_band.h: the band (plain C99): the web app's composer and band brain (js/02-composer.js, js/03-brain.js).
 *
 * No fixed score: chord loops in the song's key and scale, a lead melody with the next one rising underneath it and
 * taking over, drums, bass, pad, arpeggio, rhythm guitar and acoustic moments, all following one energy (0..1). With
 * the band brain on, a conductor changes the arrangement only on 2- or 4-bar lines, brings new parts in one or two at
 * a time, plans fills and drops, and every player has its own feel (groove, swing, human timing and accents).
 *
 * The player (md_song.h) drives it on its own 16th-note clock, so the band and the pads play in time: see
 * md_player_band. The handheld runs it as the web app's "steady" mode: the energy is set by hand (st.inten); the game's
 * meter, danger, beam and meltdown are not part of it. What the web app's "inspire" (INS) and drum machine add to the
 * band is not here either. Every note the band plays is kept (CAP in js/05-capture.js), so the last bars can be caught. */
#ifndef MD_BAND_H
#define MD_BAND_H
#include <stddef.h>
#include <stdint.h>
#include "md_core.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { MD_RHY_CHUG, MD_RHY_GALLOP, MD_RHY_SUSTAIN, MD_RHY_BOSSA, MD_RHY_TWANG, MD_RHY_OFF, MD_RHY_COUNT };   /* st.rhythmInst */
enum { MD_BSTY_PULSE, MD_BSTY_OCTAVE, MD_BSTY_SUB, MD_BSTY_PICK, MD_BSTY_UPRIGHT, MD_BSTY_GRIT, MD_BSTY_COUNT };   /* st.bassInst */
enum { MD_GROOVE_STRAIGHT, MD_GROOVE_LAID, MD_GROOVE_PUSH, MD_GROOVE_SWUNG, MD_GROOVE_SHUFFLE, MD_GROOVE_COUNT };
#define MD_BAND_LEADS 24

/* The settings the band plays with (st in the web app). */
typedef struct {
    int key;                   /* 0 = C */
    int scale;                 /* 0 aeolian, 1 harmonic, 2 phrygian, 3 dorian, 4 mixolydian, 5 ionian */
    float bpm;
    float inten;               /* the energy, 0..1 (st.inten) */
    int brain;                 /* the band brain (st.brain) */
    int groove;                /* st.feel.groove; -1 (an unknown one) plays straight */
    float swing, human, fills; /* st.feel */
    int evo;                   /* bars before a rising melody takes over (st.evo) */
    float ac_freq, prog_evo;   /* how often acoustic moments and new chord loops come (st.acFreq, st.progEvo) */
    int nleads;                /* the lead instruments taking turns (leadRotation: LEADS in order, those st.leads has on), */
    char leads[MD_BAND_LEADS][16];   /* by name: "synth", "brass", "gm:40"... (one with no sound here plays as the synth) */
    int rhythm, bass;          /* MD_RHY_, MD_BSTY_ */
    int arp_inst, ac_inst;     /* MdInst (st.arpInst, st.acInst) */
    float mix[8];              /* st.mix: drums, bass, pad, arp, guitar, lead, rise, acoustic (a part at 0 doesn't play) */
    /* st.automix (js/22-mix.js): on, the preset (MD_AUTOMIX_*), how strongly, and room for the lead. The band leaves it
       to the program: md-core only measures (md_lay_loudness). */
    int am_on, am_preset, am_room;
    float am_strength;
    /* sound names as the backup has them, written into catches (rec in js/05-capture.js) */
    char kit[16], pad[16], arp[16], ac[16], bass_name[16], tone[32];
    /* Band style (the handheld's, Build 6.3; st.bandStyle). style: MD_BSTYLE_*, blended in by `blend` (0 the band's own
       settings as above, 1 the style's): the feel and fills move smoothly, the grooves' timing too, and the guitar's and
       bass's patterns take the style's in that share of 2-bar stretches. follow: MD_FOLLOW_*. surprise: how far the
       players stray from their motifs (0 the same every time, 0.35 as before, 1 a lot: leaps, rests, other chords).
       memory: how often earlier melodies come back, changed. */
    int style, follow;
    float blend, surprise, memory;
} MdBandSet;
enum { MD_BSTYLE_ROCK, MD_BSTYLE_METAL, MD_BSTYLE_FUNK, MD_BSTYLE_BOSSA, MD_BSTYLE_COUNTRY, MD_BSTYLE_BLUES, MD_BSTYLE_AMBIENT,
       MD_BSTYLE_ELECTRO, MD_BSTYLE_COUNT };
extern const char *const md_band_style_keys[MD_BSTYLE_COUNT];    /* "rock", "metal"... as st.bandStyle.style has them */
extern const char *const md_band_style_names[MD_BSTYLE_COUNT];   /* "Rock", "Metal"... */
/* follow: off (the band's own chord loops), the chords played on the Chords screen (md_band_follow_chord), or those and,
   when none have been played, the pads' (md_band_follow_pads) */
enum { MD_FOLLOW_OFF, MD_FOLLOW_CHORDS, MD_FOLLOW_PADS, MD_FOLLOW_COUNT };
extern const char *const md_band_follow_keys[MD_FOLLOW_COUNT];   /* "off", "chords", "pads" */

enum { MD_AUTOMIX_BALANCED, MD_AUTOMIX_LEAD, MD_AUTOMIX_HEAVY, MD_AUTOMIX_CLUB, MD_AUTOMIX_WIDE, MD_AUTOMIX_WARM, MD_AUTOMIX_GAME,
       MD_AUTOMIX_FADERS, MD_AUTOMIX_COUNT };
extern const char *const md_automix_keys[MD_AUTOMIX_COUNT];   /* "balanced", "lead", ... as st.automix.preset has them */
void md_band_default(MdBandSet *b);

typedef struct MdBand MdBand;
MdBand *md_band_new(uint32_t seed);
void md_band_free(MdBand *b);
void md_band_set(MdBand *b, const MdBandSet *set);
void md_band_get(const MdBand *b, MdBandSet *out);
void md_band_drum_machine(MdBand *b, int on);   /* the drum machine is playing: the band leaves the drums to it */
/* Follow (Build 6.3). A chord played now (on the Chords screen): root 0-11 (C = 0) and its intervals from the root. With
 * follow on, the band takes it from its next beat, and keeps each bar's chord as it's played (up to 8 bars): once you
 * stop, it loops the progression you played, until you play again or md_band_follow_clear. A chord played in the last
 * three sixteenths of a bar counts for the next bar. Hold the player's lock. */
void md_band_follow_chord(MdBand *b, int root, const int *ivs, int n);
void md_band_follow_clear(MdBand *b);
/* The pads' notes in the bar about to play, as weights by pitch class (C = 0), for MD_FOLLOW_PADS (the player calls it
 * before md_band_bar); all zero: no pad notes. */
void md_band_follow_pads(MdBand *b, const float *w12);
int md_band_wants_pads(const MdBand *b);

/* For the player. reset: the clock starts (startMusic). step: one 16th note at time t (step 0..15 in the bar, bar the
 * bar count); on: the band is playing (state.bandOn); the energy moves towards its setting either way. bar: a new bar
 * has begun (barTick), called whether the band is playing or not, as the web app does. */
void md_band_reset(MdBand *b);
void md_band_step(MdBand *b, MdEngine *e, double t, int step, int bar, int on);
void md_band_bar(MdBand *b, int bar);

typedef struct {
    char chord[8];             /* the chord now, "G#m" */
    char next[8];              /* the next bar's, as the chord loop is now (a phrase can still change it) */
    const char *section;       /* "Calm", "Build", "Battle", "Full assault" or "Acoustic moment" */
    float energy;              /* the energy now (state.intensity), moving towards the setting */
    float arranged;            /* the conductor's arranged energy (state.arrI) */
    const char *lead, *rise;   /* the lead melody's instrument and the rising one's ("synth", "gm:40"...) */
    float rise_level;          /* how far the rising melody has risen, 0.1..1 */
    int acoustic;              /* bars left of an acoustic moment */
    int fill;                  /* a fill or drop planned for the end of this bar: 0 none, 1 roll, 2 toms, 3 kick and
                                  snare, 4 pickup, 5 stop, 6 drop */
    unsigned layers;           /* parts playing at the arranged energy, a bit per MdLayer */
    int following;             /* this bar's chord: 0 the band's own, 1 your chords, 2 the pads' */
    char prog[64];             /* your chords as the band loops them, "C Am F G" ("" none) */
    unsigned msgs;             /* goes up with each message */
    const char *msg;           /* the latest: "A new melody has risen to the top", "Acoustic moment"... */
} MdBandInfo;
void md_band_info(const MdBand *b, MdBandInfo *out);

/* Notes the band has played (for drawing): those from abs step `from` (bar * 16 + step) on, newest last. */
typedef struct { int abs; unsigned char lane, kind; short m; float d, v; } MdBandNote;
int md_band_notes(const MdBand *b, int from, MdBandNote *out, int max);
const char *md_band_kind_name(int kind);   /* "kick", "snare"... "mel" (the web app's note kinds) */

/* "Catch the last n bars" (catchBars): the bars before `bar` as a catch object (JSON text to free()), as the web app
 * makes it, without id and time (md_song_add_catch adds those). NULL if nothing played in them (err says why). */
char *md_band_catch(const MdBand *b, int bars, int bar, const char *name, size_t *len, char *err, size_t errlen);

#ifdef __cplusplus
}
#endif
#endif
