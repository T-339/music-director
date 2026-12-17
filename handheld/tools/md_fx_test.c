/* md_fx_test.c: checks the handheld's effect slots (milestone FX of Music Director Lite).
 *
 *   md_fx_test backup.json [saved.json]
 * For every effect: silence in gives silence out, and a known input gives the output it should (a filter's cut, an
 * echo's exact delay, a limiter's ceiling...). Then the song's side: a part's chain saved as the catch's hhFx and
 * loaded back, a pad's copy carrying it, the pitch shifter and harmoniser moving and adding notes, the save opening
 * where the effects aren't reserved (as the full app and the phone open it) and playing exactly as before, and the
 * slot limit. Prints one line per check and exits 1 if any fails. With saved.json it writes the save with effects
 * there (for tools/phone_load_check.js).
 *
 *   md_fx_test -time backup.json [slots]
 * Timing instead (run the MIPS build under QEMU): each effect's cost for one slot, as a share of real time at 32 kHz,
 * then the backup's song, second by second, without effects and with that many slots working (default 8) on its
 * parts: the busiest second of each. */
#include "md_core.h"
#include "md_song.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails, checks;
#define CHECK(cond, ...) do { checks++; if (cond) { printf("ok    "); } else { fails++; printf("FAIL  "); } printf(__VA_ARGS__); printf("\n"); } while (0)

#define SR 32000
#define N (SR * 3)
static float L[N], R[N], X[N];

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)n + 1);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
    fclose(f);
    if (buf) { buf[n] = 0; *len = (size_t)n; }
    return buf;
}

static MdFxChain one(int type, float a, float b, float c)
{
    MdFxChain ch;
    md_fx_chain_init(&ch);
    ch.n = 1; ch.slot[0].type = type; ch.slot[0].p[0] = a; ch.slot[0].p[1] = b; ch.slot[0].p[2] = c;
    return ch;
}
/* a fresh engine for each check (clock at a bar at 0, 120 bpm: a beat is 16000 samples) */
static MdEngine *E;
static void run(const MdFxChain *ch, int n)
{
    if (E) md_destroy(E);
    E = md_create(SR, 8, 1);
    md_fx_reserve(E);
    md_fx_clock(E, 0, 120);
    md_fx_test(E, ch, L, R, n);
}
static void sine(float hz, float amp, int n) { int i; for (i = 0; i < n; i++) L[i] = R[i] = X[i] = amp * sinf(2 * 3.14159265f * hz * i / SR); }
static void zero(int n) { memset(L, 0, sizeof(float) * n); memset(R, 0, sizeof(float) * n); memset(X, 0, sizeof(float) * n); }
static void impulse(int n, int at) { zero(n); L[at] = R[at] = X[at] = 1.0f; }
static double rms(const float *x, int a, int b) { double s = 0; int i; for (i = a; i < b; i++) s += (double)x[i] * x[i]; return b > a ? sqrt(s / (b - a)) : 0; }
static double db(double x) { return 20 * log10(x > 1e-12 ? x : 1e-12); }
static float peak(const float *x, int a, int b) { float m = 0; int i; for (i = a; i < b; i++) if (fabsf(x[i]) > m) m = fabsf(x[i]); return m; }
static int argmax(const float *x, int a, int b) { int i, k = a; for (i = a; i < b; i++) if (fabsf(x[i]) > fabsf(x[k])) k = i; return k; }
/* the level of one frequency (Goertzel), as a sine's amplitude */
static double tone(const float *x, int a, int b, double hz)
{
    double w = 2 * 3.14159265358979 * hz / SR, c = 2 * cos(w), s1 = 0, s2 = 0, s0;
    int i;
    for (i = a; i < b; i++) { s0 = x[i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return 2 * sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / (b - a);
}
static int crossings(const float *x, int a, int b) { int i, n = 0; for (i = a + 1; i < b; i++) if ((x[i - 1] < 0) != (x[i] < 0)) n++; return n; }

static void silence_checks(void)
{
    int t, bad = 0;
    char who[400] = "";
    for (t = 1; t < MD_FX_COUNT; t++) {
        int w;
        for (w = 0; w < 3; w++) {
            MdFxChain ch;
            md_fx_chain_init(&ch);
            md_fx_preset(t, w, &ch.slot[0]); ch.n = 1;
            zero(N);
            run(&ch, SR * 2);
            if (peak(L, 0, SR * 2) != 0.0f || peak(R, 0, SR * 2) != 0.0f) { bad++; strncat(who, md_fx_name(t), 380 - strlen(who)); strcat(who, " "); }
        }
    }
    CHECK(!bad, "silence in gives silence out: all %d effects at Subtle, Classic and Wild %s", MD_FX_COUNT - 1, who);
}

/* Each effect at its Classic starting point clearly changes a plucked bass line (a note a beat, 120 bpm): what it
   adds or takes away is no more than 8 dB under the sound itself (Lite FX.1: "the effects aren't very pronounced"),
   and the wah and drive come out about as loud as they went in */
static void pronounced_checks(void)
{
    static const float HZ[4] = { 110, 130.8f, 164.8f, 196 };
    int t, i, weak = 0;
    char list[400] = "";
    for (t = 1; t < MD_FX_COUNT; t++) {
        MdFxChain ch;
        double sd = 0, sx = 0, sw = 0, chg, lvl;
        if (md_fx_on_notes(t) || t == MD_FX_GATE || t == MD_FX_COMP || t == MD_FX_LIMIT || t == MD_FX_TAPESTOP) continue;   /* (the dynamics work on louder sounds; tape stop every 2 bars, longer than this) */
        for (i = 0; i < N; i++) {
            int k = i % 16000;
            float ph = fmodf(HZ[(i / 16000) & 3] * k / SR, 1.0f);
            X[i] = L[i] = R[i] = 0.3f * (2 * ph - 1) * expf(-k / (0.35f * SR));
        }
        md_fx_chain_init(&ch); ch.n = 1; md_fx_preset(t, 1, &ch.slot[0]);
        run(&ch, N);
        for (i = 0; i < N; i++) {
            double w = 0.5 * (L[i] + R[i]), d = 0.5 * (L[i] - R[i]);
            sd += (w - X[i]) * (w - X[i]) + d * d; sx += (double)X[i] * X[i]; sw += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]);
        }
        chg = 10 * log10(sd / sx); lvl = 10 * log10(sw / sx);
        if (chg < -8.0) { weak++; snprintf(list + strlen(list), sizeof list - strlen(list), " %s %.1f", md_fx_name(t), chg); }
        if (t == MD_FX_AUTOWAH || t == MD_FX_DRIVE) CHECK(fabs(lvl) < 4.0, "%s, Classic: %+.1f dB louder than it went in", md_fx_name(t), lvl);
    }
    CHECK(!weak, "every effect at Classic changes the sound by more than -8 dB%s%s", weak ? ": too gentle:" : "", list);
}

