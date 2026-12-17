/* md_core.h: md-core, the portable Music Director sound engine (plain C99, no OS calls).
 *
 * A port of the web app's sound (js/01-audio.js). It renders stereo float audio in blocks and
 * never allocates memory after md_create(), so it is safe to run inside an audio callback.
 * Everything runs on one thread: schedule notes (md_inst etc.) between md_render() calls, with
 * times in seconds on the engine's own clock (md_time()). Notes scheduled ahead of time start
 * exactly on their sample.
 *
 * The sounds follow the web app's "Lighter sound" setting (st.lite), the version designed for
 * phones: fewer oscillators per note and the light reverb (cheapVerb) instead of convolution. */
#ifndef MD_CORE_H
#define MD_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Layers, as in the web app (G.lay). Each has its own level (st.mix) into the main bus. */
typedef enum {
    MD_LAY_DRUMS, MD_LAY_BASS, MD_LAY_PAD, MD_LAY_ARP, MD_LAY_GUITAR, MD_LAY_LEAD,
    MD_LAY_RISE, MD_LAY_ACOUSTIC, MD_LAY_FXHIT, MD_LAY_TRACK, MD_LAY_COUNT
} MdLayer;

/* Melodic instruments (INST in the web app): each plays one note. */
typedef enum {
    MD_INST_SYNTH, MD_INST_GUITAR, MD_INST_SQUARE, MD_INST_BRASS, MD_INST_BELL, MD_INST_PLUCK,
    MD_INST_SUPERSAW, MD_INST_ORGAN, MD_INST_NYLON, MD_INST_TWANG, MD_INST_LOFI, MD_INST_CHOIR,
    MD_INST_COUNT
} MdInst;

/* Pad sounds (st.padInst), bass sounds (st.bassInst) and drum kits (st.drumKit). */
typedef enum { MD_PAD_SAW, MD_PAD_CHOIR, MD_PAD_SUPERSAW, MD_PAD_DRAWBAR, MD_PAD_ORGAN, MD_PAD_STRINGS, MD_PAD_COUNT } MdPadInst;
typedef enum { MD_BASS_PULSE, MD_BASS_SUB, MD_BASS_PICK, MD_BASS_UPRIGHT, MD_BASS_GRIT, MD_BASS_COUNT } MdBassInst;
typedef enum { MD_KIT_GATED, MD_KIT_TIGHT, MD_KIT_HEAVY, MD_KIT_BRUSHES, MD_KIT_INDUSTRIAL, MD_KIT_COUNT } MdKit;

/* Settings that shape the sound (the parts of the web app's st and state that 01-audio.js reads). */
typedef struct {
    float mix[MD_LAY_COUNT];   /* layer levels, 0..1 (st.mix; fxhit 0.8, track 0.85) */
    float reverb, delay, feedback, drive, sidechain, width, warmth;  /* st.fx, 0..1 */
    float bpm;                 /* sets the echo time (dotted eighth) */
    float filter;              /* state.filter, 0..1: opens the pad and bass filters */
    int gate;                  /* st.gate: gated reverb on the snare */
    MdPadInst pad_inst;        /* or MD_GM + program: a sampled sound (st.padInst 'gm:N') */
    MdBassInst bass_inst;      /* or MD_GM + program */
    MdKit kit;                 /* or MD_GMD + kit: a sampled drum kit (st.drumKit 'gmd:N') */
    int gtr_tone;              /* st.gtrTone: MD_GM + program, the sampled guitar the rhythm guitar's power chords play on; -1 the synth */
} MdSettings;

/* A pad's own sound settings (the options sheet's channel strip, padFxDefault in js/09-pads.js). */
typedef struct {
    float vol;                 /* 1 */
    float low, mid, high;      /* EQ, dB: shelf at 220 Hz, peak at 1 kHz, shelf at 3.5 kHz */
    float tone, res;           /* tone 0..1 (a low-pass, 1 = open), resonance 0..1 */
    float drive;               /* 0..1 */
    float reverb, delay;       /* extra sends, 0..1 */
    float pan;                 /* -1..1 */
} MdPadFx;

/* Live counters for the load meter and the note budget. */
typedef struct {
    int voices_active;         /* voices sounding now */
    int voices_peak;
    int sources_active;        /* oscillators, noise and string sources sounding now */
    uint32_t voices_stolen;    /* notes that took the place of an older one because the pool was full */
    uint32_t notes_dropped;    /* notes not played at all (no voice free and none worth stealing) */
    int fx_live;               /* effect slots working in the last block (md_fx_reserve) */
    uint32_t fx_skipped;       /* slot-blocks left out because they were past md_fx_limit */
} MdStats;