static void effect_checks(void)
{
    MdFxChain ch;
    int i, k, ok;
    double a, b;

    /* Filter: a low-pass at 260 Hz keeps 100 Hz and takes 4 kHz down by more than 30 dB; the high-pass the other way */
    ch = one(MD_FX_FILTER, 0.3f, 0, 0); sine(100, 0.5f, SR); run(&ch, SR); a = rms(L, SR / 2, SR) / rms(X, SR / 2, SR);
    ch = one(MD_FX_FILTER, 0.3f, 0, 0); sine(4000, 0.5f, SR); run(&ch, SR); b = rms(L, SR / 2, SR) / rms(X, SR / 2, SR);
    CHECK(fabs(db(a)) < 3 && db(b) < -30, "Filter, low-pass at 260 Hz: 100 Hz %+.1f dB, 4 kHz %+.1f dB", db(a), db(b));
    ch = one(MD_FX_FILTER, 0.3f, 0, 1); sine(100, 0.5f, SR); run(&ch, SR); a = rms(L, SR / 2, SR) / rms(X, SR / 2, SR);
    ch = one(MD_FX_FILTER, 0.3f, 0, 1); sine(4000, 0.5f, SR); run(&ch, SR); b = rms(L, SR / 2, SR) / rms(X, SR / 2, SR);
    CHECK(db(a) < -12 && fabs(db(b)) < 1, "Filter, high-pass at 260 Hz: 100 Hz %+.1f dB, 4 kHz %+.1f dB", db(a), db(b));

    /* Auto-wah: played quietly its filter stays low (300 Hz comes through); played loud it opens up past it */
    ch = one(MD_FX_AUTOWAH, 1, 0.5f, 0.5f);
    for (i = 0; i < SR; i++) L[i] = R[i] = X[i] = 0.6f * sinf(2 * 3.14159265f * 300 * i / SR);
    run(&ch, SR); a = rms(L, SR / 2, SR) / 0.6;
    for (i = 0; i < SR; i++) L[i] = R[i] = X[i] = 0.02f * sinf(2 * 3.14159265f * 300 * i / SR);
    run(&ch, SR); b = rms(L, SR / 2, SR) / 0.02;
    CHECK(b > a * 2, "Auto-wah: 300 Hz played quietly comes through %.1f dB more than played loud", db(b / a));

    /* Drive: a clean 200 Hz sine comes out with a third harmonic, and never above full scale */
    ch = one(MD_FX_DRIVE, 1, 0.8f, 0.5f); sine(200, 0.5f, SR); run(&ch, SR);
    a = tone(L, SR / 2, SR, 600) / tone(L, SR / 2, SR, 200);
    CHECK(db(a) > -30 && peak(L, 0, SR) <= 1.0f, "Drive (distortion): 3rd harmonic at %+.1f dB, peak %.2f", db(a), peak(L, 0, SR));
    for (k = 0; k < 3; k++) { ch = one(MD_FX_DRIVE, 1, 0.8f, k * 0.5f); sine(200, 0.9f, SR); run(&ch, SR); if (peak(L, 0, SR) > 1.0f) break; }
    CHECK(k == 3, "Drive: overdrive, distortion and fuzz all stay inside full scale");

    /* Bitcrusher: 2 bits leave at most five levels (-1, -0.5, 0, 0.5, 1); the rate setting holds each for 32 samples */
    ch = one(MD_FX_CRUSH, 1, 1, 0); sine(110, 0.9f, SR); run(&ch, SR);
    ok = 1; for (i = 0; i < SR; i++) { float q = L[i] * 2; if (fabsf(q - roundf(q)) > 1e-5f) ok = 0; }
    CHECK(ok, "Bitcrusher at 2 bits: every sample on a step of 0.5");
    ch = one(MD_FX_CRUSH, 1, 0, 1); sine(110, 0.9f, SR); run(&ch, SR);
    ok = 1; for (i = 0; i < SR; i += 32) for (k = 1; k < 32; k++) if (L[i + k] != L[i]) ok = 0;
    CHECK(ok, "Bitcrusher at the lowest rate: each value held for 32 samples");

    /* Chorus: fully wet, a click comes out 12.5 to 18.5 ms later; Flanger: within 0.3 to 4.4 ms, and again (feedback) */
    ch = one(MD_FX_CHORUS, 1, 0.3f, 1); impulse(SR, 100); run(&ch, SR / 10);
    k = argmax(L, 0, SR / 10) - 100;
    CHECK(k >= 0.012 * SR && k <= 0.0186 * SR, "Chorus: the click comes back %.1f ms later", k * 1000.0 / SR);
    ch = one(MD_FX_FLANGER, 1, 0.3f, 0.9f); impulse(SR, 100); run(&ch, SR / 10);
    k = argmax(L, 0, SR / 10) - 100;
    CHECK(k >= 0.0003 * SR && k <= 0.0044 * SR && peak(L, 100 + k + 4, SR / 10) > 0.3f, "Flanger: the click %.2f ms later, then again round the loop", k * 1000.0 / SR);

    /* Phaser: noise comes out with notches (less energy), and changing over time */
    ch = one(MD_FX_PHASER, 1, 0.5f, 0); { unsigned r = 1; for (i = 0; i < SR; i++) { r = r * 1103515245u + 12345u; L[i] = R[i] = X[i] = ((r >> 9) / 4194304.0f - 1.0f) * 0.3f; } }
    run(&ch, SR); a = rms(L, 0, SR) / rms(X, 0, SR);
    CHECK(db(a) < -1 && db(a) > -12, "Phaser: noise loses %.1f dB to its notches", -db(a));

    /* Tremolo at a quarter note (2 Hz at 120 bpm), depth 1: from silence to full, back each 16000 samples */
    ch = one(MD_FX_TREMOLO, 1, 0.3f, 0);
    for (i = 0; i < SR * 2; i++) L[i] = R[i] = X[i] = 0.5f;
    run(&ch, SR * 2);
    CHECK(peak(L, 16000, 32000) > 0.49f && fabsf(L[16000 + 12000]) < 0.01f && fabsf(L[16000 + 12000] - L[32000 + 12000]) < 1e-3f,
          "Tremolo, 1/4 at 120 bpm: full %.2f, silent %.3f three quarters of the way, the same a beat later", peak(L, 16000, 32000), L[28000]);

    /* Auto-pan: the same power on both sides together, moving from side to side */
    ch = one(MD_FX_AUTOPAN, 1, 0.3f, 0);
    for (i = 0; i < SR * 2; i++) L[i] = R[i] = X[i] = 0.5f;
    run(&ch, SR * 2);
    ok = 1; for (i = 0; i < SR * 2; i++) if (fabsf(L[i] * L[i] + R[i] * R[i] - 0.5f) > 0.02f) ok = 0;
    CHECK(ok && fabsf(L[20000] - R[20000]) > 0.5f, "Auto-pan: equal power (L%s+R%s constant), left %.2f right %.2f mid-swing", "\xc2\xb2", "\xc2\xb2", L[20000], R[20000]);

    /* Vibrato: a 1 kHz sine keeps its pitch on average but wavers (the gaps between crossings change) */
    ch = one(MD_FX_VIBRATO, 1, 0.9f, 0); sine(1000, 0.5f, SR * 2); run(&ch, SR * 2);
    {
        int c = crossings(L, SR / 2, SR / 2 + SR), lo = 1 << 30, hi = 0, last = -1;
        for (i = SR / 2 + 1; i < SR + SR / 2; i++) if ((L[i - 1] < 0) != (L[i] < 0)) { if (last >= 0) { int g = i - last; if (g < lo) lo = g; if (g > hi) hi = g; } last = i; }
        CHECK(abs(c - 2000) < 30 && hi - lo >= 2, "Vibrato: %d crossings a second (2000 without), the half-cycles from %d to %d samples", c, lo, hi);
    }

    /* Ring mod at 248 Hz on 1 kHz: the sum and difference (1248 and 752 Hz), the 1 kHz gone */
    ch = one(MD_FX_RING, 1, 0.5f, 0); sine(1000, 0.5f, SR); run(&ch, SR);
    {
        double f = 30.0 * pow(2, 0.5 * 6.1), lo = tone(L, 0, SR, 1000 - f), hi = tone(L, 0, SR, 1000 + f), mid = tone(L, 0, SR, 1000);
        CHECK(lo > 0.2 && hi > 0.2 && mid < 0.01, "Ring mod: %.0f and %.0f Hz at %.2f and %.2f, 1 kHz at %.3f", 1000 - f, 1000 + f, lo, hi, mid);
    }

    /* Widener: a mono sound comes out different on each side, with the mono sum exactly as it was */
    ch = one(MD_FX_WIDEN, 1, 0.5f, 0); { unsigned r = 7; for (i = 0; i < SR; i++) { r = r * 1103515245u + 12345u; L[i] = R[i] = X[i] = ((r >> 9) / 4194304.0f - 1.0f) * 0.3f; } }
    run(&ch, SR);
    ok = 1; for (i = 0; i < SR; i++) if (fabsf((L[i] + R[i]) * 0.5f - X[i]) > 1e-5f) ok = 0;
    { float sd[N]; for (i = 0; i < SR; i++) sd[i] = L[i] - R[i]; a = rms(sd, 0, SR); }
    CHECK(ok && a > 0.05, "Widener: side %.3f from a mono sound, the mono sum unchanged", a);

    /* Compressor: 25 dB between a loud and a quiet note in, much less out */
    ch = one(MD_FX_COMP, 1, 0.5f, 0.5f); sine(200, 0.9f, SR); run(&ch, SR); a = rms(L, SR / 2, SR);
    sine(200, 0.05f, SR); run(&ch, SR); b = rms(L, SR / 2, SR);
    CHECK(db(a / b) < 15, "Compressor: 25.1 dB apart in, %.1f dB apart out", db(a / b));

    /* Gate: a loud half second passes; the quiet hiss after it (-70 dB) is cut by at least 40 dB */
    ch = one(MD_FX_GATE, 0.5f, 0.1f, 1);
    { unsigned r = 3; for (i = 0; i < SR * 2; i++) { r = r * 1103515245u + 12345u; L[i] = R[i] = X[i] = (i < SR / 2 ? 0.5f * sinf(2 * 3.14159265f * 300 * i / SR) : ((r >> 9) / 4194304.0f - 1.0f) * 0.0003f); } }
    run(&ch, SR * 2);
    a = rms(L, SR / 4, SR / 2) / rms(X, SR / 4, SR / 2); b = rms(L, SR, SR * 2) / rms(X, SR, SR * 2);
    CHECK(fabs(db(a)) < 1 && db(b) < -40, "Gate: the note %+.1f dB, the hiss after it %+.1f dB", db(a), db(b));

    /* Limiter: a full-scale sine pushed 9 dB never passes 0.89 */
    ch = one(MD_FX_LIMIT, 0.5f, 0.3f, 0); sine(150, 1, SR); run(&ch, SR);
    CHECK(peak(L, 0, SR) <= 0.8905f && peak(L, 0, SR) > 0.85f, "Limiter: +9 dB into it, the peak %.4f (ceiling 0.89)", peak(L, 0, SR));

    /* EQ: the middle at +12 dB, centred on 1 kHz: 1 kHz up 12 dB, 100 Hz about as it was */
    ch = one(MD_FX_EQ, 1, (float)(log2(5.0) / 4.64), 0.5f); sine(1000, 0.1f, SR); run(&ch, SR); a = rms(L, SR / 2, SR) / rms(X, SR / 2, SR);
    sine(100, 0.1f, SR); run(&ch, SR); b = rms(L, SR / 2, SR) / rms(X, SR / 2, SR);
    CHECK(fabs(db(a) - 12) < 0.5 && fabs(db(b)) < 1, "EQ: 1 kHz %+.1f dB, 100 Hz %+.1f dB", db(a), db(b));

    /* Echo, 1/4 at 120 bpm: the click again exactly 16000 samples later at the Amount, then once more at Amount x Feedback */
    ch = one(MD_FX_ECHO, 0.5f, 0.6f, 0.5f); impulse(N, 100); run(&ch, N);
    CHECK(fabsf(L[16100] - 0.5f) < 1e-4f && fabsf(L[32100] - 0.5f * 0.45f) < 1e-4f && fabsf(L[16099]) < 1e-6f,
          "Echo, 1/4 at 120 bpm: %.3f at 16000 samples, %.3f at 32000", L[16100], L[32100]);
    ch = one(MD_FX_PINGPONG, 1, 0.6f, 0.5f); impulse(N, 100); run(&ch, N);
    CHECK(fabsf(L[16100] - 1) < 1e-4f && fabsf(R[16100]) < 1e-6f && fabsf(R[32100] - 0.45f) < 1e-4f && fabsf(L[32100]) < 1e-6f,
          "Ping-pong echo: left at one beat (%.2f), right at two (%.2f)", L[16100], R[32100]);
    ch = one(MD_FX_TAPE, 1, 0.6f, 0); impulse(N, 100); run(&ch, N);
    k = argmax(L, 1000, N) - 100;
    CHECK(abs(k - 16000) < 160 && peak(L, 1000, N) > 0.3f, "Tape echo: the click back after %d samples (16000, wavering)", k);

    /* the shared reverbs: a tail after a click, the hall's longer than the room's; the spring's own */
    {
        double room, hall, plate, sp;
        ch = one(MD_FX_ROOM, 1, 0.7f, 0); impulse(N, 100); run(&ch, N); room = rms(L, SR, SR * 2);
        CHECK(rms(L, 2000, 8000) > 0.001, "Room reverb: a tail after a click (%.1f dB over 60-250 ms)", db(rms(L, 2000, 8000)));
        ch = one(MD_FX_HALL, 1, 0.7f, 0); impulse(N, 100); run(&ch, N); hall = rms(L, SR, SR * 2);
        ch = one(MD_FX_PLATE, 1, 0.7f, 0); impulse(N, 100); run(&ch, N); plate = rms(L, SR, SR * 2);
        CHECK(hall > room * 10 && hall > plate, "Hall reverb rings longest: 1-2 s after, hall %.1f, plate %.1f, room %.1f dB", db(hall), db(plate), db(room));
        ch = one(MD_FX_ROOM, 1, 0.7f, 1); impulse(N, 100); run(&ch, N);
        k = 0; for (i = 101; i < N; i++) if (fabsf(L[i]) > 1e-6f) { k = i - 100; break; }
        CHECK(k >= 0.08 * SR, "Room reverb's pre-delay at 80 ms: the first sound after %.1f ms", k * 1000.0 / SR);
        ch = one(MD_FX_SPRING, 1, 0.6f, 0.5f); impulse(N, 100); run(&ch, N); sp = rms(L, 2000, SR);
        k = 0; for (i = 101; i < N; i++) if (fabsf(L[i]) > 1e-6f) { k = i - 100; break; }
        CHECK(sp > 0.001 && abs(k - (int)(0.037 * SR)) < 4, "Spring reverb: its first bounce at %.1f ms, then a tail", k * 1000.0 / SR);
    }

    /* Rotary speaker: a steady note comes out swirling (its level on one side moving by more than 20%) */
    ch = one(MD_FX_ROTARY, 1, 1, 0); sine(2000, 0.5f, SR * 2); run(&ch, SR * 2);
    { double mn = 9, mx = 0; for (i = SR; i < 2 * SR; i += 400) { double v = rms(L, i, i + 400); if (v < mn) mn = v; if (v > mx) mx = v; } CHECK(mx > mn * 1.2, "Rotary speaker, fast: the left side from %.2f to %.2f", mn, mx); }

    /* Stutter, a 1/16 slice every beat: after the slice, the beat repeats its first 4000 samples */
    ch = one(MD_FX_STUTTER, 1, 1.0f / 3, 2.0f / 3);
    for (i = 0; i < N; i++) L[i] = R[i] = X[i] = (float)((i % 997) / 997.0);
    run(&ch, N);
    CHECK(fabsf(L[16000 + 4000 + 500] - X[16000 + 500]) < 1e-5f && fabsf(L[16000 + 8000 + 900] - X[16000 + 900]) < 1e-5f && L[16000 + 100] == X[16000 + 100],
          "Stutter, 1/16 every beat: the beat's first slice again at 4000 and 8000 samples in");

    /* Tape stop over the bar's last beat: the tape slows (far fewer crossings in that beat's second half) */
    ch = one(MD_FX_TAPESTOP, 1, 1.0f / 3, 0); sine(500, 0.5f, N); run(&ch, N);
    a = crossings(L, 48000 + 8000, 64000 - 3000); b = crossings(X, 48000 + 8000, 64000 - 3000);
    CHECK(a < b * 0.5 && crossings(L, 64000 + 100, 64000 + 4000) > 0.9 * crossings(X, 64000 + 100, 64000 + 4000),
          "Tape stop, 1 beat: %d crossings where the tape has %d as it stops, back to speed on the bar", (int)a, (int)b);

    /* Reverse swell, 1 beat: a click near a beat's start is heard backwards in the next beat, near its end */
    ch = one(MD_FX_REVERSE, 1, 0.5f, 0); impulse(N, 100); run(&ch, N);
    k = argmax(L, 16000, 32000);
    CHECK(abs(k - (32000 - 101)) <= 1, "Reverse swell: the click at sample 100 comes back at %d (%d)", k, 32000 - 101);

    /* Sidechain pump following the beat: down on the beat, back up by the end of it */
    ch = one(MD_FX_PUMP, 1, 0.1f, 1);
    for (i = 0; i < N; i++) L[i] = R[i] = X[i] = 0.5f;
    run(&ch, N);
    CHECK(L[16000 + 200] < 0.1f && L[32000 - 100] > 0.45f, "Sidechain pump, the beat: %.2f just after the beat, %.2f before the next", L[16200], L[31900]);
    {   /* following kicks (planned at 0.3 s and 1.3 s) */
        if (E) md_destroy(E);
        E = md_create(SR, 8, 1); md_fx_reserve(E); md_fx_clock(E, 0, 120);
        md_kick(E, 0.3, 1); md_kick(E, 0.8, 1);
        ch = one(MD_FX_PUMP, 1, 0.1f, 0);
        for (i = 0; i < N; i++) L[i] = R[i] = 0.5f;
        md_fx_test(E, &ch, L, R, SR * 2);
        CHECK(L[(int)(0.3 * SR) + 200] < 0.1f && L[(int)(0.8 * SR) + 200] < 0.1f && L[(int)(0.8 * SR) - 10] > 0.45f && L[(int)(0.5 * SR) + 200] >= L[(int)(0.5 * SR) - 10],
              "Sidechain pump, the kick: down at each kick (%.2f, %.2f), not on the beat between them (still rising: %.2f)",
              L[(int)(0.3 * SR) + 200], L[(int)(0.8 * SR) + 200], L[(int)(0.5 * SR) + 200]);
    }

    /* Pitch shift and harmony work on the notes: the sound passes straight through */
    ch = one(MD_FX_PITCH, 1, 1, 1); sine(300, 0.5f, SR); run(&ch, SR);
    ok = !memcmp(L, X, sizeof(float) * SR);
    ch = one(MD_FX_HARMONY, 1, 1, 1); sine(300, 0.5f, SR); run(&ch, SR);
    CHECK(ok && !memcmp(L, X, sizeof(float) * SR), "Pitch shift and harmoniser leave the sound itself alone (they move notes)");

    /* a chain of four in a row, and the catalogue */
    md_fx_chain_init(&ch); ch.n = 4;
    md_fx_preset(MD_FX_DRIVE, 1, &ch.slot[0]); md_fx_preset(MD_FX_CHORUS, 1, &ch.slot[1]); md_fx_preset(MD_FX_PHASER, 1, &ch.slot[2]); md_fx_preset(MD_FX_ECHO, 1, &ch.slot[3]);
    sine(220, 0.4f, N); run(&ch, N);
    ok = 1; for (i = 0; i < N; i++) if (!(fabsf(L[i]) < 4) || !(fabsf(R[i]) < 4)) ok = 0;
    CHECK(ok && rms(L, SR, N) > 0.05, "Four in a row (drive, chorus, phaser, echo): a steady sound, nothing runs away");
    ok = 1;
    for (i = 1; i < MD_FX_COUNT; i++) {
        char t[64];
        if (md_fx_from_key(md_fx_key(i)) != i || !md_fx_param_name(i, 0)) ok = 0;
        for (k = 0; k < 3; k++) if (md_fx_param_name(i, k)) { md_fx_param_text(i, k, 0.5f, t, sizeof t); if (!t[0]) ok = 0; }
    }
    CHECK(ok && md_fx_from_key("nonsense") < 0, "The catalogue: %d effects, each with its name, its settings' names and their words", MD_FX_COUNT - 1);
}

/* ---------------------------------------------------------------- the song's side */

static MdSong *S;
static MdPlayer *P;
static MdEngine *PE;
static float SB[2 * SR * 4];

static void song_open(const char *text, size_t len, int reserve)
{
    char err[200];
    if (P) md_player_free(P);
    if (PE) md_destroy(PE);
    if (S) md_song_free(S);
    S = md_song_load(text, len, err, sizeof err);
    PE = md_create(SR, 64, 5);
    if (reserve) md_fx_reserve(PE);
    P = S ? md_player_new(PE, S, 9) : NULL;
}
/* a catch alone, as Compose plays it: seconds of it into SB (left, right) */
static int listen(int ci, double secs)
{
    int n = (int)(secs * SR), done = 0;
    MdSettings st;
    md_song_settings(S, &st);
    md_set_settings(PE, &st);
    md_player_listen(P, ci);
    while (done < n) {
        int m = n - done < 512 ? n - done : 512;
        md_player_run(P, md_time(PE) + 0.25);
        md_render(PE, SB + 2 * done, m);
        done += m;
    }
    md_player_listen(P, -1);
    return n;
}
static double sb_rms(int n) { double s = 0; int i; for (i = 0; i < 2 * n; i++) s += (double)SB[i] * SB[i]; return sqrt(s / (2 * n)); }
static int sb_cross(int n) { int i, c = 0; for (i = 1; i < n; i++) if ((SB[2 * i - 2] < 0) != (SB[2 * i] < 0)) c++; return c; }