typedef struct MdEngine MdEngine;

/* Create an engine. max_voices: size of the voice pool (each note uses one voice; a pad chord
 * of 4 notes uses 4). seed: start of the random numbers (detune wobble, noise, pan spread). */
MdEngine *md_create(int sample_rate, int max_voices, uint32_t seed);
void md_destroy(MdEngine *e);

void md_default_settings(MdSettings *s);
void md_set_settings(MdEngine *e, const MdSettings *s);  /* applies levels and effects (applyFx/applyMix) */
const MdSettings *md_settings(const MdEngine *e);

double md_time(const MdEngine *e);   /* seconds of audio rendered so far */
int md_sample_rate(const MdEngine *e);

/* Render frames of interleaved stereo float audio (L, R, L, R...), about -1..1. */
void md_render(MdEngine *e, float *out, int frames);

/* ---- Notes. t is the start time in seconds (md_time() or later), m a MIDI note,
 *      d the length in seconds, v the velocity 0..1. ---- */
void md_inst(MdEngine *e, MdInst inst, MdLayer dest, double t, int m, double d, float v);
void md_pad_note(MdEngine *e, double t, int m, double d, float v);
void md_bass_note(MdEngine *e, double t, int m, double d, float v);
void md_power_chord(MdEngine *e, double t, int m, double d, float v, int mute);
void md_strum(MdEngine *e, double t, int m, const int *intervals, int n, double d, float v, MdInst inst, MdLayer dest);
void md_kick(MdEngine *e, double t, float v);
void md_snare(MdEngine *e, double t, float v);
void md_hat(MdEngine *e, double t, float v, int open);
void md_crash(MdEngine *e, double t, float v);
void md_tom(MdEngine *e, double t, int m, float v);

/* ---- Where notes go. The web app has two sound paths: the band's, which follows the settings above, and
 *      the pads' own (js/29-padbus.js), which pads, sections and the drum machine play through: its own
 *      layer levels, echo and guitar drive at the factory settings, its own compressor and the Pads volume,
 *      sharing only the reverbs and the master. Notes go into the band's path until told otherwise. ---- */
void md_route_band(MdEngine *e);
/* The pads' path. owner >= 0 (any number the caller picks, one per pad) sends the notes through that pad's own
 * channel strip with these settings (fx), as the web app does for a pad whose settings aren't all at their
 * defaults; owner -1 (fx NULL) plays straight into the pads' path. */
void md_route_pads(MdEngine *e, int owner, const MdPadFx *fx);

/* Level meters, for the screens: how loud each pad (MD_METER_PAD + pad, 0..15) and each band layer (MD_METER_LAY +
 * layer, after its level) has been since the last call, roughly (each note is looked at once per 64-sample block, at
 * 8 points, before the channel strips and effects), 0..1 and more. Then they start again from 0. md_route_pads'
 * owner says which pad notes are for (-1: none). */
#define MD_METER_PAD 0
#define MD_METER_LAY 16
#define MD_METERS 24
void md_meters(MdEngine *e, float *out);
/* Each band layer's loudness (mean power) since the last call, as it leaves its level and its strip (a guitar's drive
 * and cabinet too) and before Auto mix's ride, weighted as the phone's Auto mix hears it (a low cut and a lift above
 * 1.5 kHz); 0 for a layer that hasn't sounded. For Auto mix. */
void md_lay_loudness(MdEngine *e, float *out);
/* Auto mix's ride: a gain on each of the 8 band layers after its level and strip, before its sends (1 = none; NULL
 * resets them). Cheap enough to call ten times a second. */
void md_set_lay_trim(MdEngine *e, const float *trim);
void md_set_pad_volume(MdEngine *e, float v);          /* st.padVol, 0..1.5 (1 by default) */
/* For the next notes, until called again with (1, 0): their level into the layer (sends unchanged) and an
 * optional low-pass on the way in (Hz, 0 for none): the web app's per-note gain and "played under" filter. */
void md_note_dry(MdEngine *e, float gain, float lowpass_hz);
/* For the next notes, until called with on 0: a panner of their own after the sound (pan(dest, p) in the web app: p is
   scaled by the stereo width). */
void md_note_pan(MdEngine *e, int on, float pan);
/* The level of the next notes' reverb, echo and gated-reverb sends (1 = as the sound makes them). On the band's path
   the app scales them by the layer's fader over its default level, at most 1.5 (28-sends.js, post-fader sends). */