static void song_checks(const char *path, const char *out_path)
{
    size_t len, sl;
    char *text = read_file(path, &len), *saved, err[200];
    MdCatchInfo ci;
    MdFxChain ch, back;
    int lane = -1, c0 = 0, k, n, i;
    double dry, wet;
    float *dryb;
    if (!text) { CHECK(0, "the backup %s opens", path); return; }
    song_open(text, len, 1);
    if (!S || !P) { CHECK(0, "the backup loads"); free(text); return; }
    for (c0 = 0; c0 < md_song_catches(S) && lane < 0; c0++)
        if (md_song_catch(S, c0, &ci)) for (k = 1; k < 8 && lane < 0; k++) if ((ci.layers >> k & 1) && (ci.keep >> k & 1) && k != MD_LAY_DRUMS) lane = k;
    c0--;
    CHECK(lane >= 0, "a catch with a kept part of notes to try: catch %d, %s", c0, lane >= 0 ? md_layer_name((MdLayer)lane) : "none");
    if (lane < 0) { free(text); return; }
    for (k = 0; k < 8; k++) if (k != lane && md_song_catch(S, c0, &ci) && (ci.keep >> k & 1)) md_song_set_keep(S, c0, k, 0);   /* the part alone */

    n = listen(c0, 2.0); dry = sb_rms(n);
    dryb = (float *)malloc(sizeof(float) * 2 * n); memcpy(dryb, SB, sizeof(float) * 2 * n);
    {   /* the pitch shifter, an octave up: the notes are an octave higher (about twice the crossings) */
        int cd = sb_cross(n), cw;
        md_fx_chain_init(&ch); ch.n = 1; ch.slot[0].type = MD_FX_PITCH; ch.slot[0].p[0] = 0.5f; ch.slot[0].p[1] = 0.75f; ch.slot[0].p[2] = 0.5f;
        md_song_set_catch_fx(S, c0, lane, &ch);
        listen(c0, 2.0); cw = sb_cross(n);
        CHECK(cw > cd * 1.5 && cw < cd * 2.6, "Pitch shift, +1 octave on the %s: %d zero crossings in 2 s, %d without", md_layer_name((MdLayer)lane), cw, cd);
    }
    {   /* the harmoniser at full level adds a note to each: louder; at level 0 exactly as dry */
        md_fx_chain_init(&ch); ch.n = 1; ch.slot[0].type = MD_FX_HARMONY; ch.slot[0].p[0] = 1.0f / 6; ch.slot[0].p[1] = 1; ch.slot[0].p[2] = 0;
        md_song_set_catch_fx(S, c0, lane, &ch);
        listen(c0, 2.0); wet = sb_rms(n);
        CHECK(db(wet / dry) > 1.5, "Harmoniser, a 5th up in the song's key: %+.1f dB with the extra notes", db(wet / dry));
    }
    {   /* a chorus and an echo on the part, saved and loaded back */
        md_fx_chain_init(&ch); ch.n = 2; ch.level = 0.8f;
        md_fx_preset(MD_FX_CHORUS, 1, &ch.slot[0]); md_fx_preset(MD_FX_PINGPONG, 2, &ch.slot[1]);
        md_song_set_catch_fx(S, c0, lane, &ch);
        listen(c0, 2.0);
        wet = 0; for (i = 0; i < 2 * n; i++) wet += fabs(SB[i] - dryb[i]);
        CHECK(wet / (2 * n) > 1e-3, "A chorus and a ping-pong echo on the part: heard (it differs from dry by %.4f a sample)", wet / (2 * n));
        md_song_catch_fx(S, c0, lane, &back);
        CHECK(back.n == 2 && back.slot[1].type == MD_FX_PINGPONG && back.level == 0.8f, "md_song_catch_fx gives the chain back");
    }
    saved = md_song_save(S, text, len, 1, &sl, err, sizeof err);
    CHECK(saved && strstr(saved, "hhFx") && strstr(saved, "pingpong"), "Saved: the chain in the catch's hhFx (%s)", saved ? "ok" : err);
    if (saved && out_path) { FILE *f = fopen(out_path, "wb"); if (f) { fwrite(saved, 1, sl, f); fclose(f); } }
    if (saved) {
        MdFxChain a;
        MdCatchInfo c2;
        song_open(saved, sl, 1);
        md_song_catch_fx(S, c0, lane, &a);
        CHECK(S && a.n == 2 && a.slot[0].type == MD_FX_CHORUS && a.slot[1].type == MD_FX_PINGPONG && fabsf(a.level - 0.8f) < 1e-6f &&
              fabsf(a.slot[0].p[1] - ch.slot[0].p[1]) < 0.001f && fabsf(a.slot[1].p[2] - ch.slot[1].p[2]) < 0.001f, "Loaded back: the same chain, settings to a thousandth");
        CHECK(md_song_catch(S, c0, &c2) && md_song_catch_fx(S, c0, MD_LAY_DRUMS, &a) == 0, "  and parts that had none still have none");
        {   /* a pad's copy carries it (put on a pad, then its own edited copy, as Lite does) */
            MdNote notes[1024];
            MdCatchShape sh;
            int nn = md_song_catch_notes(S, c0, notes, 1024, &sh), pad = md_song_put_on_pad(S, c0), nc = -1;
            if (pad >= 0) nc = md_song_pad_overwrite(S, P, pad, c0, notes, nn, sh.loop_start, sh.loop_len);
            CHECK(nc >= 0 && md_song_catch_fx(S, nc, lane, &a) && a.n == 2 && a.slot[1].type == MD_FX_PINGPONG, "A pad's copy of the catch carries its chain (pad %d, catch %d)", pad + 1, nc);
            if (nc >= 0) {   /* changed on the pad: the shelf's catch keeps its own */
                a.n = 1; md_song_set_catch_fx(S, nc, lane, &a);
                md_song_catch_fx(S, c0, lane, &back);
                CHECK(back.n == 2, "  and changing the pad's chain leaves the catch's alone");
            }
        }
        {   /* the full app and the phone: an engine without md_fx_reserve plays it exactly as the catch without effects */
            char *plain;
            size_t pl;
            song_open(saved, sl, 0);
            listen(c0, 2.0);
            memcpy(dryb, SB, sizeof(float) * 2 * n);
            /* the same save with the effects taken out */
            md_song_set_catch_fx(S, c0, lane, NULL);
            plain = md_song_save(S, saved, sl, 1, &pl, err, sizeof err);
            CHECK(plain && !strstr(plain, "hhFx"), "Taking every effect away takes hhFx out of the save");
            if (plain) {
                song_open(plain, pl, 0);
                listen(c0, 2.0);
                CHECK(!memcmp(SB, dryb, sizeof(float) * 2 * n), "Where effects aren't reserved (the full app, as the phone), a save with them plays exactly as without");
                free(plain);
            }
        }
        free(saved);
    }
    {   /* the slot limit: four slots on a part, a limit of 2: two work, the rest are counted as skipped */
        MdStats st;
        song_open(text, len, 1);
        for (k = 0; k < 8; k++) if (k != lane && md_song_catch(S, c0, &ci) && (ci.keep >> k & 1)) md_song_set_keep(S, c0, k, 0);
        md_fx_chain_init(&ch); ch.n = 4;
        for (k = 0; k < 4; k++) md_fx_preset(MD_FX_CHORUS + k, 1, &ch.slot[k]);
        md_song_set_catch_fx(S, c0, lane, &ch);
        md_fx_limit(PE, 2);
        listen(c0, 1.0);
        md_stats(PE, &st);
        CHECK(st.fx_skipped > 0 && st.fx_live <= 2, "The slot limit at 2 with 4 on the part: %d working, %u slot-blocks passed through", st.fx_live, (unsigned)st.fx_skipped);
    }
    free(dryb);
    free(text);
}

static double cpu_now(void) { return (double)clock() / CLOCKS_PER_SEC; }

/* the song, second by second: the busiest second's share of real time (and the average) */
static double song_busiest(const char *text, size_t len, int slots, double *avg, int *live)
{
    static float buf[2 * SR];
    double worst = 0, sum = 0;
    int sec, k, c, lane;
    MdSettings st;
    MdStats ms;
    song_open(text, len, 1);
    if (!S || !P) return -1;
    if (slots > 0) {   /* every part of every catch: chorus, phaser, ping-pong echo, hall; at most `slots` working */
        MdFxChain ch;
        md_fx_chain_init(&ch); ch.n = 4;
        md_fx_preset(MD_FX_CHORUS, 1, &ch.slot[0]); md_fx_preset(MD_FX_PHASER, 1, &ch.slot[1]);
        md_fx_preset(MD_FX_PINGPONG, 1, &ch.slot[2]); md_fx_preset(MD_FX_HALL, 1, &ch.slot[3]);
        for (c = 0; c < md_song_catches(S); c++) for (lane = 0; lane < 8; lane++) md_song_set_catch_fx(S, c, lane, &ch);
        md_fx_limit(PE, slots);
    }
    md_song_settings(S, &st); md_set_settings(PE, &st); md_set_output(PE, 1, 0);
    md_player_song(P, 0);
    *live = 0;
    for (sec = 0; sec < 150; sec++) {
        double t0 = cpu_now(), dt;
        for (k = 0; k < SR; k += 2048) {
            int m = SR - k < 2048 ? SR - k : 2048;
            md_player_run(P, md_time(PE) + 0.25);
            md_render(PE, buf, m);
            md_stats(PE, &ms);
            if (ms.fx_live > *live) *live = ms.fx_live;
        }
        dt = cpu_now() - t0;
        sum += dt;
        if (dt > worst) worst = dt;
        { MdPlayerState ps; md_player_state(P, &ps); if (!ps.song_on && sec > 2) { sec++; break; } }
    }
    *avg = sum / sec * 100;
    return worst * 100;
}