void md_note_sends(MdEngine *e, float gain);
/* For the next notes, until called again (0: none): a number of the caller's that md_release_tag lets go of. The notes
   are given their usual length (make it long for a held chord); md_release_tag ends them sooner: from the next sample,
   each fades from its level now with time constant tc (seconds) and ends after about 7 of them. Notes of the tag
   planned to start later are dropped. */
void md_note_tag(MdEngine *e, int tag);
void md_release_tag(MdEngine *e, int tag, float tc);
/* A band layer's own channel strip (st.layFx in the web app: the Band tab's layer sheet): EQ, drive, tone, pan, reverb and
   echo, after the layer's level. fx NULL (or the defaults) for none. Its vol isn't used (that is the layer's level). */
void md_set_layer_fx(MdEngine *e, MdLayer lay, const MdPadFx *fx);
void md_pad_fx_default(MdPadFx *f);
int md_pad_fx_on(const MdPadFx *f);                    /* any setting away from its default (padFxOn) */

void md_stats(const MdEngine *e, MdStats *out);

/* The handheld's own sound. handheld 1: a smoother, fuller reverb, samples read on a curve, and md_output's last
   stage (a soft ceiling in place of a hard clip, and dither). speaker 1: shaped for the built-in speaker (one channel,
   the bass it can't play taken out, levelled and louder). md_create starts with both 0, the web app's sound, which the
   comparison tests check against. */
void md_set_output(MdEngine *e, int handheld, int speaker);
/* The song's master stage, on the whole mix before the limiter (the handheld's mastering, as a BR-80's): EQ (low shelf
 * at 120 Hz, a peak at 1 kHz, a high shelf at 6 kHz, -12..12 dB each), glue (0..1: a bus compressor, from gentle to
 * firm), loudness (0..1: up to 9 dB more into the limiter) and width (0..2: 1 as it is, 0 mono). All at 0 (width 1),
 * it is left out and the sound is as before. */
typedef struct { float low, mid, high, glue, loud, width; } MdMaster;
void md_master_default(MdMaster *m);
void md_set_master(MdEngine *e, const MdMaster *m);
/* The last stage: frames of rendered stereo (md_render's, plus anything mixed in after it) to 16-bit samples. */
void md_output(MdEngine *e, const float *in, int16_t *out, int frames);
/* Filters in fixed point (1, the default: much faster on the RG280V) or floating point (0). One switch for the whole
   program, for timing the two; it can change between md_render() calls. */
void md_fixed_filters(int on);
int md_fixed_filters_on(void);

/* ---- Effect slots (the handheld's own, milestone FX of Music Director Lite; not in the web app). Each pad's channel
 *      strip can run a chain of up to 4 effects before its EQ, drive, tone and pan, one chain per part (the notes'
 *      destination). Nothing changes until md_fx_reserve is called: an engine without it plays every chain dry, as
 *      the phone does. Each effect has three settings, 0..1 (p[0] is the main one, mostly Amount); some settings are
 *      steps (md_fx_param_steps: step k of n is k / (n - 1)). Pitch shift and harmony work on the notes, so they do
 *      nothing here: the song player (md_song.c) moves and adds the notes. ---- */
enum {
    MD_FX_NONE, MD_FX_FILTER, MD_FX_AUTOWAH, MD_FX_DRIVE, MD_FX_CRUSH, MD_FX_CHORUS, MD_FX_FLANGER, MD_FX_PHASER,
    MD_FX_TREMOLO, MD_FX_AUTOPAN, MD_FX_VIBRATO, MD_FX_RING, MD_FX_WIDEN, MD_FX_COMP, MD_FX_GATE, MD_FX_LIMIT, MD_FX_EQ,
    MD_FX_PITCH, MD_FX_HARMONY, MD_FX_ECHO, MD_FX_PINGPONG, MD_FX_TAPE, MD_FX_ROOM, MD_FX_HALL, MD_FX_PLATE,
    MD_FX_SPRING, MD_FX_ROTARY, MD_FX_STUTTER, MD_FX_TAPESTOP, MD_FX_REVERSE, MD_FX_PUMP, MD_FX_COUNT
};
#define MD_FX_SLOTS 4
typedef struct { int type; float p[3]; } MdFxSlot;
typedef struct { int n; MdFxSlot slot[MD_FX_SLOTS]; float level; } MdFxChain;   /* level: the part's own level, 0..1.5 */
void md_fx_chain_init(MdFxChain *c);       /* no effects, level 1 */
int md_fx_chain_on(const MdFxChain *c);    /* any effect, or the level moved */
/* Effects' memory (about 17 MB: each slot's delay line and the shared reverbs). Not from the sound thread. 0 done. */
int md_fx_reserve(MdEngine *e);
int md_fx_ready(const MdEngine *e);
/* For the next notes, until md_route_band or NULL: the chain on the channel strip they go through (md_route_pads with an
 * owner), and their tuning in cents (the pitch shifter's Fine). */
void md_note_chain(MdEngine *e, const MdFxChain *c);
void md_note_tune(MdEngine *e, float cents);
/* Where the bars are, for the effects that follow the tempo: a bar starts at t (seconds, engine time), at bpm. */
void md_fx_clock(MdEngine *e, double t_bar, float bpm);
/* At most this many effect slots work at once across every strip (0: no limit, as for a WAV); past it they pass the
 * sound through untouched (counted in MdStats.fx_skipped). */
void md_fx_limit(MdEngine *e, int slots);
#define MD_FX_LIVE_LIMIT 6          /* the handheld's live limit: the busiest song stays near 75% of the chip with six (QEMU timing; to be confirmed on the device) */
/* For tests: one chain on these buffers (frames of mono L and R), with its own state (reset when the chain's types
 * change; NULL resets it). Not while the engine is rendering. */
void md_fx_test(MdEngine *e, const MdFxChain *c, float *L, float *R, int frames);
/* The catalogue, for the screens and the save file */
const char *md_fx_key(int type);           /* "chorus": the save file's name for it */
int md_fx_from_key(const char *key);       /* -1 if unknown */
const char *md_fx_name(int type);          /* "Chorus" */
const char *md_fx_kind(int type);          /* "modulation", "time", "notes"... */
const char *md_fx_param_name(int type, int k);   /* k 0..2; NULL where it has none */
int md_fx_param_steps(int type, int k);    /* 0: a smooth setting; else how many choices */
void md_fx_param_text(int type, int k, float v, char *out, size_t n);   /* "40%", "1/8", "+7 semitones" */
void md_fx_preset(int type, int which, MdFxSlot *out);   /* which: 0 Subtle, 1 Classic, 2 Wild */
int md_fx_cost(int type);                  /* one slot's share of the sound's time on the RG280V, in tenths of a percent */
int md_fx_on_notes(int type);              /* 1: pitch shift and harmony, which move and add notes */

/* ---- Sampled sounds (js/26-samples.js): the phone's General MIDI instruments and drum kits (GeneralUser GS),
 *      from the sample pack tools/make_gm_pack.py makes. They go wherever a sound's code goes: an MdInst, the pad
 *      and bass sounds, the guitar tone (MD_GM + program, 0..127) and the drum kit (MD_GMD + kit). A sampled sound
 *      that isn't ready (no pack, or not prepared) plays the phone's synth stand-in. ---- */
#define MD_GM 1000
#define MD_GMD 2000
/* Decodes one Ogg Vorbis recording to mono 16-bit (malloc'd; md-core frees it). Returns the frames, or -1. */
typedef int (*MdGmDecode)(const unsigned char *ogg, int bytes, int16_t **pcm);
int md_gm_open(const char *pack_path, MdGmDecode decode);   /* 1 if the pack can be read (one pack for the program) */
void md_gm_close(void);
void md_gm_rate(int hz);                   /* the program's sound rate, below 48 kHz: recordings got ready after this are made at it */
/* Decode an instrument's or kit's recordings so its notes can play. Not from the sound thread (it reads the pack
   and allocates); safe while the sound plays. Returns 1 when it's ready. */
int md_gm_prepare(int code);
int md_gm_ready(int code);
/* md_gm_later(1): from then on md_gm_prepare (and so md_song_load) only notes which sounds are wanted, and returns
   0; md_gm_prepare_wanted() gets them ready, from a thread of the program's own (one at a time), and returns how many. */
void md_gm_later(int on);
int md_gm_prepare_wanted(void);
int md_gm_code(const char *name);          /* 'gm:N' -> MD_GM + N, 'gmd:N' -> MD_GMD + N, else -1 */
const char *md_gm_key(int code);           /* MD_GM + N -> 'gm:N' (the web app's name for it), NULL if not one */
const char *md_gm_name(int code);          /* 'Grand Piano', 'Standard kit' (GM_NAMES and GM_KITS), NULL if not one */
size_t md_gm_bytes(void);                  /* memory the prepared recordings take */

/* Names, for tools and logs. md_inst_name and md_inst_from_name also take sampled instruments ('gm:N'). */
const char *md_inst_name(MdInst i);
int md_inst_from_name(const char *name);   /* -1 if unknown */
const char *md_layer_name(MdLayer l);
int md_layer_from_name(const char *name);
int md_pad_from_name(const char *name);
int md_bass_from_name(const char *name);
int md_kit_from_name(const char *name);

#ifdef __cplusplus
}
#endif
#endif