static int timing(const char *path, int slots)
{
    size_t len;
    char *text = read_file(path, &len);
    double base, avg0, with, avg1, total = 0;
    int t, n = 0, live0, live1;
    printf("One slot of each effect (Classic), share of real time at 32 kHz, stereo:\n");
    for (t = 1; t < MD_FX_COUNT; t++) {
        MdFxChain ch;
        double t0, dt;
        int k;
        if (md_fx_on_notes(t)) { printf("  %-16s  0.0%%  (on the notes)\n", md_fx_name(t)); continue; }
        md_fx_chain_init(&ch); ch.n = 1; md_fx_preset(t, 1, &ch.slot[0]);
        if (E) md_destroy(E);
        E = md_create(SR, 8, 1); md_fx_reserve(E); md_fx_clock(E, 0, 120);
        t0 = cpu_now();
        for (k = 0; k < 10; k++) { sine(220, 0.3f, SR); md_fx_test(E, &ch, L, R, SR); }
        dt = (cpu_now() - t0) / 10 * 100;
        printf("  %-16s %5.2f%%\n", md_fx_name(t), dt);
        total += dt; n++;
    }
    printf("  average %.2f%%\n", total / n);
    if (!text) return 1;
    base = song_busiest(text, len, 0, &avg0, &live0);
    with = song_busiest(text, len, slots, &avg1, &live1);
    printf("The song, busiest second: %.1f%% without effects (average %.1f%%); %.1f%% with %d slots working (average %.1f%%)\n",
           base, avg0, with, live1, avg1);
    free(text);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "-time")) return timing(argv[2], argc > 3 ? atoi(argv[3]) : 8);
    silence_checks();
    effect_checks();
    pronounced_checks();
    if (argc > 1) song_checks(argv[1], argc > 2 ? argv[2] : NULL);
    if (E) md_destroy(E);
    if (P) md_player_free(P);
    if (PE) md_destroy(PE);
    if (S) md_song_free(S);
    printf("%d of %d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
