#pragma once
// SpaceMaid DSP core — original design, header-only, JUCE-independent so the
// measurement harness (tools/render_harness.cpp) can include it directly.
//
// Architecture (see docs/PAPER.md for the full rationale and citations):
//   * 8-line feedback delay network with a normalised Hadamard feedback
//     matrix (Stautner & Puckette 1982; lossless-matrix treatment after
//     Schlecht & Habets), per-line RT60 gains g = 10^(-3*tau/RT60) and
//     per-line damping filters for frequency-dependent decay
//     (Jot & Chaigne 1991). Input diffusion allpasses and tapped early
//     reflections follow Schroeder's comb/allpass tradition (1961/62).
//   * Plate mode: figure-eight tank after Dattorro (1997), "Effect Design
//     Part 1: Reverberator and Other Filters", JAES 45(9). Delay lengths
//     are the published 29.761 kHz values scaled to the host rate.
//   * Spring mode: dispersive allpass chains inside two detuned feedback
//     loops, modelling the frequency-dependent propagation (chirp) of a
//     spring tank.
//   * Shimmer: granular octave-up pitch shift injected into the FDN
//     feedback. Freeze: RT60 -> infinity with a soft limiter in the loop.
//     Gated: input-triggered gate envelope on the wet tail.
//   * Wet chain: ADAA tanh drive, wet-only modulation FX (pitch vibrato /
//     chorus / flanger / phaser, pre or post), 3-band wet EQ, HP/LP
//     (pre or post), M/S width, mono-below crossover, ducking from the dry
//     envelope. Dry path is never processed except by the in/out gains.
//
// Real-time rules (same discipline as GlueMaid): after prepare() the audio
// path never allocates, locks or waits. Every parameter is smoothed per
// sample (time-based, so renders are block-size invariant), mode switches
// crossfade between two engine voices, and the reported latency is 0
// samples: there is no oversampling or lookahead anywhere. Pre-delay and
// diffusion build-up are features of the wet path, not latency.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace spacemaid
{

inline float clampf (float x, float lo, float hi) noexcept
{
    return std::min (hi, std::max (lo, x));
}
inline float dbToLin (float db) noexcept { return std::pow (10.0f, db * (1.0f / 20.0f)); }
inline float flushDenormal (float x) noexcept { return std::fabs (x) < 1.0e-18f ? 0.0f : x; }
// NaN/inf guard for feedback state and the output: a single non-finite
// sample (host glitch, upstream plugin) must not poison a recirculating
// tank forever, above all a frozen tail that by design never decays.
// Finite samples pass through unchanged.
inline float sanitizeFinite (float x) noexcept
{
    // Poison guard: non-finite -> 0, and finite-but-absurd magnitudes
    // clamp to +-16 (+24 dBFS, far above any real programme, so the
    // dry path stays exact for real signals). Heavy pass 2026-12-23:
    // a 1e20 burst passed the dry path at 7.6e19 peak.
    return std::isfinite (x) ? clampf (x, -16.0f, 16.0f) : 0.0f;
}
// Cheap rational soft clip used as the safety limiter inside feedback loops.
inline float softClip (float x) noexcept { return x / (1.0f + std::fabs (x)); }

//==============================================================================
// Parameter snapshot. Field names mirror the APVTS ids in PluginProcessor.
struct Params
{
    int   mode = 0;            // 0 Space 1 Hall Long 2 Spring 3 Room 4 Chamber
                               // 5 Plate 6 Cathedral 7 Ambience 8 Gated
                               // 9 Shimmer 10 Freeze
    float dryWet = 0.35f;      // 0..1
    float decay = 2.8f;        // RT60 seconds, 0.1..30
    float size = 0.5f;         // 0..1
    float predelayMs = 20.0f;  // 0..250
    float damping = 0.0f;      // -1 (darkens HF) .. +1 (thins LF)
    float diffusion = 0.7f;    // 0..1
    float earlyLate = 0.35f;   // 0..1
    int   fxType = 0;          // 0 Off 1 Pitch 2 Chorus 3 Flanger 4 Phaser
    float fxDepth = 0.5f;      // 0..1
    float fxRate = 0.5f;       // Hz, 0.05..8
    bool  fxPost = true;       // false = FX before the reverb, true = after
    float drive = 0.0f;        // 0..1, distortion on the wet input
    float eqLow = 0.0f, eqMid = 0.0f, eqHigh = 0.0f;   // dB, -12..+12
    float hpFreq = 80.0f;      // 20..1000
    float lpFreq = 16000.0f;   // 1000..20000
    bool  filterPost = true;   // false = HP/LP before the reverb
    float width = 1.0f;        // 0..1 (M/S side gain)
    float duck = 0.3f;         // 0..1
    float monoBelow = 120.0f;  // Hz, 0..400 (0 = off)
    float inGainDb = 0.0f, outGainDb = 0.0f;           // -24..+24
    int   cardRole = 0;        // sonic role of the face card:
                               // 0 Nekral Catalyst (dark, driven)
                               // 1 Clean Chaos (clean diffusion)
                               // 2 All-State Leylines (wide network)
    bool  cardFlip = false;    // analog side of the face card
    // Feature toggles (Gary, 2026-12-22). Defaults preserve the
    // approved sound exactly: ducking, mono-below and early
    // reflections on; every new mechanism off until switched on.
    bool  harmonicScale = false; // harmonics auto scaler on the wet tail
    bool  duckOn = true;         // ducking enable (Duck dial sets amount)
    bool  freezeHold = false;    // hold the tail (Freeze engine, any mode)
    bool  monoBelowOn = true;    // mono-below enable (dial sets frequency)
    bool  widthLock = false;     // lock wet width at unity, dial/card aside
    bool  modulationDefeat = false; // defeat wet FX depth + tank drift
    bool  earlyReflections = true;  // early-reflection field enable
    bool  tailOnly = false;      // audition the tail only (dry muted)
    // Auto Band spacing (Gary, 2026-12-23): "auto band filter
    // resonator meter to toggle thats default on so when
    // everything is on it spaces it out enough to not topple
    // clash". Default ON. Eight log bands meter the wet tail;
    // bands crowding above the field median are cut gently
    // (dynamic peaking, max 7 dB) in proportion to how hot the
    // whole wet field is, so normal playing is untouched and a
    // stacked-everything tail is spaced instead of toppling
    // into the ceiling. Toggle off ramps every cut to zero.
    bool  autoBandSpace = true;
    float roleTrimDb = 0.0f;   // internal: card-role wet level match
    // FX rack (Gary, 2026-12-22: "missing a whole fx rack"). Eight
    // wet-only modules that stack in series, replacing the old
    // one-at-a-time limit. Signal order is Pitch, Chorus, Flanger,
    // Phaser, Echo (ping-pong), Tremolo, Crush, and Ring -- the
    // exact approved Auto-protected signal order. Gary ordered
    // the Crush control at the end of the rack with one big knob;
    // that presentation change must not move the DSP point,
    // because Crush after Ring measurably broke the approved
    // sweep. Internal indices stay 6 = Crush, 7 = Ring so saved
    // sessions, presets and automation keep their meaning.
    // Crush is a one-knob
    // module now (Gary: "take off the second knob so its just the
    // amount as one big knob"): Amount alone drives the original
    // blend + bit-depth equations and the internal Hold follows
    // the exact approved Auto-protected setup -- rate 0.40 through
    // Amount 0.70, then linearly to rate 0.80 at Amount 1.00 --
    // so rackRate[6] is inert and no second knob can mis-set it.
    // Every module defaults OFF, so the approved sound is
    // bit-identical until a module is switched on. rackRate is
    // normalised 0..1 and maps per module (LFO Hz / echo time /
    // ring carrier).
    static constexpr int rackModules = 8;
    bool  rackOn[rackModules] = {};
    float rackAmt[rackModules] = { 0.5f, 0.5f, 0.5f, 0.5f,
                                   0.35f, 0.5f, 0.5f, 0.35f };
    float rackRate[rackModules] = { 0.35f, 0.30f, 0.25f, 0.30f,
                                    0.45f, 0.35f, 0.40f, 0.45f };
    bool  rackPost = true; // false = rack feeds the reverb, true = after
    // Synth Rack (Gary, 2026-12-23): the next rack, eight wet-only
    // synth-flavoured modules in series -- 0 Fold (wavefolder),
    // 1 Drive (tanh), 2 PWM (square-LFO pulse tremolo), 3 Detune
    // (chorus), 4 Ring (carrier), 5 Gate (trance gate), 6 Sweep
    // (LFO lowpass), 7 Octave (additive band-limited octave-up layer).
    // Always post-reverb (after the FX rack, before the wet EQ, so
    // the EQ/filters can tame synth harmonics); there is no pre
    // placement switch. Every module defaults OFF, so the approved
    // sound is bit-identical until a module is switched on.
    // synthRate is normalised 0..1 and maps per module (bias/tremolo/
    // chorus/gate/sweep LFO Hz, drive tone, ring carrier, octave brightness).
    static constexpr int synthModules = 8;
    bool  synthOn[synthModules] = {};
    float synthAmt[synthModules] = { 0.5f, 0.5f, 0.5f, 0.5f,
                                     0.35f, 0.5f, 0.5f, 0.5f };
    float synthRate[synthModules] = { 0.30f, 0.55f, 0.35f, 0.30f,
                                      0.45f, 0.40f, 0.30f, 0.45f };
};

// Editor visual feed. Computed cheaply on the audio thread into a snapshot
// the processor publishes through a triple buffer (see LockFree.h). Bands
// are a one-pole filterbank energy estimate of the wet signal, log-spaced
// 40 Hz..16 kHz — an honest level display, not a measurement FFT.
struct VisualState
{
    float dryLevel = 0.0f, wetLevel = 0.0f, tailEnergy = 0.0f;
    float bands[24] = {};
    // Auto Band meter: per-band crowd level (0..1, band energy
    // against the field) and the spacing cut actually applied
    // (dB, positive = cut), plus overall spacing amount 0..1.
    float bandCrowd[8] = {};
    float bandCutDb[8] = {};
    float spaceAmount = 0.0f;
    std::uint64_t seq = 0;
};

//==============================================================================
// Per-sample exponential smoother. Time-based (not block-based), which is
// what makes renders block-size invariant.
struct Smooth
{
    // Two cascaded one-poles (critically damped): the step response
    // starts with ZERO slope, so a button press eases in instead of
    // the derivative discontinuity a single exponential makes at the
    // switch sample -- that kink was the click/grossness Gary heard
    // switching buttons on (2026-12-23). Steady state is exact, and
    // the snap makes a settled value bit-identical to its target
    // (amount 0 really is 0, so off stays the approved tail).
    float cur = 0.0f, mid = 0.0f, target = 0.0f, coeff = 0.0f;
    void prepare (double sr, double tauSeconds, float initial) noexcept
    {
        coeff = (float) (1.0 - std::exp (-2.0 / (tauSeconds * sr)));
        cur = mid = target = initial;
    }
    void setTarget (float t) noexcept { target = t; }
    float next() noexcept
    {
        mid += coeff * (target - mid);
        cur += coeff * (mid - cur);
        if (std::fabs (target - cur) < 1.0e-7f
            && std::fabs (target - mid) < 1.0e-7f)
            cur = mid = target;
        return cur;
    }
};

// Circular delay line with linear-interpolated reads. Allocated once in
// prepare(); reads/writes never allocate.
struct DelayLine
{
    std::vector<float> buf;
    int writePos = 0;
    void prepare (int maxSamples)
    {
        buf.assign ((size_t) std::max (16, maxSamples), 0.0f);
        writePos = 0;
    }
    void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); writePos = 0; }
    void copyStateFrom (const DelayLine& o) noexcept
    {
        if (buf.size() == o.buf.size())
            std::copy (o.buf.begin(), o.buf.end(), buf.begin());
        writePos = o.writePos;
    }
    void write (float x) noexcept
    {
        buf[(size_t) writePos] = sanitizeFinite (x);
        if (++writePos >= (int) buf.size()) writePos = 0;
    }
    // Catmull-Rom cubic read, used in feedback loops where linear
    // interpolation's HF loss compounds every recirculation.
    float readCubic (float delaySamples) const noexcept
    {
        const int n = (int) buf.size();
        float d = clampf (delaySamples, 0.0f, (float) (n - 4));
        float pos = (float) writePos - 1.0f - d;
        if (pos < 0.0f) pos += (float) n;
        const int i1 = (int) pos;
        const float frac = pos - (float) i1;
        const int i0 = i1 == 0 ? n - 1 : i1 - 1;
        const int i2 = i1 + 1 >= n ? 0 : i1 + 1;
        const int i3 = i2 + 1 >= n ? 0 : i2 + 1;
        const float y0 = buf[(size_t) i0], y1 = buf[(size_t) i1];
        const float y2 = buf[(size_t) i2], y3 = buf[(size_t) i3];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }
    // Read `delaySamples` behind the most recently written sample.
    float read (float delaySamples) const noexcept
    {
        const int n = (int) buf.size();
        float d = clampf (delaySamples, 0.0f, (float) (n - 2));
        float pos = (float) writePos - 1.0f - d;
        if (pos < 0.0f) pos += (float) n;
        const int i0 = (int) pos;
        const float frac = pos - (float) i0;
        const int i1 = (i0 + 1 >= n) ? 0 : i0 + 1;
        return buf[(size_t) i0] + frac * (buf[(size_t) i1] - buf[(size_t) i0]);
    }
};

// Schroeder allpass section with a fractional delay.
struct Allpass
{
    DelayLine delay;
    float gain = 0.5f;
    void prepare (int maxSamples) { delay.prepare (maxSamples); }
    void clear() noexcept { delay.clear(); }
    void copyStateFrom (const Allpass& o) noexcept
    { delay.copyStateFrom (o.delay); gain = o.gain; }
    float process (float x, float delaySamples) noexcept
    {
        const float d = delay.readCubic (delaySamples - 1.0f);
        const float y = -gain * x + d;
        delay.write (flushDenormal (sanitizeFinite (x + gain * y)));
        return y;
    }
};

struct OnePoleLP
{
    float z = 0.0f, a = 0.0f, aTarget = 0.0f; // a = pole coefficient
    void setFreq (float freq, double sr) noexcept
    {
        aTarget = (float) std::exp (-2.0 * 3.141592653589793 * (double) freq / sr);
        if (a == 0.0f) a = aTarget; // first set snaps, later sets glide
    }
    float process (float x) noexcept
    {
        a += 0.0014f * (aTarget - a); // coefficient glide, no steps
        z = flushDenormal (sanitizeFinite ((1.0f - a) * x + a * z));
        return z;
    }
    void clear() noexcept { z = 0.0f; }
};

// RBJ biquad, coefficients recomputed only when a controlling parameter has
// actually moved (checked per sample against the last applied value, so
// static-parameter renders are bit-identical at any block size).
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    // Coefficient targets: setters write b/a, commit() moves them to
    // the targets, and process() glides the live coefficients there
    // per sample. Stepped coefficients (EQ updates in 0.05 dB steps
    // during a card switch) were a measurable zipper; gliding them
    // is not. First commit after prepare snaps (no startup glide).
    float tb0 = 1, tb1 = 0, tb2 = 0, ta1 = 0, ta2 = 0;
    float coeffSmooth = 0.0014f;
    bool snapNext = true;
    float cb0 = 1, cb1 = 0, cb2 = 0, ca1 = 0, ca2 = 0;
    void commit() noexcept
    {
        tb0 = b0; tb1 = b1; tb2 = b2; ta1 = a1; ta2 = a2;
        if (snapNext)
        {
            snapNext = false;
            cb0 = tb0; cb1 = tb1; cb2 = tb2; ca1 = ta1; ca2 = ta2;
        }
    }
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void clear() noexcept { x1 = x2 = y1 = y2 = 0.0f; }
    float process (float x) noexcept
    {
        cb0 += coeffSmooth * (tb0 - cb0);
        cb1 += coeffSmooth * (tb1 - cb1);
        cb2 += coeffSmooth * (tb2 - cb2);
        ca1 += coeffSmooth * (ta1 - ca1);
        ca2 += coeffSmooth * (ta2 - ca2);
        const float y = cb0 * x + cb1 * x1 + cb2 * x2 - ca1 * y1 - ca2 * y2;
        x2 = sanitizeFinite (x1); x1 = sanitizeFinite (x);
        y2 = y1; y1 = flushDenormal (sanitizeFinite (y));
        return y;
    }
    void setLowpass (float freq, float q, double sr) noexcept
    {
        const double w = 2.0 * 3.141592653589793 * clampf (freq, 10.0f, (float) sr * 0.49f) / sr;
        const double alpha = std::sin (w) / (2.0 * q), cw = std::cos (w);
        const double a0 = 1.0 + alpha;
        b0 = (float) (((1.0 - cw) * 0.5) / a0); b1 = (float) ((1.0 - cw) / a0);
        b2 = b0; a1 = (float) ((-2.0 * cw) / a0); a2 = (float) ((1.0 - alpha) / a0);
        commit();
    }
    void setHighpass (float freq, float q, double sr) noexcept
    {
        const double w = 2.0 * 3.141592653589793 * clampf (freq, 10.0f, (float) sr * 0.49f) / sr;
        const double alpha = std::sin (w) / (2.0 * q), cw = std::cos (w);
        const double a0 = 1.0 + alpha;
        b0 = (float) (((1.0 + cw) * 0.5) / a0); b1 = (float) (-(1.0 + cw) / a0);
        b2 = b0; a1 = (float) ((-2.0 * cw) / a0); a2 = (float) ((1.0 - alpha) / a0);
        commit();
    }
    void setPeaking (float freq, float q, float gainDb, double sr) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.141592653589793 * clampf (freq, 10.0f, (float) sr * 0.49f) / sr;
        const double alpha = std::sin (w) / (2.0 * q), cw = std::cos (w);
        const double a0 = 1.0 + alpha / A;
        b0 = (float) ((1.0 + alpha * A) / a0); b1 = (float) ((-2.0 * cw) / a0);
        b2 = (float) ((1.0 - alpha * A) / a0); a1 = b1; a2 = (float) ((1.0 - alpha / A) / a0);
        commit();
    }
    void setLowShelf (float freq, float gainDb, double sr) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.141592653589793 * clampf (freq, 10.0f, (float) sr * 0.49f) / sr;
        const double cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw * 0.5 * std::sqrt (2.0);
        const double sqA = std::sqrt (A);
        const double a0 = (A + 1.0) + (A - 1.0) * cw + 2.0 * sqA * alpha;
        b0 = (float) (A * ((A + 1.0) - (A - 1.0) * cw + 2.0 * sqA * alpha) / a0);
        b1 = (float) (2.0 * A * ((A - 1.0) - (A + 1.0) * cw) / a0);
        b2 = (float) (A * ((A + 1.0) - (A - 1.0) * cw - 2.0 * sqA * alpha) / a0);
        a1 = (float) (-2.0 * ((A - 1.0) + (A + 1.0) * cw) / a0);
        a2 = (float) (((A + 1.0) + (A - 1.0) * cw - 2.0 * sqA * alpha) / a0);
        commit();
    }
    void setHighShelf (float freq, float gainDb, double sr) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.141592653589793 * clampf (freq, 10.0f, (float) sr * 0.49f) / sr;
        const double cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw * 0.5 * std::sqrt (2.0);
        const double sqA = std::sqrt (A);
        const double a0 = (A + 1.0) - (A - 1.0) * cw + 2.0 * sqA * alpha;
        b0 = (float) (A * ((A + 1.0) + (A - 1.0) * cw + 2.0 * sqA * alpha) / a0);
        b1 = (float) (-2.0 * A * ((A - 1.0) + (A + 1.0) * cw) / a0);
        b2 = (float) (A * ((A + 1.0) + (A - 1.0) * cw - 2.0 * sqA * alpha) / a0);
        a1 = (float) (2.0 * ((A - 1.0) - (A + 1.0) * cw) / a0);
        a2 = (float) (((A + 1.0) - (A - 1.0) * cw - 2.0 * sqA * alpha) / a0);
        commit();
    }
    // Decramped shelf: five magnitude constraints against the analog
    // prototype (own end, quarter/three-quarter point, half gain at fc,
    // geometric-mean pin sqrt(fc*Nyquist), far end at the analog value),
    // solved by damped Gauss-Newton from the RBJ start. This is the same
    // constraint family FreeEQ8 uses; the wet EQ shelves are the only
    // shelves here, so a compact solver is proportionate. Coefficient
    // update time only, never per sample. Falls back to plain RBJ when
    // the solve does not converge or a pole leaves the unit circle.
    static double shelfAnalogDb (bool low, double f, double fc, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double S = 1.0; // matches the RBJ alpha used above
        const double Qa = 1.0 / std::sqrt ((A + 1.0 / A) * (1.0 / S - 1.0) + 2.0);
        const double wc = 2.0 * 3.141592653589793 * fc;
        const double we = low ? wc / std::sqrt (A) : wc * std::sqrt (A);
        const double n2 = low ? 1.0 : A * A;
        const double n1 = A * we / Qa;
        const double n0 = low ? (A * we) * (A * we) : we * we;
        const double w = 2.0 * 3.141592653589793 * f;
        return 20.0 * std::log10 (std::hypot (n0 - n2 * w * w, n1 * w)
                                  / std::hypot (we * we - w * w, (we / Qa) * w));
    }
    static double magDb (const double c[5], double w) noexcept
    {
        const double cw = std::cos (w), sw = std::sin (w);
        const double c2 = std::cos (2.0 * w), s2 = std::sin (2.0 * w);
        const double nr = c[0] + c[1] * cw + c[2] * c2;
        const double ni = -(c[1] * sw + c[2] * s2);
        const double dr = 1.0 + c[3] * cw + c[4] * c2;
        const double di = -(c[3] * sw + c[4] * s2);
        return 20.0 * std::log10 (std::hypot (nr, ni) / std::max (1.0e-12, std::hypot (dr, di)));
    }
    void setDecrampedShelf (bool low, float freq, float gainDb, double sr) noexcept
    {
        const bool wasSnap = snapNext;
        snapNext = false;
        if (low) setLowShelf (freq, gainDb, sr); else setHighShelf (freq, gainDb, sr);
        snapNext = wasSnap;
        if (std::fabs (gainDb) < 0.01f) { commit(); return; }
        const double fc = clampf (freq, 10.0f, (float) sr * 0.45f);
        const double nyq = sr * 0.5;
        const double frac = low ? 0.75 : 0.25;
        // Frequency where the analog shelf sits at frac of full gain.
        double lo = std::log (1.0), hi = std::log (fc);
        for (int i = 0; i < 80; ++i)
        {
            const double mid = 0.5 * (lo + hi);
            const double v = shelfAnalogDb (low, std::exp (mid), fc, gainDb) - frac * gainDb;
            const double vlo = shelfAnalogDb (low, std::exp (lo), fc, gainDb) - frac * gainDb;
            if ((v > 0.0) == (vlo > 0.0)) lo = mid; else hi = mid;
        }
        const double fx = std::exp (0.5 * (lo + hi));
        const double fPin = std::sqrt (fc * nyq);
        const double fPts[5] = { 0.0, fx, fc, fPin, nyq };
        double wPts[5], tgt[5];
        for (int i = 0; i < 5; ++i)
        {
            wPts[i] = 2.0 * 3.141592653589793 * fPts[i] / sr;
            tgt[i] = i == 0 ? (low ? gainDb : 0.0)
                   : i == 1 ? frac * gainDb
                   : i == 2 ? 0.5 * gainDb
                            : shelfAnalogDb (low, fPts[i], fc, gainDb);
        }
        double c[5] = { b0, b1, b2, a1, a2 };
        auto maxResid = [&] (const double cc[5]) {
            double m = 0.0;
            for (int i = 0; i < 5; ++i)
                m = std::max (m, std::fabs (magDb (cc, wPts[i]) - tgt[i]));
            return m;
        };
        double lambda = 1.0e-3;
        for (int iter = 0; iter < 60; ++iter)
        {
            double r[5], J[5][5];
            for (int i = 0; i < 5; ++i) r[i] = magDb (c, wPts[i]) - tgt[i];
            if (maxResid (c) < 1.0e-6) break;
            for (int j = 0; j < 5; ++j)
            {
                double cp[5]; for (int k = 0; k < 5; ++k) cp[k] = c[k];
                const double h = 1.0e-6 * std::max (1.0, std::fabs (c[j]));
                cp[j] += h;
                for (int i = 0; i < 5; ++i) J[i][j] = (magDb (cp, wPts[i]) - tgt[i] - r[i]) / h;
            }
            // Normal equations (J^T J + lambda I) d = -J^T r, 5x5 solve.
            double A[5][6] = {};
            for (int a = 0; a < 5; ++a)
            {
                for (int b = 0; b < 5; ++b)
                {
                    double sum = (a == b) ? lambda : 0.0;
                    for (int i = 0; i < 5; ++i) sum += J[i][a] * J[i][b];
                    A[a][b] = sum;
                }
                double sum = 0.0;
                for (int i = 0; i < 5; ++i) sum += J[i][a] * r[i];
                A[a][5] = -sum;
            }
            for (int col = 0; col < 5; ++col)
            {
                int piv = col;
                for (int row = col + 1; row < 5; ++row)
                    if (std::fabs (A[row][col]) > std::fabs (A[piv][col])) piv = row;
                if (std::fabs (A[piv][col]) < 1.0e-14) { lambda *= 10.0; goto nextIter; }
                for (int k = col; k < 6; ++k) std::swap (A[col][k], A[piv][k]);
                for (int row = col + 1; row < 5; ++row)
                {
                    const double f = A[row][col] / A[col][col];
                    for (int k = col; k < 6; ++k) A[row][k] -= f * A[col][k];
                }
            }
            {
                double d[5] = {};
                for (int row = 4; row >= 0; --row)
                {
                    double sum = A[row][5];
                    for (int k = row + 1; k < 5; ++k) sum -= A[row][k] * d[k];
                    d[row] = sum / A[row][row];
                }
                double trial[5];
                for (int k = 0; k < 5; ++k) trial[k] = c[k] + d[k];
                if (maxResid (trial) < maxResid (c))
                {
                    for (int k = 0; k < 5; ++k) c[k] = trial[k];
                    lambda = std::max (1.0e-9, lambda * 0.3);
                }
                else lambda *= 10.0;
                if (lambda > 1.0e9) break;
            }
            nextIter:;
        }
        // Pole radius of z^2 + a1 z + a2.
        const double disc = c[3] * c[3] - 4.0 * c[4];
        const double pole = disc >= 0.0
            ? std::max (std::fabs (-c[3] + std::sqrt (disc)),
                        std::fabs (-c[3] - std::sqrt (disc))) * 0.5
            : std::sqrt (std::fabs (c[4]));
        bool finite = true;
        for (int k = 0; k < 5; ++k) finite = finite && std::isfinite (c[k]);
        if (finite && pole < 0.999 && maxResid (c) < 0.01)
        {
            b0 = (float) c[0]; b1 = (float) c[1]; b2 = (float) c[2];
            a1 = (float) c[3]; a2 = (float) c[4];
        }
        // Otherwise the RBJ coefficients set at entry remain installed.
        commit();
    }
};

//==============================================================================
// ADAA (antiderivative antialiasing) tanh drive: no oversampling
// filter, so no added latency. Up to Drive 0.5 this is the approved
// first-order ADAA exactly (defaults, including the Nekral card's
// +0.20 drive offset and its analog flip, are sample-identical).
// Above 0.5 a second-order ADAA (Bilbao et al. divided-difference
// form, centred on the previous sample) blends in and the curve
// parameter is bounded (k reaches 7, not 13, at Drive 1.0): maximum
// drive was aliasing at -30.8 dB in the wet tail, and bounding k
// plus the second antiderivative is what pulls that floor down
// without oversampling. ADAA suppresses aliasing, it does not
// eliminate it; docs/MEASUREMENTS.md states the residual honestly.
struct AdaaDrive
{
    float prevX = 0.0f, prev2X = 0.0f;
    void clear() noexcept { prevX = 0.0f; prev2X = 0.0f; }
    static float logCosh (float x) noexcept
    {
        const float ax = std::fabs (x);
        // log(cosh(x)) = |x| - log2 + log1p(exp(-2|x|)), stable for large |x|.
        return ax - 0.6931471805599453f + std::log1p (std::exp (-2.0f * ax));
    }
    // Li2(-exp(-m)) for m >= 0, needed by the second antiderivative.
    // Chebyshev fit on [0,1] (max error ~2e-11 against the dilogarithm),
    // alternating series beyond, where it converges in a few terms.
    static double li2NegExp (double m) noexcept
    {
        if (m > 40.0) return -std::exp (-m);
        if (m <= 1.0)
        {
            static const double c[9] = {
                -9.47474284e-01, 7.23785442e-01, -1.25010984e-01,
                 1.01142265e-02, -4.62789143e-06, -5.77228491e-05,
                -9.67974627e-07, 9.95058139e-07, -7.26580508e-08 };
            double t0 = 1.0, t1 = m, sum = c[0] + c[1] * t1;
            for (int i = 2; i < 9; ++i)
            {
                const double t2 = 2.0 * m * t1 - t0;
                sum += c[i] * t2;
                t0 = t1; t1 = t2;
            }
            return sum;
        }
        const double e = std::exp (-m);
        double term = e, sum = 0.0;
        for (int n = 1; n <= 60; ++n)
        {
            const double add = term / ((double) n * (double) n);
            sum += (n & 1) ? -add : add;
            if (add < 1.0e-14) break;
            term *= e;
        }
        return sum;
    }
    // G(u) = integral of log(cosh(u)) du, G(0) = 0, odd:
    // |u|^2/2 - |u| log2 + Li2(-exp(-2|u|))/2 + pi^2/24, signed.
    static double logCoshIntegral (double u) noexcept
    {
        const double au = std::fabs (u);
        const double g = 0.5 * au * au - au * 0.6931471805599453
                         + 0.5 * li2NegExp (2.0 * au) + 0.4112335167120566;
        return u < 0.0 ? -g : g;
    }
    // drive 0..1 -> k 1..4 up to Drive 0.5 (approved curve), then
    // bounded to k 7 at Drive 1.0. Normalised so a 0.35-amplitude
    // signal stays roughly at unity; small-signal gain rises with
    // drive (it is a distortion control, not a trim).
    float process (float x, float drive) noexcept
    {
        if (drive <= 0.0001f) { prev2X = prevX; prevX = x; return x; }
        const float hi = clampf ((drive - 0.5f) * 2.0f, 0.0f, 1.0f);
        const float k = drive <= 0.5f ? 1.0f + drive * drive * 12.0f
                                      : 4.0f + 3.0f * hi * hi;
        const float norm = std::tanh (k * 0.35f);
        const float dx = x - prevX;
        float y;
        if (std::fabs (dx) < 1.0e-5f)
            y = std::tanh (k * 0.5f * (x + prevX)) / norm;
        else
            y = (logCosh (k * x) - logCosh (k * prevX)) / (k * norm * dx);
        if (hi > 0.0f)
        {
            // Second-order ADAA, centred on prevX. The blend is a
            // smoothstep over Drive 0.5..1.0, so the control never
            // steps and Drive <= 0.5 is untouched.
            const float blend = hi * hi * (3.0f - 2.0f * hi);
            const double dx1 = (double) prevX - (double) prev2X;
            const double dx2 = (double) x - (double) prevX;
            double y2;
            if (std::fabs (dx1) < 1.0e-4 || std::fabs (dx2) < 1.0e-4
                || std::fabs (dx1 + dx2) < 1.0e-4)
                y2 = std::tanh ((double) k * (double) prevX) / (double) norm;
            else
            {
                const double scale = 1.0 / ((double) k * (double) k * (double) norm);
                const double f0 = logCoshIntegral ((double) k * (double) prev2X) * scale;
                const double f1 = logCoshIntegral ((double) k * (double) prevX) * scale;
                const double f2 = logCoshIntegral ((double) k * (double) x) * scale;
                y2 = 2.0 / (dx1 + dx2) * ((f2 - f1) / dx2 - (f1 - f0) / dx1);
            }
            y += blend * ((float) y2 - y);
        }
        prev2X = prevX;
        prevX = x;
        // Blend to identity below Drive 0.20. The normalised curve
        // has ~3x small-signal gain even as drive -> 0 (k -> 1,
        // norm -> tanh(0.35)), then the drive <= 0.0001 path above
        // returns x at unity: a gain cliff at the bottom of every
        // sweep to zero, and on every card switch away from Nekral
        // (whose +0.20 offset lands exactly on the blend top, so
        // the approved Nekral sound is sample-identical). Measured
        // as an HF burst 0.25-1 s after the Nekral -> Clean Chaos
        // arrow switch (>6 kHz -49 dB relative); the blend makes
        // Drive 0 continuous identity instead.
        if (drive < 0.20f)
        {
            const float a = drive * 5.0f;
            const float blend = a * a * (3.0f - 2.0f * a);
            y = x + blend * (y - x);
        }
        return y;
    }
};

//==============================================================================
// Granular octave-up pitch shifter (two Hann-windowed read heads at 2x
// rate, half a window apart). Used only inside the Shimmer feedback path.
struct PitchUp
{
    DelayLine delay;
    double phase = 0.0; // 0..1 across the grain window
    int window = 2048;
    void prepare (double sr)
    {
        window = std::max (256, (int) std::lround (sr * 0.045));
        delay.prepare (window * 3);
    }
    void clear() noexcept { delay.clear(); phase = 0.0; }
    float process (float x) noexcept
    {
        delay.write (x);
        // Read head position sweeps backwards through the window at the
        // input rate (2x read = octave up); the second head is half a
        // window behind and the Hann windows sum to unity.
        float out = 0.0f;
        for (int h = 0; h < 2; ++h)
        {
            double p = phase + 0.5 * h;
            if (p >= 1.0) p -= 1.0;
            const float w = 0.5f - 0.5f * std::cos (6.283185307179586f * (float) p);
            // d sweeps window -> 0, so the read head advances 2 samples
            // per input sample: one octave up.
            out += w * delay.readCubic ((float) ((1.0 - p) * window));
        }
        phase += 1.0 / (double) window;
        if (phase >= 1.0) phase -= 1.0;
        return out;
    }
};

//==============================================================================
// Wet-only modulation FX: pitch vibrato / chorus / flanger / phaser.
// One instance sits before the reverb and one after; placement crossfades
// their mix amounts, and type changes crossfade inside each instance, so
// neither switch ever clicks. Inactive instances still advance their LFO
// phase (cheap) but skip the audio path when their mix is fully zero.
// Double-precision peaking biquad for the Auto Band spacing filters.
// Float coefficients at low centre frequencies and high sample rates
// suffer catastrophic cancellation in (b0+b1+b2)/(1+a1+a2): measured
// 0.079 DC offset all-on at 96 kHz (heavy pass 2026-12-23), zero at
// 48 kHz. Same interface and coefficient glide as Biquad.
struct BiquadD
{
    double tb0 = 1, tb1 = 0, tb2 = 0, ta1 = 0, ta2 = 0;
    double cb0 = 1, cb1 = 0, cb2 = 0, ca1 = 0, ca2 = 0;
    double coeffSmooth = 0.0014;
    bool snapNext = true;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void clear() noexcept { x1 = x2 = y1 = y2 = 0.0; }
    float process (float xf) noexcept
    {
        cb0 += coeffSmooth * (tb0 - cb0);
        cb1 += coeffSmooth * (tb1 - cb1);
        cb2 += coeffSmooth * (tb2 - cb2);
        ca1 += coeffSmooth * (ta1 - ca1);
        ca2 += coeffSmooth * (ta2 - ca2);
        const double x = std::isfinite (xf) ? (double) xf : 0.0;
        const double y = cb0 * x + cb1 * x1 + cb2 * x2 - ca1 * y1 - ca2 * y2;
        x2 = x1; x1 = x;
        y2 = y1; y1 = std::isfinite (y) ? y : 0.0;
        return (float) y1;
    }
    void setPeaking (float freq, float q, float gainDb, double sr) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.141592653589793
                       * (double) clampf (freq, 10.0f, (float) sr * 0.49f) / sr;
        const double alpha = std::sin (w) / (2.0 * q), cw = std::cos (w);
        const double a0 = 1.0 + alpha / A;
        tb0 = (1.0 + alpha * A) / a0; tb1 = (-2.0 * cw) / a0;
        tb2 = (1.0 - alpha * A) / a0; ta1 = tb1;
        ta2 = (1.0 - alpha / A) / a0;
        if (snapNext)
        {
            snapNext = false;
            cb0 = tb0; cb1 = tb1; cb2 = tb2; ca1 = ta1; ca2 = ta2;
        }
    }
};

struct WetFx
{
    DelayLine delay[2];
    Allpass phaser[2][6];
    float fbState[2] = { 0.0f, 0.0f };
    double lfoPhase = 0.0;
    double sr = 48000.0;
    int type = 0, prevType = 0;
    float fade = 1.0f; // 0..1 progress of prevType -> type crossfade

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int ch = 0; ch < 2; ++ch)
        {
            delay[ch].prepare ((int) std::lround (sr * 0.060));
            for (auto& ap : phaser[ch]) ap.prepare ((int) std::lround (sr * 0.010));
        }
        clear();
    }
    void clear() noexcept
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            delay[ch].clear();
            for (auto& ap : phaser[ch]) ap.clear();
            fbState[ch] = 0.0f;
        }
        lfoPhase = 0.0; fade = 1.0f;
    }
    void copyStateFrom (const WetFx& o) noexcept
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            delay[ch].copyStateFrom (o.delay[ch]);
            for (int i = 0; i < 6; ++i)
                phaser[ch][i].copyStateFrom (o.phaser[ch][i]);
            fbState[ch] = o.fbState[ch];
        }
        lfoPhase = o.lfoPhase; sr = o.sr;
        type = o.type; prevType = o.prevType; fade = o.fade;
    }
    void setType (int t) noexcept
    {
        if (t != type) { prevType = type; type = t; fade = 0.0f; }
    }
    // Runs one FX type. `writeDelay` is false for the fading-out type so the
    // shared delay line is written exactly once per sample.
    float runType (int t, int ch, float x, float depth, float lfo, bool writeDelay) noexcept
    {
        switch (t)
        {
            case 1: // Pitch: vibrato, fully wet modulated delay.
            {
                const float centre = (float) (sr * 0.008);
                const float dev = depth * (float) (sr * 0.004);
                const float y = delay[ch].readCubic (centre + dev * lfo);
                if (writeDelay) delay[ch].write (x);
                return y;
            }
            case 2: // Chorus: stereo-detuned 12..28 ms, 50/50 mix.
            {
                const float centre = (float) (sr * (ch == 0 ? 0.017 : 0.021));
                const float dev = depth * (float) (sr * 0.006);
                const float y = delay[ch].readCubic (centre + dev * lfo);
                if (writeDelay) delay[ch].write (x);
                return 0.5f * x + 0.5f * y;
            }
            case 3: // Flanger: 0.4..5 ms with feedback ("flerb" when post).
            {
                const float centre = (float) (sr * 0.0027);
                const float dev = depth * (float) (sr * 0.0023);
                const float d = delay[ch].readCubic (std::max (1.0f, centre + dev * lfo));
                if (writeDelay)
                {
                    fbState[ch] = x + 0.45f * depth * d;
                    delay[ch].write (fbState[ch]);
                }
                return 0.55f * x + 0.55f * d; // comb peaks stay under unity-ish, no blast
            }
            case 4: // Phaser: 6 swept allpass sections, 50/50 mix.
            {
                // Allpass delay sweeps ~0.15..2.5 ms with depth; sections
                // are staggered so the notches spread across the spectrum.
                float y = x;
                for (int s = 0; s < 6; ++s)
                {
                    const float sweep = 0.5f + 0.5f * lfo;
                    const float ms = 0.15f + depth * sweep * (0.35f + 0.30f * (float) s);
                    phaser[ch][s].gain = 0.65f;
                    y = phaser[ch][s].process (y, (float) (sr * ms * 0.001));
                }
                if (writeDelay) delay[ch].write (x); // keep line warm for switches
                return 0.5f * x + 0.5f * y;
            }
            default:
                if (writeDelay) delay[ch].write (x);
                return x;
        }
    }
    // depth/rate already smoothed by caller. mix 0..1 placement amount.
    void process (float& l, float& r, float depth, float rateHz, float mix) noexcept
    {
        lfoPhase += (double) rateHz / sr;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        if (mix <= 0.0001f && fade >= 1.0f)
        {
            // Placement inactive: keep delay lines warm so switching the
            // FX to this side of the reverb never bursts stale audio.
            delay[0].write (l); delay[1].write (r);
            return;
        }
        if (fade < 1.0f) fade = std::min (1.0f, fade + (float) (1.0 / (0.120 * sr)));
        const float in[2] = { l, r };
        float out[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            const float lfo = std::sin (6.283185307179586f *
                                        (float) (lfoPhase + (ch == 1 ? 0.25 : 0.0)));
            // Fading-out type reads FIRST: the new type writes the
            // shared delay line, and writing before the old type
            // reads shifts its read by one sample -- an instant
            // jump at the switch (measured 0.0025).
            float y;
            if (fade < 1.0f)
            {
                const float old = runType (prevType, ch, in[ch], depth, lfo, false);
                y = runType (type, ch, in[ch], depth, lfo, true);
                const float fs = fade * fade * (3.0f - 2.0f * fade);
                y = old + fs * (y - old);
            }
            else
                y = runType (type, ch, in[ch], depth, lfo, true);
            out[ch] = in[ch] + mix * (y - in[ch]);
        }
        l = out[0]; r = out[1];
    }
};


//==============================================================================
// FX rack: eight wet-only modules in series (Pitch, Chorus, Flanger,
// Phaser, Echo, Tremolo, Crush, Ring -- exact approved signal
// order; Crush's one big knob is shown at the drawer end). The
// old FX selector still works
// exactly as before; the rack is what was missing -- modules stack, so
// chorus into echo into tremolo is one setting, not three plugins.
// Amounts are smoothed per sample by the caller (on/off is an amount
// ramp to zero, never a hard switch), delay lines stay warm while a
// module is off so switching never bursts stale audio, and with every
// module off the rack is skipped entirely: bit-identical approved tail.
struct FxRack
{
    WetFx mod[4];                    // Pitch / Chorus / Flanger / Phaser
    DelayLine echo[2];               // ping-pong echo, up to ~1.2 s
    OnePoleLP echoDamp[2], echoDamp2[2]; // 2-pole echo damping
    OnePoleLP crushTone[2]; // original 1-pole 5.5 kHz: tames Crush alias spray
    OnePoleLP ringPreLP[2];              // band-limit into Ring
    float echoFb[2] = { 0.0f, 0.0f };
    float echoSamplesCur = 0.0f, echoSamplesOld = 0.0f; // tap crossfade state
    float echoFade = 1.0f; // 1 = settled on echoSamplesCur
    double tremPhase = 0.0, ringPhase = 0.0;
    float crushHold[2] = { 0.0f, 0.0f };
    float crushCount = 0.0f;
    // Change Crush made on the most recent sample (output minus
    // input at the Crush block). The main DSP uses this as the
    // protected Crush lane: Auto Band spaces the rest of the wet
    // field and this delta is compensated back after the spacing
    // filters, so Auto Band does not dull or reshape Crush
    // (Gary, 2026-12-23: "the auto shouldnt affect crush").
    float crushDelta[2] = { 0.0f, 0.0f };
    OnePoleLP dcLP[2]; // clash sweep: DC blocker state (15 Hz)
    double sr = 48000.0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int i = 0; i < 4; ++i) { mod[i].prepare (sr); mod[i].setType (i + 1); mod[i].fade = 1.0f; }
        for (int ch = 0; ch < 2; ++ch)
        {
            echo[ch].prepare ((int) std::lround (sr * 1.25));
            echoDamp[ch].setFreq (4200.0f, sr);
            echoDamp2[ch].setFreq (4200.0f, sr);
            crushTone[ch].setFreq (5500.0f, sr); // original Crush tone pole
            dcLP[ch].setFreq (15.0f, sr);
            ringPreLP[ch].setFreq (12000.0f, sr);
        }
        clear();
    }
    void clear() noexcept
    {
        for (auto& m : mod) m.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            echo[ch].clear(); echoDamp[ch].clear(); echoDamp2[ch].clear();
            crushTone[ch].clear(); ringPreLP[ch].clear(); echoFb[ch] = 0.0f;
            crushHold[ch] = 0.0f; crushDelta[ch] = 0.0f; dcLP[ch].clear();
        }
        tremPhase = ringPhase = 0.0; crushCount = 0.0f;
        echoSamplesCur = echoSamplesOld = 0.0f; echoFade = 1.0f;
    }
    void copyStateFrom (const FxRack& o) noexcept
    {
        for (int i = 0; i < 4; ++i) mod[i].copyStateFrom (o.mod[i]);
        for (int ch = 0; ch < 2; ++ch)
        {
            echo[ch].copyStateFrom (o.echo[ch]);
            echoDamp[ch] = o.echoDamp[ch]; echoDamp2[ch] = o.echoDamp2[ch];
            crushTone[ch] = o.crushTone[ch]; ringPreLP[ch] = o.ringPreLP[ch];
            echoFb[ch] = o.echoFb[ch]; crushHold[ch] = o.crushHold[ch];
            crushDelta[ch] = o.crushDelta[ch]; dcLP[ch] = o.dcLP[ch];
        }
        echoSamplesCur = o.echoSamplesCur; echoSamplesOld = o.echoSamplesOld;
        echoFade = o.echoFade; tremPhase = o.tremPhase; ringPhase = o.ringPhase;
        crushCount = o.crushCount; sr = o.sr;
    }
    // amt[i] is the module's Amount value, fade[i] its on/off
    // crossfade (both smoothed by the caller). They are separate on
    // purpose: Pitch/Chorus/Flanger/Phaser used amount as DEPTH with
    // a full mix, so switching one on jumped straight to a delayed
    // copy the sample amount crossed the run threshold (measured
    // one-sample jumps of 0.21/0.11/0.05/0.07 -- the click). Now
    // depth sits at the Amount value and fade crossfades dry->module.
    // placement 0..1 is this side's share (pre/post crossfade).
    void process (float& l, float& r, const float amt[8],
                  const float fade[8], const float rate[8],
                  float placement) noexcept
    {
        // Echo line is always written (with its own feedback) so the
        // repeats are already musical the moment the module fades in.
        const float echoMs = 40.0f * std::pow (22.5f, clampf (rate[4], 0.0f, 1.0f)); // 40..900 ms
        const float echoTarget = (float) (sr * echoMs * 0.001);
        // Echo time changes crossfade between taps (45 ms,
        // smoothstep), never slew the read pointer: slewing
        // 900 -> 40 ms through the 50 ms rate smoother moved the
        // read head faster than the write head and scratched
        // (measured jump 4.3x / d2 6.0x baseline, 2026-12-23).
        // Settled state is the single original tap, bit-identical.
        if (echoSamplesCur <= 0.0f) { echoSamplesCur = echoSamplesOld = echoTarget; echoFade = 1.0f; }
        // Hop crossfade (Gary: "echo still clicky", 2026-12-23):
        // the incoming tap is FROZEN for the whole fade. The first
        // version reassigned echoSamplesCur to the moving target
        // every sample during a fade, so a continuous dial sweep
        // slewed the incoming read head under a rising weight and
        // scratched for the whole sweep (measured in the delivered
        // video at 10-20x baseline). Retarget only once the fade
        // has settled; a sweep becomes a staircase of clean hops.
        // Gary, same night: "echo dial is only one that clicks
        // every time its used something is instant thresholding" --
        // so no instant thresholds remain in the Echo path: the
        // hop threshold is fine (0.5% of delay, was 2%) with a
        // 45 ms fade (was 90 ms), making the staircase four times
        // finer; the feedback clamp below is a smooth knee; and
        // the repeats blend has no on/off gate. Equal-power tap
        // fades were measured and rejected: mid-fade tap gain
        // sums above unity inside the feedback loop.
        if (echoFade >= 1.0f
            && std::fabs (std::log (echoTarget / echoSamplesCur)) > 0.005f)
        {
            echoSamplesOld = echoSamplesCur; echoFade = 0.0f;
            echoSamplesCur = echoTarget;
        }
        float tapRawL, tapRawR;
        if (echoFade < 1.0f)
        {
            echoFade = std::min (1.0f, echoFade + (float) (1.0 / (0.045 * sr)));
            const float fx = echoFade * echoFade * (3.0f - 2.0f * echoFade);
            tapRawL = (1.0f - fx) * echo[0].readCubic (echoSamplesOld)
                    + fx * echo[0].readCubic (echoSamplesCur);
            tapRawR = (1.0f - fx) * echo[1].readCubic (echoSamplesOld * 0.75f)
                    + fx * echo[1].readCubic (echoSamplesCur * 0.75f);
        }
        else
        {
            tapRawL = echo[0].readCubic (echoSamplesCur);
            tapRawR = echo[1].readCubic (echoSamplesCur * 0.75f);
        }
        // Feedback gain: smooth knee instead of a hard clamp
        // (instant threshold at amt*fade = 0.625). Exact linear
        // below amt*fade = 0.5, so the approved default repeats
        // are bit-identical; above, tanh knee asymptotes to the
        // same 0.50 ceiling with continuous derivative.
        const float fbDrive = amt[4] * fade[4] * 1.6f;
        const float fbShape = fbDrive < 0.8f ? fbDrive
            : 0.8f + 0.2f * std::tanh ((fbDrive - 0.8f) * 5.0f);
        const float fb = 0.50f * fbShape;
        const float tapL = echoDamp2[0].process (echoDamp[0].process (tapRawL));
        const float tapR = echoDamp2[1].process (echoDamp[1].process (tapRawR));
        echo[0].write (flushDenormal (sanitizeFinite (l + fb * tapR)));
        echo[1].write (flushDenormal (sanitizeFinite (r + fb * tapL)));

        tremPhase += (0.05 + 11.95 * std::pow ((double) clampf (rate[5], 0.0f, 1.0f), 2.0)) / sr;
        if (tremPhase >= 1.0) tremPhase -= 1.0;
        const float ringHz = 25.0f * std::pow (80.0f, clampf (rate[7], 0.0f, 1.0f)); // 25..2000 Hz
        ringPhase += (double) ringHz / sr;
        if (ringPhase >= 1.0) ringPhase -= 1.0;

        if (placement <= 0.0001f)
        {
            for (auto& m : mod) { float a = l, b = r; m.process (a, b, 0.0f, 0.5f, 0.0f); }
            crushHold[0] = l; crushHold[1] = r;
            crushDelta[0] = crushDelta[1] = 0.0f;
            return;
        }
        float x = l, y = r;
        // 0..3 modulation stack. Depth follows amount; mix is full so
        // amount is the one musical control per module.
        for (int i = 0; i < 4; ++i)
        {
            // Amount 0 is identity even for Chorus/Flanger/Phaser
            // (depth 0 still mixes a delayed copy): the blend also
            // eases in over the first tenth of Amount travel.
            const float amtGate = clampf (amt[i] * 10.0f, 0.0f, 1.0f);
            const float blend = fade[i] * placement
                              * amtGate * amtGate * (3.0f - 2.0f * amtGate);
            if (blend > 0.0001f)
            {
                const float hz = 0.05f * std::pow (160.0f, clampf (rate[i], 0.0f, 1.0f)); // 0.05..8 Hz
                mod[i].process (x, y, amt[i], hz, blend);
            }
            else { float p = x, q = y; mod[i].process (p, q, 0.0f, 0.5f, 0.0f); }
        }
        // 4 Echo: ping-pong repeats blended under the tail.
        {
            const float a = amt[4] * fade[4] * placement;
            x += a * 0.65f * tapL; y += a * 0.65f * tapR; // repeats under, never over; no gate, a=0 is exact
        }
        // 5 Tremolo: stereo-opposed amplitude LFO, depth = amount.
        {
            const float a = amt[5] * fade[5] * placement;
            if (a > 0.0001f)
            {
                const float s1 = 0.5f + 0.5f * std::sin (6.283185307179586f * (float) tremPhase);
                const float s2 = 0.5f + 0.5f * std::sin (6.283185307179586f * (float) tremPhase + 3.141592653589793f);
                x *= 1.0f - a * s1;
                y *= 1.0f - a * s2;
            }
        }
        // 6 Crush: bit-depth + sample-hold reduction, blended, at
        // its exact approved Auto-protected signal point before
        // Ring. Its one big Amount knob is presented at the end
        // of the rack drawer; the Hold knob is gone (Gary,
        // 2026-12-23: "do that but one
        // big knob at the end like you had it good"). The single
        // knob follows the exact approved Auto-protected setup:
        // Hold rate stays 0.40 through Amount 0.70 (the held and
        // full-stack stages Gary approved), then rises linearly
        // to 0.80 as Amount reaches 1.00, exactly as the two
        // knobs moved together in that video's final sweep.
        // rate[6] here is that internal Hold after its original
        // 50 ms rate smoother; deriving it from the already
        // 30 ms-smoothed Amount instead changed the sweep by
        // 17.79% RMS, so the two approved smoother paths are
        // preserved separately behind the one knob. The stored
        // rackRate[6] parameter itself is inert.
        // EXACT original-1 mechanism (both-racks walkthrough,
        // commit 089424c; Gary, 2026-12-23: "original 1 is it",
        // "fix it"). Why it broke: later passes kept redesigning
        // the approved effect instead of preserving it -- the
        // clash sweep added a half-hold capture ramp, subsequent
        // taming lowered/muffled the tone path until Crush was
        // a dullness knob ("ruined and doesnt work"), the first
        // restoration then stacked full blend, 1.5-bit depth, a
        // raw capture edge and a 10 kHz pole until it was
        // "staticy not like before" past ~70%, and the capped
        // balance that followed was still not the original.
        // The original design is therefore restored verbatim:
        // Amount does double duty as blend AND bit depth
        // (levels = 2^(16-13*amt)), hold = 1 + rate^2*63
        // samples with a raw held capture (no ramp), and the
        // held signal passes one 5.5 kHz tone pole before the
        // blend. No makeup, no depth remap, no second pole.
        // The only addition is crushDelta, which records the
        // exact change Crush made so Auto Band can exempt it
        // (Gary: "the auto shouldnt affect crush"); it does
        // not alter the Crush output itself.
        {
            const float crushAmt = clampf (amt[6], 0.0f, 1.0f);
            const float a = amt[6] * fade[6] * placement;
            const float holdRate = clampf (rate[6], 0.0f, 1.0f);
            const float hold = 1.0f + holdRate * holdRate * 63.0f;
            crushCount += 1.0f;
            if (crushCount >= hold)
            {
                crushCount = 0.0f;
                const float levels = std::pow (2.0f, 16.0f - 13.0f * crushAmt);
                crushHold[0] = std::round (x * levels) / levels;
                crushHold[1] = std::round (y * levels) / levels;
            }
            const float chL = crushTone[0].process (crushHold[0]);
            const float chR = crushTone[1].process (crushHold[1]);
            crushDelta[0] = crushDelta[1] = 0.0f;
            if (a > 0.0001f)
            {
                crushDelta[0] = a * (chL - x);
                crushDelta[1] = a * (chR - y);
                x += crushDelta[0];
                y += crushDelta[1];
            }
        }
        // 7 Ring: carrier multiplication blended in, AFTER Crush
        // exactly as in the approved Auto-protected version. The
        // Crush control sits at the end of the drawer, but moving
        // this DSP block before Crush changed the approved sweep
        // (measured 19.67% RMS difference, max 0.678), so the
        // signal point is frozen at the approved position.
        {
            const float a = amt[7] * fade[7] * placement;
            const float rx = ringPreLP[0].process (x);
            const float ry = ringPreLP[1].process (y);
            if (a > 0.0001f)
            {
                const float c = std::sin (6.283185307179586f * (float) ringPhase);
                x += a * (rx * c - x);
                y += a * (ry * c - y);
            }
        }
        // DC blocker, blended by the strongest module amount x fade
        // so amount 0 is identity even with the module switched on
        // (heavy pass 2026-12-23: fade-only blending engaged full
        // DC blocking at amount 0, maxdiff 0.022 vs approved tail).
        // State runs warm always.
        {
            float mf = 0.0f;
            for (int i = 0; i < 8; ++i) mf = std::max (mf, amt[i] * fade[i]);
            const float dcL = dcLP[0].process (x), dcR = dcLP[1].process (y);
            const float b = mf * placement;
            x -= b * dcL; y -= b * dcR;
        }
        l = flushDenormal (sanitizeFinite (x));
        r = flushDenormal (sanitizeFinite (y));
    }
};

//==============================================================================
// Synth Rack: eight wet-only synth-flavoured modules in series
// (Fold, Drive, PWM, Detune, Ring, Gate, Sweep, Octave), always
// post-reverb. Amounts are smoothed per sample by the caller (on/off
// is an amount ramp to zero, never a hard switch). Every module runs
// warm on a copy of the signal and blends by its amount, so amount 0
// is the identity sample-for-sample, switching never bursts stale
// audio, and with every module off the approved tail is bit-
// identical. Every module maps silence to silence (the fold bias is
// subtracted back out) and is bounded, so all-max stays finite.
// Zero latency: no lookahead or oversampling anywhere.
struct SynthRack
{
    WetFx detune;                    // chorus, reused for Detune
    OnePoleLP foldPreLP[2];          // band-limit into the fold (2-pole)
    OnePoleLP foldPreLP2[2];
    OnePoleLP foldLowLP[2];          // lows excluded from the fold layer
    OnePoleLP foldTone[2];           // Fold tone lowpass (2-pole)
    OnePoleLP foldTone2[2];
    OnePoleLP foldHpLP[2];           // layer highpass: harmonics only
    Smooth foldGainSm;               // layer gain, critically damped:
                                     // level/amount changes ease the
                                     // fold in, never scrape it in
    OnePoleLP drivePreLP[2];         // band-limit into Drive
    OnePoleLP driveHpLP[2];          // layer highpass: harmonics only
    OnePoleLP driveTone[2];          // Drive tone lowpass
    OnePoleLP sweepLP[2], sweepLP2[2]; // Sweep LFO lowpass (2-pole)
    float env = 0.0f;                // linked wet-level follower: the
                                     // nonlinear layers are driven at a
                                     // consistent level whatever the
                                     // tail level, then scaled back
    OnePoleLP octavePreLP[2], octavePreLP2[2], octavePreLP3[2]; // 3-pole band-limit before squaring
    OnePoleLP octaveDcLP[2];         // LP subtracted = DC removal
    OnePoleLP octavePostLP[2], octavePostLP2[2]; // 2-pole tame upper octave harmonics
    OnePoleLP ringPreLP[2];          // band-limit into Ring
    float prevDriveX[2] = { 0.0f, 0.0f }; // ADAA Drive previous input
    double foldPhase = 0.0, pwmPhase = 0.0, ringPhase = 0.0;
    double pwmDutyPhase = 0.0; // duty breathing LFO, continuous across pulse wraps
    float prevFoldU[2] = { 0.0f, 0.0f }; // ADAA previous fold argument
    float prevFoldBias = 0.0f;           // ADAA bias-only argument
    double gatePhase = 0.0, sweepPhase = 0.0;
    float pwmGainL = 1.0f, pwmGainR = 1.0f, gateGain = 1.0f; // smoothed edges
    float pwmMidL = 1.0f, pwmMidR = 1.0f, gateMid = 1.0f;   // 2nd pole
    float appliedOctaveRate = -1.0f;
    OnePoleLP dcLP[2]; // clash sweep: DC blocker state (15 Hz)
    double sr = 48000.0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        detune.prepare (sr); detune.setType (2); detune.fade = 1.0f;
        clear();
    }
    void clear() noexcept
    {
        detune.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            foldPreLP[ch].clear(); foldPreLP2[ch].clear();
            foldLowLP[ch].clear(); foldTone[ch].clear(); foldTone2[ch].clear();
            foldHpLP[ch].clear(); drivePreLP[ch].clear(); driveHpLP[ch].clear(); driveTone[ch].clear();
            sweepLP[ch].clear(); sweepLP2[ch].clear();
            octavePreLP[ch].clear(); octavePreLP2[ch].clear(); octavePreLP3[ch].clear();
            octaveDcLP[ch].clear(); octavePostLP[ch].clear(); octavePostLP2[ch].clear();
            ringPreLP[ch].clear(); prevDriveX[ch] = 0.0f;
        }
        foldPhase = pwmPhase = ringPhase = gatePhase = sweepPhase = 0.0;
        pwmDutyPhase = 0.0;
        foldGainSm.prepare (sr, 0.070, 0.0f);
        env = 0.0f;
        prevFoldU[0] = prevFoldU[1] = prevFoldBias = 0.0f;
        pwmGainL = pwmGainR = gateGain = 1.0f;
        pwmMidL = pwmMidR = gateMid = 1.0f;
        appliedOctaveRate = -1.0f;
        dcLP[0].clear(); dcLP[1].clear();
        dcLP[0].setFreq (15.0f, sr); dcLP[1].setFreq (15.0f, sr);
    }
    void copyStateFrom (const SynthRack& o) noexcept
    {
        detune.copyStateFrom (o.detune);
        for (int ch = 0; ch < 2; ++ch)
        {
            foldPreLP[ch] = o.foldPreLP[ch]; foldPreLP2[ch] = o.foldPreLP2[ch];
            foldLowLP[ch] = o.foldLowLP[ch]; foldTone[ch] = o.foldTone[ch];
            foldTone2[ch] = o.foldTone2[ch]; foldHpLP[ch] = o.foldHpLP[ch];
            drivePreLP[ch] = o.drivePreLP[ch]; driveHpLP[ch] = o.driveHpLP[ch];
            driveTone[ch] = o.driveTone[ch]; sweepLP[ch] = o.sweepLP[ch];
            sweepLP2[ch] = o.sweepLP2[ch]; octavePreLP[ch] = o.octavePreLP[ch];
            octavePreLP2[ch] = o.octavePreLP2[ch];
            octavePreLP3[ch] = o.octavePreLP3[ch];
            octaveDcLP[ch] = o.octaveDcLP[ch];
            octavePostLP[ch] = o.octavePostLP[ch];
            octavePostLP2[ch] = o.octavePostLP2[ch];
            ringPreLP[ch] = o.ringPreLP[ch]; prevDriveX[ch] = o.prevDriveX[ch];
            prevFoldU[ch] = o.prevFoldU[ch]; dcLP[ch] = o.dcLP[ch];
        }
        foldGainSm = o.foldGainSm; env = o.env;
        foldPhase = o.foldPhase; pwmPhase = o.pwmPhase; ringPhase = o.ringPhase;
        pwmDutyPhase = o.pwmDutyPhase; prevFoldBias = o.prevFoldBias;
        gatePhase = o.gatePhase; sweepPhase = o.sweepPhase;
        pwmGainL = o.pwmGainL; pwmGainR = o.pwmGainR; gateGain = o.gateGain;
        pwmMidL = o.pwmMidL; pwmMidR = o.pwmMidR; gateMid = o.gateMid;
        appliedOctaveRate = o.appliedOctaveRate; sr = o.sr;
    }
    // Triangle wavefolder, bounded to [-1, 1].
    static float fold (float v) noexcept
    {
        float t = std::fmod (v + 1.0f, 4.0f);
        if (t < 0.0f) t += 4.0f;
        return t < 2.0f ? t - 1.0f : 3.0f - t;
    }
    // Antiderivative of fold(): periodic (F(v+4) = F(v), the fold's
    // mean is zero), piecewise quadratic, continuous everywhere.
    static float foldAntideriv (float v) noexcept
    {
        float w = std::fmod (v + 1.0f, 4.0f);
        if (w < 0.0f) w += 4.0f;
        w -= 1.0f;                       // w in [-1, 3)
        return w <= 1.0f ? 0.5f * w * w
                         : 2.0f * w - 0.5f * w * w - 1.0f;
    }
    // First-order ADAA wavefolder (Parker et al.): the sharp fold
    // corners sprayed aliasing that Gary heard as crunch when Fold
    // was turned up (measured 2026-12-23: non-harmonic alias only
    // -19 dB below total at 9973 Hz, Amount 0.38; -0.7 dB at max).
    // Averaging the fold over each sample interval suppresses that
    // aliasing with no oversampling and no lookahead (causal, zero
    // reported latency, same discipline as the wet drive's ADAA).
    static float foldAdaa (float u, float prevU) noexcept
    {
        const float d = u - prevU;
        if (std::fabs (d) < 1.0e-5f)
            return fold (0.5f * (u + prevU));
        return (foldAntideriv (u) - foldAntideriv (prevU)) / d;
    }
    static float lfoHz (float rate, float lo, float hi) noexcept
    {
        return lo * std::pow (hi / lo, clampf (rate, 0.0f, 1.0f));
    }
    // amt[i] = Amount value, fade[i] = on/off crossfade, rate[i]
    // smoothed by the caller. Separate fade: switching a module on
    // crossfades to its full Amount character instead of dragging
    // the strength up from zero (which swept fold/drive/gate depth
    // audibly through every in-between state).
    void process (float& l, float& r, const float amt[8],
                  const float fade[8], const float rate[8]) noexcept
    {
        float x = l, y = r;
        const float twoPi = 6.283185307179586f;

        // Linked envelope of the incoming wet tail. The nonlinear
        // modules (Fold, Drive, Octave) are driven from a level-
        // normalised copy and scaled back afterwards, so their
        // character is the same on a loud hit and a quiet tail
        // instead of depending on how hot the reverb happens to be
        // (the old Fold's drive WAS the tail level: quiet tails
        // barely folded, loud peaks folded hard and crunched).
        {
            const float inst = std::max (std::fabs (x), std::fabs (y));
            const float ca = 1.0f - std::exp (-1.0f / (0.030f * (float) sr));
            const float cr = 1.0f - std::exp (-1.0f / (0.350f * (float) sr));
            env += (inst > env ? ca : cr) * (inst - env);
        }
        const float normGain = clampf (0.30f / (env + 0.02f), 0.6f, 5.0f);
        const float envGate = env / (env + 0.015f);

        // 0 Fold: a parallel, band-limited, soft (sine) fold LAYER
        // added under the untouched wet signal -- never a replacement
        // of it. The previous design folded the whole wet signal
        // through a triangle wavefolder whose small-signal gain was
        // g/(1+0.45a) with g = 1+4a: at the 50% default that is a
        // +4.0 dB RMS blast with crest collapsing 4.1 -> 3.0, and
        // folding a polyphonic tail is intermodulation -- measured
        // two-tone difference/sum products only -14 dB below the
        // fundamentals. That inharmonic spray plus the level blast
        // is the crunch Gary heard; sine-wave alias figures (the
        // earlier research) never measured it. A wavefolder is a
        // monophonic-oscillator effect (Buchla/Lockhart literature
        // assumes a sine/triangle source); on a reverb tail it only
        // works as a gentle additive harmonic layer: mid band only
        // (lows and top untouched), sine fold (smooth, harmonics
        // decay fast, no corners), ADAA-evaluated, level-normalised
        // drive, Amount = layer mix only. Rate = bias LFO speed.
        //
        // Smoother transition into the folds (Gary, 2026-12-23:
        // "make sure fold is smoother transitioned into its folds
        // so cant clicks and scrape"). The sine fold itself is
        // C-infinity, so the scrape was never a corner in the
        // curve -- it was how fast programme was pushed through
        // the reversal: k = 3 reverses at |m| = 0.52 with peak
        // curvature 3.0, one-pole band-limiting let HF partials
        // in to intermodulate, the bias LFO moved the fold point
        // by +-0.18, and the layer gain followed the envelope
        // follower unsmoothed, so every tail transient swept the
        // fold depth and sprayed sidebands. Now: k = 2.25
        // (reversal at |m| = 0.70, peak curvature 2.25 -- the
        // derivative eases through zero over a wider input
        // range), a soft-knee cap on the drive so peaks approach
        // the fold asymptotically instead of slamming past it,
        // two-pole band-limiting in (2.4 kHz) and out (3.6 kHz),
        // bias travel halved to +-0.10, and the layer gain run
        // through a critically damped smoother (tau 70 ms, zero
        // initial slope) so amount, on/off and envelope changes
        // all ease the fold in. Layer gain raised to keep the
        // same audible depth at the gentler curve.
        {
            foldPhase += (double) lfoHz (rate[0], 0.05f, 8.0f) / sr;
            if (foldPhase >= 1.0) foldPhase -= 1.0;
            const float a = amt[0];
            const float bias = 0.10f * std::sin (twoPi * (float) foldPhase);
            const float k = 2.25f; // gentler fold: wider reversal
            for (int ch = 0; ch < 2; ++ch)
            {
                foldPreLP[ch].setFreq (2400.0f, sr);
                foldPreLP2[ch].setFreq (2400.0f, sr);
                foldLowLP[ch].setFreq (180.0f, sr);
                foldTone[ch].setFreq (3600.0f, sr);
                foldTone2[ch].setFreq (3600.0f, sr);
            }
            // h(m) = sin(k(m+bias))/k - sin(k*bias)/k - m : only the
            // distortion products, zero for small m, silence exact.
            // ADAA antiderivative H(m) = -cos(k(m+bias))/k^2
            //   - m*sin(k*bias)/k - m^2/2.
            auto foldLayer = [k, bias] (float m, float prevM) noexcept {
                auto H = [k, bias] (float v) noexcept {
                    return -std::cos (k * (v + bias)) / (k * k)
                           - v * std::sin (k * bias) / k - 0.5f * v * v;
                };
                const float d = m - prevM;
                if (std::fabs (d) < 1.0e-5f)
                {
                    const float v = 0.5f * (m + prevM);
                    return std::sin (k * (v + bias)) / k
                           - std::sin (k * bias) / k - v;
                }
                return (H (m) - H (prevM)) / d;
            };
            // Soft-knee cap on the fold drive: u approaches
            // +-0.80 asymptotically, so a loud transient eases
            // into (and out of) the fold region instead of
            // jumping deep past the reversal in one envelope
            // attack. Identity for small m, silence exact.
            auto softCap = [] (float m) noexcept {
                const float c = 0.80f;
                return c * std::tanh (m / c);
            };
            const float mx = softCap ((foldPreLP2[0].process (foldPreLP[0].process (x))
                                       - foldLowLP[0].process (x)) * normGain);
            const float my = softCap ((foldPreLP2[1].process (foldPreLP[1].process (y))
                                       - foldLowLP[1].process (y)) * normGain);
            // Highpass the layer: the raw distortion difference is
            // mostly a fundamental-frequency subtraction (dulling /
            // compression). Removing its low part leaves only the
            // generated harmonics to add -- an exciter, not a squash.
            foldHpLP[0].setFreq (650.0f, sr); foldHpLP[1].setFreq (650.0f, sr);
            float lx = foldTone2[0].process (foldTone[0].process (foldLayer (mx, prevFoldU[0])));
            float ly = foldTone2[1].process (foldTone[1].process (foldLayer (my, prevFoldU[1])));
            lx -= foldHpLP[0].process (lx);
            ly -= foldHpLP[1].process (ly);
            prevFoldU[0] = mx; prevFoldU[1] = my; prevFoldBias = bias;
            foldGainSm.setTarget (fade[0] * a * 4.2f * envGate / normGain);
            const float g = foldGainSm.next();
            x += g * lx;
            y += g * ly;
        }
        // 1 Drive: gentle parallel saturation layer, same discipline
        // as Fold -- level-normalised tanh distortion products only,
        // added under the untouched wet signal, Amount = layer mix.
        // (The old Drive replaced the tail with a normalised tanh
        // whose peak was fixed near 0.5 whatever came in: +1.1 dB RMS
        // and crest 4.1 -> 3.1 at the 50% default, 1.9 at max -- a
        // squash, not warmth.) Rate = tone corner, 800 Hz..12 kHz.
        {
            const float a = amt[1];
            const float k = 1.9f;
            const float toneHz = lfoHz (rate[1], 800.0f, 12000.0f);
            for (int ch = 0; ch < 2; ++ch)
            {
                drivePreLP[ch].setFreq (6500.0f, sr);
                driveTone[ch].setFreq (toneHz, sr);
            }
            // h(m) = tanh(k m)/k - m via ADAA (antiderivative
            // log(cosh(k m))/k^2 - m^2/2); zero for small m.
            auto driveLayer = [k] (float m, float prevM) noexcept {
                const float d = m - prevM;
                if (std::fabs (d) < 1.0e-5f)
                {
                    const float v = 0.5f * (m + prevM);
                    return std::tanh (k * v) / k - v;
                }
                auto H = [k] (float v) noexcept {
                    return AdaaDrive::logCosh (k * v) / (k * k) - 0.5f * v * v;
                };
                return (H (m) - H (prevM)) / d;
            };
            const float mx = drivePreLP[0].process (x) * normGain;
            const float my = drivePreLP[1].process (y) * normGain;
            driveHpLP[0].setFreq (600.0f, sr); driveHpLP[1].setFreq (600.0f, sr);
            float lx = driveTone[0].process (driveLayer (mx, prevDriveX[0]));
            float ly = driveTone[1].process (driveLayer (my, prevDriveX[1]));
            lx -= driveHpLP[0].process (lx);
            ly -= driveHpLP[1].process (ly);
            prevDriveX[0] = mx; prevDriveX[1] = my;
            const float g = fade[1] * a * 2.0f * envGate / normGain;
            x += g * lx;
            y += g * ly;
        }
        // 2 PWM: square-LFO pulse tremolo, stereo-opposed duty so
        // the tail pulses side to side like a pulse-width oscillator
        // pair. Rate = pulse speed. Edges are smoothed (~1 ms) so
        // the chop never clicks.
        {
            pwmPhase += (double) lfoHz (rate[2], 0.05f, 12.0f) / sr;
            if (pwmPhase >= 1.0) pwmPhase -= 1.0;
            const float a = amt[2];
            // Duty breathing runs on its OWN slow phase (quarter
            // rate), never derived from pwmPhase: duty(ph) =
            // 0.5+0.3 sin(pi ph/2) jumped 0.8 -> 0.5 at every pulse
            // wrap, stepping the opposed channel's gain 1 -> 0.51
            // in one sample -- a click once per cycle at higher
            // rates (measured d2 0.19 vs 0.015 base, 2026-12-23).
            pwmDutyPhase += (double) lfoHz (rate[2], 0.05f, 12.0f) * 0.25 / sr;
            if (pwmDutyPhase >= 1.0) pwmDutyPhase -= 1.0;
            const float duty = 0.5f + 0.3f * std::sin (twoPi * (float) pwmDutyPhase);
            // Raised-cosine (smoothstep) edges over a fixed 7 ms
            // window in phase domain: the old 2-pole ~3.5 ms chop
            // sprayed sidebands only -22 dB down at Amount 0.38 --
            // audible crunch on every partial. Zero slope at both
            // ends of the edge, no lag asymmetry.
            const float hz = lfoHz (rate[2], 0.05f, 12.0f);
            const float w = clampf (0.007f * hz, 0.001f, 0.20f); // edge width in phase
            auto pulseGain = [a, duty, w] (float ph) noexcept {
                auto sstep = [] (float t) noexcept {
                    t = clampf (t, 0.0f, 1.0f);
                    return t * t * (3.0f - 2.0f * t);
                };
                // Trapezoid: 1 inside the pulse, 0 outside,
                // smoothstep across a w-wide edge at each side.
                // Edges centred on the switching instants (rise
                // centred on phase 0/wrap, fall on duty), each
                // 2w wide, continuous across the wrap.
                float g;
                if (ph < w)                 g = sstep ((ph + w) / (2.0f * w));
                else if (ph < duty - w)     g = 1.0f;
                else if (ph < duty + w)     g = 1.0f - sstep ((ph - (duty - w)) / (2.0f * w));
                else if (ph < 1.0f - w)     g = 0.0f;
                else                        g = sstep ((ph - (1.0f - w)) / (2.0f * w));
                return (1.0f - a) + a * g;
            };
            // Loudness compensation: chopping half the cycle away
            // measured -1.4 dB RMS at the 50% default. Restore the
            // average power (duty ~0.5) so Amount is depth, not a
            // volume drop; blended by fade so off is identity.
            const float pwmComp = std::pow (0.5f + 0.5f * (1.0f - a) * (1.0f - a), -0.32f);
            const float pwmMakeup = 1.0f + fade[2] * (pwmComp - 1.0f);
            pwmGainL = pulseGain ((float) pwmPhase);
            float phaseR = (float) pwmPhase + 0.5f;
            if (phaseR >= 1.0f) phaseR -= 1.0f;
            pwmGainR = pulseGain (phaseR);
            x *= pwmMakeup * ((1.0f - fade[2]) + fade[2] * pwmGainL);
            y *= pwmMakeup * ((1.0f - fade[2]) + fade[2] * pwmGainR);
        }
        // 3 Detune: chorus (stereo-detuned delays) blended by
        // amount, so amount 0 is identity and the stack thickens
        // like detuned oscillators. Rate = chorus LFO speed.
        {
            float cx = x, cy = y;
            detune.process (cx, cy, amt[3],
                            lfoHz (rate[3], 0.05f, 8.0f), 1.0f);
            cx *= 1.35f; cy *= 1.35f; // chorus copy is a 50/50 mix:
                                      // restore its power before blending
            x += amt[3] * fade[3] * (cx - x);
            y += amt[3] * fade[3] * (cy - y);
            // Chorus blend comb loss measured -2.1 dB RMS at the 50%
            // default (the chorus copy is already a 50/50 mix, then
            // Amount blends again). Partial power compensation,
            // fade-blended so off stays bit-identical.
            {
                const float a3 = amt[3];
                const float comp = std::pow ((1.0f - a3) * (1.0f - a3) + a3 * a3, -0.18f);
                const float mk = 1.0f + fade[3] * (comp - 1.0f);
                x *= mk; y *= mk;
            }
        }
        // 4 Ring: carrier multiplication blended in.
        // Rate = carrier frequency, 25..2000 Hz.
        {
            ringPhase += (double) lfoHz (rate[4], 25.0f, 2000.0f) / sr;
            if (ringPhase >= 1.0) ringPhase -= 1.0;
            const float a = amt[4];
            const float c = std::sin (twoPi * (float) ringPhase);
            // Band-limit the copy being ringed so sum frequencies
            // cannot fold back as alias spray at high carriers.
            ringPreLP[0].setFreq (12000.0f, sr);
            ringPreLP[1].setFreq (12000.0f, sr);
            const float rx = ringPreLP[0].process (x);
            const float ry = ringPreLP[1].process (y);
            // Additive sideband layer under the untouched tail. The
            // old replace-blend removed the fundamental as Amount
            // rose and measured -4.4 dB RMS at 50% -- hollow and
            // quiet. Parallel ring keeps the space and adds the
            // metallic sidebands; mild power compensation included.
            const float ringComp = 1.0f / std::sqrt (1.0f + 0.15f * a * a);
            const float mk = 1.0f + fade[4] * (ringComp - 1.0f);
            x = mk * (x + fade[4] * a * 0.55f * rx * c);
            y = mk * (y + fade[4] * a * 0.55f * ry * c);
        }
        // 5 Gate: trance gate, a fixed 16-step pattern chopping
        // the tail in both channels together. Rate = pattern speed
        // (steps per second / 16). Edges smoothed ~1.5 ms.
        {
            gatePhase += (double) lfoHz (rate[5], 0.25f, 4.0f) / sr; // bars/s
            if (gatePhase >= 1.0) gatePhase -= 1.0;
            static const float steps[16] = {
                1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1 };
            const int step = std::min (15, (int) (gatePhase * 16.0));
            const float a = amt[5];
            // Smoothstep edge over the first 9 ms of each step
            // (phase domain, zero slope both ends). The old
            // 2-pole ~3.5 ms chop put sidebands only -16 dB down
            // in total at Amount 0.38, and Octave after the gate
            // squared that envelope, sharpening every edge again
            // -- the Gate+Octave clash crunch Gary heard. A
            // longer, zero-slope edge fixes both: g and g^2 are
            // both smooth. Window caps at 45% of a step so the
            // fastest pattern still gates.
            const float barsHz = lfoHz (rate[5], 0.25f, 4.0f);
            const float stepSec = 1.0f / (16.0f * barsHz);
            const float wFrac = clampf (0.009f / stepSec, 0.02f, 0.45f);
            const float inStep = (float) (gatePhase * 16.0) - (float) step;
            const float prev = steps[(step + 15) & 15];
            const float cur = steps[step];
            float t = clampf (inStep / wFrac, 0.0f, 1.0f);
            t = t * t * (3.0f - 2.0f * t);
            const float shape = prev + t * (cur - prev);
            gateGain = 1.0f - a * (1.0f - shape);
            // Pattern is 10/16 steps on: restore average power
            // (measured -1.5 dB RMS at the 50% default otherwise).
            const float gateComp = 1.0f / std::sqrt ((10.0f + 6.0f * (1.0f - a) * (1.0f - a)) / 16.0f);
            const float gg = (1.0f + fade[5] * (gateComp - 1.0f))
                           * ((1.0f - fade[5]) + fade[5] * gateGain);
            x *= gg;
            y *= gg;
        }
        // 6 Sweep: LFO lowpass, the classic synth filter sweep on
        // the tail. Amount = sweep depth (how far the corner
        // travels down from open), Rate = sweep speed.
        {
            sweepPhase += (double) lfoHz (rate[6], 0.02f, 6.0f) / sr;
            if (sweepPhase >= 1.0) sweepPhase -= 1.0;
            const float a = amt[6];
            const float lfo = 0.5f + 0.5f * std::sin (twoPi * (float) sweepPhase);
            // Corner travels 14 kHz (open) down toward 300 Hz by
            // depth; at amount 0 it stays open and the blend is 0.
            // 2-pole sweep (was 1-pole: measured only -0.09 dB RMS
            // change at the 50% default -- barely there). Corner
            // travels 12 kHz down toward 250 Hz by depth.
            const float corner = 12000.0f * std::pow (250.0f / 12000.0f,
                                                      a * (0.35f + 1.25f * (1.0f - lfo)));
            sweepLP[0].setFreq (corner, sr);
            sweepLP[1].setFreq (corner, sr);
            sweepLP2[0].setFreq (corner, sr);
            sweepLP2[1].setFreq (corner, sr);
            const float fx = sweepLP2[0].process (sweepLP[0].process (x));
            const float fy = sweepLP2[1].process (sweepLP[1].process (y));
            x += a * fade[6] * (fx - x);
            y += a * fade[6] * (fy - y);
        }
        // 7 Octave: ADDITIVE octave-up layer, never a replacement.
        // The old full-wave rectifier crossfaded the wet signal
        // AWAY into a highpassed rectified copy: the fundamental
        // vanished, the cusp at every zero crossing sprayed
        // aliased harmonics, and the tail sounded hollow and torn
        // (Gary, 2026-12-23: "octave sounds fucked"). Now the
        // original wet signal always passes untouched and Amount
        // only ADDS a generated octave layer beneath it. The
        // layer is made by squaring a band-limited copy (for a
        // sine, x^2 = (1 - cos 2wt)/2: exactly one octave up plus
        // DC), removing that DC, and lowpassing the result, so
        // the layer is smooth, bounded and free of the rectifier
        // cusp. Pre-limiting near 5 kHz keeps sum frequencies
        // from folding back as aliasing. Rate = layer brightness
        // (post lowpass corner 900 Hz..9 kHz). Silence stays
        // silence; amount 0 is bit-identical.
        {
            const float a = amt[7];
            if (std::fabs (rate[7] - appliedOctaveRate) > 0.0005f)
            {
                appliedOctaveRate = rate[7];
                const float brightHz = lfoHz (rate[7], 900.0f, 9000.0f);
                for (int ch = 0; ch < 2; ++ch)
                {
                    // 3-pole 2.6 kHz pre-limit (was 1-pole 5 kHz):
                    // squaring is intermodulation -- every pair of
                    // partials makes sum+difference tones (measured
                    // two-tone: difference product only -19 dB down,
                    // louder than the octave itself). Keeping the
                    // squarer fed only by low fundamentals means
                    // the products that remain are the consonant
                    // low ones, and HF sum products cannot alias.
                    octavePreLP[ch].setFreq (2600.0f, sr);
                    octavePreLP2[ch].setFreq (2600.0f, sr);
                    octavePreLP3[ch].setFreq (2600.0f, sr);
                    octaveDcLP[ch].setFreq (120.0f, sr);
                    octavePostLP[ch].setFreq (brightHz, sr);
                    octavePostLP2[ch].setFreq (brightHz, sr);
                }
            }
            // Level-normalise into the squarer and scale back by
            // 1/normGain (not 1/normGain^2): the old layer scaled
            // with the SQUARE of the tail level, so on a real tail
            // it measured -0.11 dB RMS change at 50% -- inaudible.
            // Now the octave layer tracks the tail level linearly.
            const float px = octavePreLP3[0].process (octavePreLP2[0].process (octavePreLP[0].process (x))) * normGain;
            const float py = octavePreLP3[1].process (octavePreLP2[1].process (octavePreLP[1].process (y))) * normGain;
            const float sqx = px * px, sqy = py * py;
            const float lx = octavePostLP2[0].process (octavePostLP[0].process (sqx - octaveDcLP[0].process (sqx)));
            const float ly = octavePostLP2[1].process (octavePostLP[1].process (sqy - octaveDcLP[1].process (sqy)));
            // -2x: squaring a sine gives -(1/2)cos(2wt) after DC
            // removal, so -2 restores unity octave amplitude and
            // in-phase polarity with the fundamental's second
            // harmonic. Soft-bound the layer so hot tails add
            // weight, never a blast.
            const float gx = -2.0f * lx / normGain, gy = -2.0f * ly / normGain;
            x += a * fade[7] * 0.65f * envGate * (gx / (1.0f + 0.45f * std::fabs (gx)));
            y += a * fade[7] * 0.42f * envGate * (gy / (1.0f + 0.45f * std::fabs (gy)));
        }
        // DC blocker: Fold bias / Drive asymmetry measured up to
        // 0.068 DC in pair clashes, which then offsets every later
        // stage. Blended by strongest amount x fade; amount 0 is
        // identity even switched on (heavy pass 2026-12-23).
        {
            float mf = 0.0f;
            for (int i = 0; i < 8; ++i) mf = std::max (mf, amt[i] * fade[i]);
            const float dcL = dcLP[0].process (x), dcR = dcLP[1].process (y);
            x -= mf * dcL; y -= mf * dcR;
        }
        l = flushDenormal (sanitizeFinite (x));
        r = flushDenormal (sanitizeFinite (y));
    }
};

//==============================================================================
// Mode table. Modes share three engines; each mode is a different delay
// set, RT60 multiplier, damping offset and early-reflection pattern.
// Lite ships modes 0..2 (Space, Hall Long, Spring); the rest are Full.

//==============================================================================
// Wet tail downstream of the engine: post FX rack, Synth Rack, wet
// EQ/filters, width, mono-below, analog flip, harmonics scaler and
// the wet DC blocker. Factored out so the main DSP can run a second
// shadow tail with Crush disabled: Auto Band then spaces the shadow
// (the non-Crush field) and the exact Crush contribution
// (main tail - shadow tail) is added back unshaped, so Auto Band
// does not affect Crush (Gary, 2026-12-23). The shadow state is
// copied from the main tail on the sample Crush engages -- at that
// moment the main tail history is exactly the no-Crush history --
// and the shadow runs only while Crush is active in post placement.
struct WetTail
{
    FxRack rack;
    SynthRack synth;
    Biquad eqLow[2], eqMid[2], eqHigh[2];
    Biquad hpPost[2], lpPost[2];
    Biquad monoLP[2], monoHP[2], monoLP2[2], monoHP2[2];
    OnePoleLP wetDcLP[2];
    float prevAnalogX[2] = { 0.0f, 0.0f };
    float prevHarmonicX[2] = { 0.0f, 0.0f };
    float harmonicScaleSm = 0.5f;

    void prepare (double sr)
    {
        rack.prepare (sr); synth.prepare (sr);
        const float cs = (float) (1.0 - std::exp (-2.0 / (0.020 * sr)));
        Biquad* all[] = { &eqLow[0], &eqLow[1], &eqMid[0], &eqMid[1],
            &eqHigh[0], &eqHigh[1], &hpPost[0], &hpPost[1],
            &lpPost[0], &lpPost[1], &monoLP[0], &monoLP[1],
            &monoHP[0], &monoHP[1], &monoLP2[0], &monoLP2[1],
            &monoHP2[0], &monoHP2[1] };
        for (auto* b : all) { b->clear(); b->coeffSmooth = cs; b->snapNext = true; }
        for (int ch = 0; ch < 2; ++ch)
        { wetDcLP[ch].clear(); wetDcLP[ch].setFreq (15.0f, sr); }
        prevAnalogX[0] = prevAnalogX[1] = 0.0f;
        prevHarmonicX[0] = prevHarmonicX[1] = 0.0f;
        harmonicScaleSm = 0.5f;
    }
    void clear() noexcept
    {
        rack.clear(); synth.clear();
        Biquad* all[] = { &eqLow[0], &eqLow[1], &eqMid[0], &eqMid[1],
            &eqHigh[0], &eqHigh[1], &hpPost[0], &hpPost[1],
            &lpPost[0], &lpPost[1], &monoLP[0], &monoLP[1],
            &monoHP[0], &monoHP[1], &monoLP2[0], &monoLP2[1],
            &monoHP2[0], &monoHP2[1] };
        for (auto* b : all) b->clear();
        for (int ch = 0; ch < 2; ++ch) wetDcLP[ch].clear();
        prevAnalogX[0] = prevAnalogX[1] = 0.0f;
        prevHarmonicX[0] = prevHarmonicX[1] = 0.0f;
        harmonicScaleSm = 0.5f;
    }
    void copyStateFrom (const WetTail& o) noexcept
    {
        rack.copyStateFrom (o.rack); synth.copyStateFrom (o.synth);
        for (int ch = 0; ch < 2; ++ch)
        {
            eqLow[ch] = o.eqLow[ch]; eqMid[ch] = o.eqMid[ch];
            eqHigh[ch] = o.eqHigh[ch]; hpPost[ch] = o.hpPost[ch];
            lpPost[ch] = o.lpPost[ch]; monoLP[ch] = o.monoLP[ch];
            monoHP[ch] = o.monoHP[ch]; monoLP2[ch] = o.monoLP2[ch];
            monoHP2[ch] = o.monoHP2[ch]; wetDcLP[ch] = o.wetDcLP[ch];
            prevAnalogX[ch] = o.prevAnalogX[ch];
            prevHarmonicX[ch] = o.prevHarmonicX[ch];
        }
        harmonicScaleSm = o.harmonicScaleSm;
    }
    void process (float& wetL, float& wetR,
                  const float rackAmt[8], const float rackFade[8],
                  const float rackRate[8], float rackPlacement,
                  const float synthAmt[8], const float synthFade[8],
                  const float synthRate[8],
                  float width, float monoBelow, float monoMix,
                  float analog, float harmonicAmt, float wetEnv,
                  double sr) noexcept
    {
        rack.process (wetL, wetR, rackAmt, rackFade, rackRate, rackPlacement);
        synth.process (wetL, wetR, synthAmt, synthFade, synthRate);
        wetL = eqLow[0].process (wetL); wetL = eqMid[0].process (wetL);
        wetL = eqHigh[0].process (wetL);
        wetR = eqLow[1].process (wetR); wetR = eqMid[1].process (wetR);
        wetR = eqHigh[1].process (wetR);
        wetL = hpPost[0].process (wetL); wetL = lpPost[0].process (wetL);
        wetR = hpPost[1].process (wetR); wetR = lpPost[1].process (wetR);

        const float mid = 0.5f * (wetL + wetR);
        const float side = 0.5f * (wetL - wetR) * width;
        wetL = mid + side; wetR = mid - side;
        if (width > 1.0f)
        {
            const float comp = std::sqrt (2.0f / (1.0f + width * width));
            wetL *= comp; wetR *= comp;
        }
        if (monoBelow > 1.0f)
        {
            const float lowL = monoLP2[0].process (monoLP[0].process (wetL));
            const float lowR = monoLP2[1].process (monoLP[1].process (wetR));
            const float highL = monoHP2[0].process (monoHP[0].process (wetL));
            const float highR = monoHP2[1].process (monoHP[1].process (wetR));
            const float lowMono = 0.5f * (lowL + lowR);
            wetL += monoMix * ((highL + lowMono) - wetL);
            wetR += monoMix * ((highR + lowMono) - wetR);
        }
        {
            auto analogAdaa = [] (float v, float prev) noexcept {
                auto F = [] (float u) noexcept {
                    const float au = std::fabs (u);
                    return au - std::log1p (au);
                };
                const float u = v * 0.7142857f, pu = prev * 0.7142857f;
                const float d = u - pu;
                const float sc = std::fabs (d) < 1.0e-6f
                    ? softClip (0.5f * (u + pu))
                    : (F (u) - F (pu)) / d;
                return 1.4f * sc;
            };
            const float inL = wetL, inR = wetR;
            if (analog > 0.0001f)
            {
                wetL += analog * (analogAdaa (inL, prevAnalogX[0]) - inL);
                wetR += analog * (analogAdaa (inR, prevAnalogX[1]) - inR);
            }
            prevAnalogX[0] = inL; prevAnalogX[1] = inR;
        }
        if (harmonicAmt <= 0.0001f)
        { prevHarmonicX[0] = wetL; prevHarmonicX[1] = wetR; }
        if (harmonicAmt > 0.0001f)
        {
            const float autoTarget = clampf (0.30f / (wetEnv + 0.10f),
                                             0.15f, 1.0f);
            harmonicScaleSm += (float) (1.0 - std::exp (-1.0 / (0.080 * sr)))
                             * (autoTarget - harmonicScaleSm);
            const float amount = harmonicAmt * harmonicScaleSm;
            const float k = 1.0f + 2.5f * amount;
            const float mix = 0.28f * amount;
            const float norm = 1.0f / std::tanh (k);
            auto harmAdaa = [k, norm] (float v, float prev) noexcept {
                const float d = v - prev;
                if (std::fabs (d) < 1.0e-5f)
                    return std::tanh (k * 0.5f * (v + prev)) * norm;
                return (AdaaDrive::logCosh (k * v) - AdaaDrive::logCosh (k * prev))
                       / (k * d) * norm;
            };
            const float inL = wetL, inR = wetR;
            wetL += mix * (harmAdaa (inL, prevHarmonicX[0]) - inL);
            wetR += mix * (harmAdaa (inR, prevHarmonicX[1]) - inR);
            prevHarmonicX[0] = inL; prevHarmonicX[1] = inR;
        }
        {
            const float dcL = wetDcLP[0].process (wetL);
            const float dcR = wetDcLP[1].process (wetR);
            const float b = std::max (analog, harmonicAmt);
            wetL -= b * dcL; wetR -= b * dcR;
        }
    }
};

struct ModeSpec
{
    int engine;         // 0 FDN, 1 plate, 2 spring
    float delayScale;   // multiplies the engine delay set
    float rtMult;       // multiplies the Decay RT60
    float dampOffset;   // added to the bipolar damping control
    float earlyScale;   // early-reflection tap-time scale
    float earlyGain;    // early-reflection level trim
    float wetGain;      // engine output trim
};
inline const ModeSpec& modeSpec (int mode) noexcept
{
    static const ModeSpec specs[11] = {
        // eng  delay  rt    damp  earlyT earlyG wet
        { 0,    1.00f, 1.0f,  0.00f, 1.0f, 1.0f, 1.00f }, // 0 Space
        { 0,    1.35f, 1.6f, -0.15f, 1.6f, 0.8f, 1.00f }, // 1 Hall Long
        { 2,    1.00f, 0.35f, 0.00f, 0.5f, 0.5f, 1.00f }, // 2 Spring
        { 0,    0.55f, 0.6f,  0.00f, 0.6f, 1.3f, 1.00f }, // 3 Room
        { 0,    0.80f, 0.8f, -0.05f, 0.9f, 1.1f, 1.00f }, // 4 Chamber
        { 1,    1.00f, 1.0f,  0.10f, 0.7f, 0.7f, 1.00f }, // 5 Plate
        { 0,    1.60f, 2.2f, -0.15f, 2.0f, 0.7f, 1.00f }, // 6 Cathedral (dark from size/early scale; a deeper damping offset capped RT60 near 8 s, measured 2026-12-22)
        { 0,    0.45f, 0.35f, 0.05f, 0.5f, 1.6f, 0.90f }, // 7 Ambience
        { 0,    0.90f, 0.8f,  0.00f, 0.8f, 1.2f, 1.05f }, // 8 Gated
        { 0,    1.10f, 1.2f,  0.10f, 1.0f, 0.8f, 0.95f }, // 9 Shimmer
        { 0,    1.00f, 1.0f,  0.00f, 1.0f, 0.6f, 1.00f }, // 10 Freeze (rt -> inf)
    };
    return specs[(size_t) clampf ((float) mode, 0.0f, 10.0f)];
}

//==============================================================================
// One reverb engine voice (FDN + plate + spring + early reflections).
// Two voices exist so mode switches crossfade; only the active voice (and
// the fading-in voice during a 60 ms switch) runs per sample.
struct Engine
{
    double sr = 48000.0;
    int mode = 0;

    // Input diffusion (Schroeder allpasses), stereo-offset.
    Allpass diffuser[2][4];
    // Early reflections: one tapped delay per channel.
    DelayLine earlyDelay[2];
    // FDN.
    DelayLine fdn[8];
    OnePoleLP fdnDampLP[8];
    OnePoleLP fdnDampHPstate[8]; // LP whose output is subtracted = HP
    double lfoPhase[8] = {};
    PitchUp shimmer;
    OnePoleLP shimmerLP;
    float shimmerInject = 0.0f;
    // Plate (Dattorro figure-eight tank).
    Allpass plateIn[4];
    Allpass plateDiff1[2], plateDiff2[2];
    DelayLine plateDelay1[2], plateDelay2[2];
    OnePoleLP plateDamp[2];
    OnePoleLP plateDampHP[2]; // LP subtracted = LF thinning (positive damping)
    float plateTank[2] = { 0.0f, 0.0f }; // cross-coupled loop state
    double plateLfo = 0.0;
    // Spring: dispersive allpass chain inside each feedback loop.
    Allpass springChain[2][16];
    DelayLine springDelay[2];
    OnePoleLP springDamp[2];
    OnePoleLP springDampHP[2]; // LP subtracted = LF thinning (positive damping)
    // Gated envelope.
    float gateGain = 0.0f, gateMid = 0.0f;
    int gateHold = 0;
    // Cached FDN coefficients (see processFdn).
    float cacheRt = -1.0f, cacheSize = -1.0f, cacheDamp = 99.0f;
    bool cacheFreeze = false;
    float cacheGains[8] = {}, cacheTauSamples[8] = {}, cacheWobble[8] = {};
    float appliedTau[8] = {}, appliedGainState[8] = {}; // glided, no steps
    std::uint64_t sampleCounter = 0;
    // Cached plate/spring coefficients.
    float cachePlateKey = -1.0f, cachePlateDecay = 0.0f, cachePlateMod = 0.0f;
    float cacheSpringKey = -1.0f, cacheSpringG[2] = {};
    float springChainSamples[2][16] = {};

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int ms = (int) std::lround (sr * 0.001);
        for (int ch = 0; ch < 2; ++ch)
        {
            for (auto& ap : diffuser[ch]) ap.prepare (16 * ms);
            earlyDelay[ch].prepare (400 * ms);
            springDelay[ch].prepare (220 * ms);
            for (int i = 0; i < 16; ++i)
            {
                springChain[ch][i].prepare (10 * ms);
                const float chainMs = 3.6f * std::pow (0.82f, (float) i)
                                      * (ch == 1 ? 1.07f : 1.0f);
                // Integer chain delays: a fractional cubic read in
                // each of 16 allpasses compounded HF loss every
                // recirculation; integer delays keep each allpass
                // lossless, as a spring's dispersion should be.
                springChainSamples[ch][i] =
                    std::max (2.0f, std::round ((float) (sr * chainMs * 0.001)));
            }
            plateDelay1[ch].prepare ((int) std::lround (sr * 0.30));
            plateDelay2[ch].prepare ((int) std::lround (sr * 0.26));
            plateDiff1[ch].prepare ((int) std::lround (sr * 0.08));
            plateDiff2[ch].prepare ((int) std::lround (sr * 0.16));
        }
        for (auto& d : fdn) d.prepare ((int) std::lround (sr * 0.65));
        for (auto& ap : plateIn) ap.prepare ((int) std::lround (sr * 0.03));
        shimmer.prepare (sr);
        shimmerLP.setFreq (6500.0f, sr);
        clear();
    }
    void clear() noexcept
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            for (auto& ap : diffuser[ch]) ap.clear();
            earlyDelay[ch].clear();
            springDelay[ch].clear();
            springDamp[ch].clear(); springDampHP[ch].clear();
            for (auto& ap : springChain[ch]) ap.clear();
            plateDelay1[ch].clear(); plateDelay2[ch].clear();
            plateDiff1[ch].clear(); plateDiff2[ch].clear();
            plateDamp[ch].clear(); plateDampHP[ch].clear();
            plateTank[ch] = 0.0f;
        }
        for (int i = 0; i < 8; ++i)
        {
            fdn[i].clear(); fdnDampLP[i].clear(); fdnDampHPstate[i].clear();
            lfoPhase[i] = i * 0.125;
        }
        for (auto& ap : plateIn) ap.clear();
        shimmer.clear(); shimmerLP.clear(); shimmerInject = 0.0f;
        gateGain = gateMid = 0.0f; gateHold = 0; plateLfo = 0.0;
        cacheRt = -1.0f; cachePlateKey = -1.0f; cacheSpringKey = -1.0f;
    }
    void setMode (int m) noexcept { mode = m; clear(); }

    // Smoothed control values for one sample, computed by the owner.
    struct Controls
    {
        float rt60;       // effective seconds (mode multiplier applied)
        float sizeScale;  // 0.35..1.8
        float damping;    // -1..1 (mode offset applied)
        float diffusion;  // 0..1
        float earlyLate;  // 0..1
        float wobble = 1.0f; // card modulation character multiplier
        float freezeAmt = 0.0f; // 0..1 ramped Freeze (never a hard flip)
        float inputEnv;   // dry envelope, for the gate
    };

    void process (float inL, float inR, float& outL, float& outR,
                  const Controls& c) noexcept
    {
        const ModeSpec& spec = modeSpec (mode);
        // --- input diffusion -------------------------------------------
        static const float diffMs[4] = { 4.7f, 3.1f, 2.3f, 1.7f };
        static const float diffGain[4] = { 0.70f, 0.65f, 0.60f, 0.55f };
        float diffused[2] = { inL, inR };
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < 4; ++s)
            {
                diffuser[ch][s].gain = diffGain[s] * (0.25f + 0.75f * c.diffusion);
                const float ms = diffMs[s] * (ch == 1 ? 1.13f : 1.0f)
                                 * (0.6f + 0.4f * c.sizeScale);
                diffused[ch] = diffuser[ch][s].process (
                    diffused[ch], std::max (2.0f, (float) (sr * ms * 0.001)));
            }

        // --- early reflections (tapped delay, scaled by Size) ----------
        static const float tapMs[12] = { 5, 9, 13, 19, 27, 35,
                                         43, 53, 67, 79, 89, 97 };
        float early[2] = { 0.0f, 0.0f };
        for (int ch = 0; ch < 2; ++ch)
        {
            earlyDelay[ch].write (ch == 0 ? inL : inR);
            float sum = 0.0f;
            for (int t = 0; t < 12; ++t)
            {
                const float ms = tapMs[t] * spec.earlyScale * c.sizeScale
                                 * (ch == 1 ? 1.07f : 1.0f);
                static const float tapGain[12] = {
                    0.550f, -0.343f, 0.335f, -0.209f, 0.204f, -0.127f,
                    0.124f, -0.077f, 0.075f, -0.047f, 0.046f, -0.029f };
                const float g = tapGain[t];
                sum += g * earlyDelay[ch].read ((float) (sr * ms * 0.001));
            }
            early[ch] = sum * 0.34f * spec.earlyGain;
        }

        // --- late engine ------------------------------------------------
        float late[2] = { 0.0f, 0.0f };
        if (spec.engine == 1)
            processPlate (diffused[0], diffused[1], late, c, spec);
        else if (spec.engine == 2)
            processSpring (diffused[0], diffused[1], late, c, spec);
        else
            processFdn (diffused[0], diffused[1], late, c, spec);

        const float earlyGain = c.earlyLate * 1.2f;
        const float lateGain = 1.0f - 0.4f * c.earlyLate;
        // Wet trim calibrated so wet-only programme sits near dry
        // level (audit 2026-12-21: was +3 dB hot, peaks over 0 dBFS).
        outL = (early[0] * earlyGain + late[0] * lateGain) * spec.wetGain * 0.72f;
        outR = (early[1] * earlyGain + late[1] * lateGain) * spec.wetGain * 0.72f;

        // --- gated tail envelope ---------------------------------------
        if (mode == 8)
        {
            if (c.inputEnv > 0.03f) // ~-30 dBFS transient trigger
                gateHold = (int) (sr * std::min (0.45f, 0.12f + 0.10f * c.rt60));
            float target = 0.0f;
            if (gateHold > 0) { --gateHold; target = 1.0f; }
            const float coeff = (target > gateGain)
                ? (float) (1.0 - std::exp (-2.0 / (0.004 * sr)))   // 4 ms attack, 2-pole
                : (float) (1.0 - std::exp (-2.0 / (0.045 * sr)));  // 45 ms release
            gateMid += coeff * (target - gateMid);
            gateGain += coeff * (gateMid - gateGain);
            outL *= gateGain; outR *= gateGain;
        }
    }

    void processFdn (float inL, float inR, float late[2],
                     const Controls& c, const ModeSpec& spec) noexcept
    {
        // Mutually-prime-ish line lengths; Size and mode scale the whole set.
        static const float baseMs[8] = { 31.7f, 37.3f, 41.9f, 47.3f,
                                         53.9f, 59.3f, 67.1f, 73.7f };
        const float frz = clampf (c.freezeAmt, 0.0f, 1.0f);
        const bool shimmerMode = (mode == 9);
        // Bipolar damping as a shelf blend, exactly neutral at 0: negative
        // blends in an in-loop lowpass (HF dies first), positive subtracts
        // an in-loop lowpass (LF thins out). A plain in-loop one-pole at
        // any finite corner would shorten the measured RT60 even at the
        // neutral setting, because the loop recirculates ~20x/second.
        const float damp = clampf (c.damping, -1.0f, 1.0f);
        const float dampNeg = std::max (0.0f, -damp);
        const float dampPos = std::max (0.0f, damp);

        // Gains / delay lengths / damping coefficients are cached and only
        // recomputed when a smoothed control has actually moved, so static
        // renders pay no per-sample transcendentals. The check is per
        // sample (not per block), preserving block-size invariance.
        if (std::fabs (c.rt60 - cacheRt) > 0.0005f * c.rt60
            || std::fabs (c.sizeScale - cacheSize) > 0.0002f
            || std::fabs (damp - cacheDamp) > 0.0005f)
        {
            cacheRt = c.rt60; cacheSize = c.sizeScale;
            cacheDamp = damp;
            const float lpFreq = 9000.0f * std::pow (700.0f / 9000.0f, dampNeg);
            const float hpLpFreq = 160.0f * std::pow (700.0f / 160.0f, dampPos);
            for (int i = 0; i < 8; ++i)
            {
                const float tau = baseMs[i] * spec.delayScale * c.sizeScale * 0.001f;
                cacheTauSamples[i] = (float) (sr * tau);
                // Per-line RT60 gain (Jot & Chaigne): -60 dB after rt60 s.
                // Shimmer's octave-up injection returns energy to the
                // tank every recirculation, so its loop gain is
                // compensated down (measured: uncompensated Shimmer
                // RT60 read 1.34/4.69/9.07 s at Decay 0.8/2.8/6.0
                // against the 0.96/3.36/7.20 s panel target).
                const float shimmerComp = shimmerMode ? 0.76f : 1.0f;
                // Damping-blend loss is a fixed dB/second floor (the
                // blend removes a roughly constant fraction per
                // recirculation), not a fraction of the RT60 rate, so
                // it is compensated additively: loop rate = panel rate
                // minus estimated blend loss. The old multiplicative
                // calibration matched mid Decay but capped every FDN
                // mode near 8-10 s at long Decay (Cathedral measured
                // 8.17 s at Decay 6.0 against the 13.20 s panel).
                // Loss estimate fitted across modes/decays 2026-12-22;
                // the loop rate is floored above zero so the per-line
                // gain never exceeds unity and the tank cannot run
                // away in a band where the blend loss is small.
                // The surviving spectrum darkens as the tail runs,
                // so the effective loss rate falls at long RT60;
                // the /(1+rt/12) term is that measured fall-off.
                const float blendLossDbPerSec = 14.5f
                    * (0.08f + 0.92f * dampNeg)
                    / std::max (0.05f, spec.delayScale * c.sizeScale)
                    / (1.0f + c.rt60 / 12.0f);
                const float panelRate = 60.0f
                    / std::max (0.05f, c.rt60 * shimmerComp);
                const float loopRate = std::max (0.30f,
                                                  panelRate - blendLossDbPerSec);
                cacheGains[i] = std::pow (10.0f, -loopRate * tau / 20.0f);
                fdnDampLP[i].setFreq (lpFreq, sr);
                fdnDampHPstate[i].setFreq (hpLpFreq, sr);
            }
        }
        // Delay wobble (Lexicon tradition, breaks up metallic modes) is
        // refreshed every 16 samples; phases advance per sample.
        if ((++sampleCounter & 15) == 0)
            for (int i = 0; i < 8; ++i)
                cacheWobble[i] = std::sin (6.283185307179586f * (float) lfoPhase[i])
                                 * (float) (sr * 0.00035);
        float delayed[8];
        for (int i = 0; i < 8; ++i)
        {
            lfoPhase[i] += (0.11 + 0.023 * i) / sr;
            if (lfoPhase[i] >= 1.0) lfoPhase[i] -= 1.0;
            // Freeze reads at an exact integer delay with no wobble:
            // a fractional cubic-interpolated read is a lowpass whose
            // HF loss compounds every recirculation and was the
            // remaining bleed in the held tail (measured programme
            // slope -0.13 dB/s). An integer read is lossless, so the
            // Hadamard loop holds its spectrum as well as its level.
            // Applied delay length glides to the cached target:
            // the cache recomputes in steps as Size/card glides,
            // and a stepped read position is a click.
            if (appliedTau[i] == 0.0f) appliedTau[i] = cacheTauSamples[i];
            appliedTau[i] += 0.0014f * (cacheTauSamples[i] - appliedTau[i]);
            const float wobRead = fdn[i].readCubic (std::max (2.0f,
                appliedTau[i] + cacheWobble[i] * c.wobble
                                         * (0.3f + 0.7f * c.diffusion)));
            if (frz <= 0.0f)
                delayed[i] = wobRead;
            else
            {
                // Freeze reads at an exact integer delay (lossless);
                // crossfade the read itself as Freeze ramps in.
                const float intRead = fdn[i].readCubic (std::max (2.0f,
                    std::round (appliedTau[i])));
                delayed[i] = wobRead + frz * (intRead - wobRead);
            }
        }
        // Loop gains ramp to unity (log domain) as Freeze engages:
        // the old instant flip to gain 1 + input cut was a measured
        // 0.06 one-sample jump. Settled Freeze is exactly unity.
        float appliedGains[8];
        for (int i = 0; i < 8; ++i)
        {
            const float targetGain = frz <= 0.0f ? cacheGains[i]
                : std::pow (cacheGains[i], 1.0f - frz);
            if (appliedGainState[i] == 0.0f) appliedGainState[i] = targetGain;
            appliedGainState[i] += 0.0014f * (targetGain - appliedGainState[i]);
            appliedGains[i] = appliedGainState[i];
        }
        const float* gains = appliedGains;

        // Normalised Hadamard feedback matrix (lossless: H*H^T = I), so the
        // only loop losses are the RT60 gains and damping filters.
        float mixed[8];
        for (int i = 0; i < 8; ++i)
        {
            float sum = 0.0f;
            for (int j = 0; j < 8; ++j)
            {
                // Sylvester Hadamard sign: parity of bitwise AND.
                const int v = i & j;
                const int bits = ((v >> 2) ^ (v >> 1) ^ v) & 1; // parity
                sum += (bits ? -1.0f : 1.0f) * gains[j] * delayed[j];
            }
            mixed[i] = sum * 0.353553390593f; // 1/sqrt(8)
        }

        // Stereo injection / extraction sign patterns decorrelate the ears.
        static const float inSignL[8]  = { 1, 1, 1, 1, -1, -1, -1, -1 };
        static const float inSignR[8]  = { 1, -1, 1, -1, 1, -1, 1, -1 };
        static const float outSignL[8] = { 1, -1, -1, 1, 1, -1, -1, 1 };
        static const float outSignR[8] = { 1, 1, -1, -1, -1, -1, 1, 1 };
        const float inputGain = 0.55f * std::pow (0.05f / 0.55f, frz);
        float outAccL = 0.0f, outAccR = 0.0f;
        for (int i = 0; i < 8; ++i)
        {
            float fb = mixed[i];
            // Frequency-dependent decay is always present (Jot &
            // Chaigne): a real room's lows and highs die faster
            // than its mids. Audit found LF ringing 20-37 s at
            // neutral damping without the baseline terms.
            // Freeze holds energy: the always-on frequency-decay blends
            // and the soft limiter were measured draining the frozen
            // tail by about 5 dB per second, so in Freeze the blends
            // follow only the user's explicit damping and the limiter
            // engages only above 0.95, leaving the held tail lossless.
            const float negBlend = (1.0f - frz) * (0.08f + 0.92f * dampNeg);
            const float posBlend = (1.0f - frz) * (0.12f + 0.88f * dampPos);
            fb += negBlend * (fdnDampLP[i].process (fb) - fb);
            fb -= posBlend * fdnDampHPstate[i].process (fb);
            if (frz > 0.0f && std::fabs (fb) > 1.6f)
            {
                // Safety limiter only, blended in with Freeze.
                const float lim = (fb > 0.0f ? 1.0f : -1.0f)
                    * (1.6f + 0.4f * softClip ((std::fabs (fb) - 1.6f) * 2.5f));
                fb += frz * (lim - fb);
            }
            else if (shimmerMode && frz <= 0.0f)
                fb = 1.6f * softClip (fb * 0.625f); // safety limiter, unity small-signal
            const float inject = inputGain * 0.5f
                * (inSignL[i] * inL + inSignR[i] * inR)
                + (shimmerMode ? shimmerInject * 0.25f * inSignL[i] : 0.0f);
            fdn[i].write (flushDenormal (sanitizeFinite (fb + inject)));
            outAccL += outSignL[i] * delayed[i];
            outAccR += outSignR[i] * delayed[i];
        }
        late[0] = outAccL * 0.58f;
        late[1] = outAccR * 0.58f;

        if (shimmerMode)
        {
            // Octave-up copy of the tail, lowpassed and fed back into the
            // tank so each recirculation climbs another octave and fades.
            if (shimmerLP.a == 0.0f) shimmerLP.setFreq (6500.0f, sr);
            shimmerInject = shimmerLP.process (shimmer.process (0.5f * (late[0] + late[1])));
        }
    }

    void processPlate (float inL, float inR, float late[2],
                       const Controls& c, const ModeSpec& spec) noexcept
    {
        // Dattorro (1997) published lengths at 29.761 kHz, scaled to host
        // rate and mildly by Size. Bandwidth/damping follow the paper's
        // structure; decay gain is derived from the Decay RT60 instead of
        // the paper's fixed decay knob.
        // Short Decay also shortens the tank itself: at Decay 0.8 s
        // RT60 measured 1.05 s, and cutting feedback gain alone
        // floored at 0.90 s -- the tank's minimum circulation and
        // build-up time. Scaling the lengths down at short RT60,
        // fading to unity by Decay 2.8 s, compresses that build-up
        // (with the gain trim below, 0.79 s measured); long Decay
        // is unchanged.
        const float shortScale = 0.55f + 0.45f
            * std::tanh (std::max (0.05f, c.rt60) / 1.0f);
        const float scale = (float) (sr / 29761.0) * (0.75f + 0.25f * c.sizeScale)
                            * shortScale;
        auto len = [scale] (float samplesAt29761) {
            return std::max (2.0f, samplesAt29761 * scale);
        };
        static const float inLen[4] = { 142, 107, 379, 277 };
        static const float inGain[4] = { 0.75f, 0.75f, 0.625f, 0.625f };
        float x = 0.5f * (inL + inR);
        // Input bandwidth lowpass (paper: 0.9995-ish coefficient family);
        // bipolar damping moves the corner.
        const float damp = clampf (c.damping, -1.0f, 1.0f);
        const float dampNeg = std::max (0.0f, -damp);
        const float dampPos = std::max (0.0f, damp);
        for (int s = 0; s < 4; ++s)
        {
            plateIn[s].gain = inGain[s] * (0.55f + 0.45f * c.diffusion);
            x = plateIn[s].process (x, len (inLen[s]));
        }
        // Tank loop time ~ (4453+3720)/29761 = 0.275 s per side.
        const float plateKey = c.rt60 * 10.0f + c.sizeScale + damp;
        if (std::fabs (plateKey - cachePlateKey) > 0.001f)
        {
            cachePlateKey = plateKey;
            // Short-Decay trim: the tank's minimum circulation set
            // a floor (measured 1.05 s at the 0.80 s Decay target).
            // The effective loop time in the gain law is stretched
            // at short RT60 only, fading out by Decay 2.8 s so the
            // long-Decay character is unchanged.
            const float shortTrim = 1.0f + 5.0f
                * std::exp (-std::max (0.05f, c.rt60) / 0.55f);
            const float loopSeconds = 0.360f * (0.75f + 0.25f * c.sizeScale)
                                      * shortScale * shortTrim; // incl. diffusers; calibrated
            cachePlateDecay = clampf (
                std::pow (10.0f, -3.0f * loopSeconds / std::max (0.05f, c.rt60)),
                0.0f, 0.9995f);
            const float bwFreq = 14000.0f * std::pow (900.0f / 14000.0f, dampNeg);
            plateDamp[0].setFreq (bwFreq, sr);
            plateDamp[1].setFreq (bwFreq, sr);
            const float hpLpFreq = 160.0f * std::pow (700.0f / 160.0f, dampPos);
            plateDampHP[0].setFreq (hpLpFreq, sr);
            plateDampHP[1].setFreq (hpLpFreq, sr);
        }
        const float frz = clampf (c.freezeAmt, 0.0f, 1.0f);
        const float decayGain = 1.0f - (1.0f - cachePlateDecay)
                                         * std::pow (0.02f, frz);
        plateLfo += 1.0 / sr;
        if (plateLfo >= 1.0) plateLfo -= 1.0;
        if ((++sampleCounter & 15) == 0)
            cachePlateMod = std::sin (6.283185307179586f * (float) plateLfo) * 16.0f;
        const float mod = cachePlateMod * scale * c.wobble * (0.3f + 0.7f * c.diffusion);

        float tankOut[2];
        for (int side = 0; side < 2; ++side)
        {
            // Figure-eight: each side is fed by the other side's output.
            float s = x * (1.0f - 0.9f * frz) + decayGain * plateTank[1 - side];
            plateDiff1[side].gain = 0.70f;
            s = plateDiff1[side].process (s, len (side == 0 ? 672.0f : 908.0f)
                                              + (side == 0 ? mod : -mod));
            plateDelay1[side].write (s);
            s = plateDelay1[side].read (len (side == 0 ? 4453.0f : 4217.0f));
            s += (0.10f + 0.90f * dampNeg) * (plateDamp[side].process (s) - s);
            // Positive damping thins the lows in the tank, the same
            // bipolar shelf the FDN uses; it was previously ignored
            // on Plate. Blend is zero at neutral and below, so the
            // approved default (negative effective damping) is exact.
            s -= dampPos * (0.35f + 0.65f * dampPos)
                 * plateDampHP[side].process (s);
            plateDiff2[side].gain = 0.50f;
            s = plateDiff2[side].process (s, len (side == 0 ? 1800.0f : 2656.0f));
            plateDelay2[side].write (s);
            tankOut[side] = plateDelay2[side].read (len (side == 0 ? 3720.0f : 3163.0f));
        }
        plateTank[0] = flushDenormal (sanitizeFinite (tankOut[0]));
        plateTank[1] = flushDenormal (sanitizeFinite (tankOut[1]));

        // Output taps (paper's tap positions, opposite-side reads).
        auto tap = [&] (int side, float pos) {
            return plateDelay2[side].read (len (pos));
        };
        late[0] = 0.85f * (tap (1, 266) + tap (1, 2974) - tap (0, 1913)
                          + tap (0, 1996) - tap (1, 1990) - tap (1, 187) - tap (0, 1066));
        late[1] = 0.85f * (tap (0, 353) + tap (0, 3627) - tap (1, 1228)
                          + tap (1, 2673) - tap (0, 2111) - tap (0, 335) - tap (1, 121));
        (void) spec;
    }

    void processSpring (float inL, float inR, float late[2],
                        const Controls& c, const ModeSpec& spec) noexcept
    {
        // Two detuned springs. Each loop: dispersive allpass chain (delay
        // decreases with frequency, so highs arrive first — the spring
        // chirp) inside a feedback delay whose gain follows the RT60.
        const float damp = clampf (c.damping, -1.0f, 1.0f);
        const float dampNeg = std::max (0.0f, -damp);
        const float dampPos = std::max (0.0f, damp);
        const float springMs[2] = { 43.0f, 57.0f };
        const float springKey = c.rt60 * 10.0f + c.sizeScale + damp;
        if (std::fabs (springKey - cacheSpringKey) > 0.001f)
        {
            cacheSpringKey = springKey;
            // HF damping reduced: the top octave decayed in 0.74 s
            // against ~1.17 s mids. A higher corner and a gentler
            // blend (below) keep the spring chirp without the
            // blanket over the top octave.
            const float lpFreq = 14000.0f * std::pow (900.0f / 14000.0f, dampNeg);
            springDamp[0].setFreq (lpFreq, sr);
            springDamp[1].setFreq (lpFreq, sr);
            const float hpLpFreq = 160.0f * std::pow (700.0f / 160.0f, dampPos);
            springDampHP[0].setFreq (hpLpFreq, sr);
            springDampHP[1].setFreq (hpLpFreq, sr);
            for (int ch = 0; ch < 2; ++ch)
            {
                const float loopMs = springMs[ch] * spec.delayScale
                                     * (0.55f + 0.45f * c.sizeScale) + 20.0f; // +chain/damping loss, calibrated
                cacheSpringG[ch] = clampf (std::pow (10.0f,
                    -3.0f * loopMs * 0.001f / std::max (0.05f, c.rt60)),
                    0.0f, 0.985f);
            }
        }
        const float inMono = 0.5f * (inL + inR);
        float out[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            const float loopMs = springMs[ch] * spec.delayScale
                                 * (0.55f + 0.45f * c.sizeScale);
            const float frz = clampf (c.freezeAmt, 0.0f, 1.0f);
            const float g = 1.0f - (1.0f - cacheSpringG[ch])
                                     * std::pow (0.05f, frz);
            // Cubic read: the linear read's HF loss compounded
            // every recirculation and shortened the top octave.
            float s = springDelay[ch].readCubic ((float) (sr * loopMs * 0.001));
            s += (0.02f + 0.55f * dampNeg) * (springDamp[ch].process (s) - s);
            // Positive damping thins the lows (was ignored on Spring).
            s -= dampPos * (0.35f + 0.65f * dampPos)
                 * springDampHP[ch].process (s);
            // Dispersive chain in the loop: each recirculation chirps more.
            for (int i = 0; i < 16; ++i)
            {
                springChain[ch][i].gain = 0.55f;
                s = springChain[ch][i].process (s, springChainSamples[ch][i]);
            }
            s = 1.6f * softClip (s * 0.625f); // keep the twang bounded
            springDelay[ch].write (flushDenormal (sanitizeFinite (inMono * 0.8f * (1.0f - 0.9f * frz) + g * s)));
            out[ch] = s;
        }
        // Springs are near-mono: cross-mix so the tail sits in the middle
        // with a little movement, like a real tank picked up in stereo.
        // Level trim re-verified after the HF-decay fix, which
        // raised steady wet level by ~1.3 dB: scaled back so Spring
        // sits where it did against the other modes.
        late[0] = 1.00f * out[0] + 0.33f * out[1];
        late[1] = 1.00f * out[1] + 0.33f * out[0];
    }
};

//==============================================================================
// Startup light-on chime (Gary, 2026-12-23): he liked the light
// turning-on sound at the start of the power-on video -- an opening
// A-minor chord (110 / 220 / 261.63 / 329.63 Hz) through Leylines
// while the dial lights flashed -- and asked for it tested and
// playing at startup. This is that harmonic character as a gentle
// one-shot synth: the same A-minor partials with quiet upper
// octaves, a soft raised-cosine swell as the panel illuminates,
// and a smooth exponential decay to exact zero. It is summed at
// the processor output, never fed into the reverb, so it cannot
// change parameters, the tail, or the approved sound after it
// decays; the processor arms it once per instance from the first
// editor power-on (see PluginProcessor), so session load, state
// restore, bypass and offline bounce never sound it. Level is
// deliberately restrained (peak about -30 dBFS): a light turning
// on, not an instrument, because a reverb that announces itself
// loudly on every insert would wear out its welcome in a session.
struct StartupChime
{
    void prepare (double sampleRate) noexcept { sr = sampleRate; }
    void trigger() noexcept { pos = 0.0; playing = true; }
    bool isPlaying() const noexcept { return playing; }

    // One mono sample; exact 0 before trigger and after decay.
    float next() noexcept
    {
        if (! playing)
            return 0.0f;
        const double t = pos;
        pos += 1.0 / sr;
        if (t >= totalSeconds)
        {
            playing = false;
            return 0.0f;
        }
        // Raised-cosine swell to the illumination peak, then
        // exponential decay, then a raised-cosine end fade so
        // the last sample meets silence with zero slope.
        double env;
        if (t < attackSeconds)
            env = 0.5 - 0.5 * std::cos (3.141592653589793 * t / attackSeconds);
        else
            env = std::exp (-(t - attackSeconds) / decayTau);
        if (t > totalSeconds - endFadeSeconds)
        {
            const double x = (t - (totalSeconds - endFadeSeconds))
                             / endFadeSeconds;
            env *= 0.5 + 0.5 * std::cos (3.141592653589793 * x);
        }
        double s = 0.0;
        for (int i = 0; i < numPartials; ++i)
        {
            // Upper partials decay faster, as they did through
            // the Leylines tail: the chord darkens as it dies.
            const double tau = decayTau * std::pow (110.0 / freq[i], 0.35);
            const double pEnv = t < attackSeconds ? 1.0
                : std::exp (-(t - attackSeconds) / tau)
                      / std::exp (-(t - attackSeconds) / decayTau);
            s += gain[i] * pEnv
               * std::sin (6.283185307179586 * freq[i] * t);
        }
        return (float) (masterGain * env * s);
    }

    static constexpr double attackSeconds = 0.35;
    static constexpr double decayTau      = 0.65;
    static constexpr double endFadeSeconds = 0.30;
    static constexpr double totalSeconds  = 2.60;
    static constexpr double masterGain    = 0.016; // peak ~-30 dBFS

private:
    static constexpr int numPartials = 7;
    static constexpr double freq[numPartials] = {
        110.0, 220.0, 261.63, 329.63, 440.0, 523.25, 659.26 };
    static constexpr double gain[numPartials] = {
        1.00, 0.62, 0.50, 0.44, 0.26, 0.18, 0.14 };
    double sr = 48000.0;
    double pos = 0.0; // seconds since trigger (survives SR change)
    bool playing = false;
};

//==============================================================================
// Top-level SpaceMaid DSP. Owns the wet chain and two engine voices.
// Usage: prepare(sampleRate, maxBlock); setParams(p) once per block;
// processBlock(l, r, numSamples, numChannels) in place. No allocation,
// locking or waiting after prepare().
class SpaceMaidDSP
{
public:
    // Card sonic roles: the face card steers character around the
    // user's own controls. Every offset is bounded and applied to
    // smoother targets, so switching cards glides (no clicks) and
    // every knob still overrides from its own position.
    //  Nekral Catalyst: dark, driven, grainier, narrower, longer.
    //  Clean Chaos: clean, bright, dense smooth diffusion, tighter.
    //  All-State Leylines: wide side field, bigger, later, longer,
    //  stronger network drift in the tank modulation.
    static Params effective (const Params& p) noexcept
    {
        Params e = p;
        switch (p.cardRole)
        {
            case 1: // Clean Chaos
                e.damping   = clampf (p.damping + 0.18f, -1.0f, 1.0f);
                e.drive     = p.drive * 0.2f;
                e.diffusion = clampf (p.diffusion + 0.25f, 0.0f, 1.0f);
                e.earlyLate = clampf (p.earlyLate + 0.15f, 0.0f, 1.0f);
                e.decay     = p.decay * 0.90f;
                e.eqHigh    = clampf (p.eqHigh + 1.0f, -12.0f, 12.0f);
                e.width     = p.width * 0.95f;
                e.roleTrimDb = 5.4f;
                break;
            case 2: // All-State Leylines
                e.damping   = clampf (p.damping - 0.10f, -1.0f, 1.0f);
                e.drive     = p.drive * 0.6f;
                e.diffusion = clampf (p.diffusion + 0.10f, 0.0f, 1.0f);
                e.earlyLate = clampf (p.earlyLate - 0.20f, 0.0f, 1.0f);
                e.decay     = p.decay * 1.35f;
                e.size      = clampf (p.size + 0.20f, 0.0f, 1.0f);
                e.predelayMs = clampf (p.predelayMs + 12.0f, 0.0f, 250.0f);
                e.width     = p.width * 1.25f; // side field beyond unity
                e.roleTrimDb = 4.0f; // incl. width-power compensation offset
                break;
            default: // Nekral Catalyst
                e.damping   = clampf (p.damping - 0.32f, -1.0f, 1.0f);
                e.drive     = clampf (p.drive + 0.20f, 0.0f, 1.0f);
                e.diffusion = clampf (p.diffusion - 0.15f, 0.0f, 1.0f);
                e.earlyLate = clampf (p.earlyLate - 0.10f, 0.0f, 1.0f);
                e.decay     = p.decay * 1.15f;
                e.size      = clampf (p.size + 0.05f, 0.0f, 1.0f);
                e.eqLow     = clampf (p.eqLow + 1.5f, -12.0f, 12.0f);
                e.eqHigh    = clampf (p.eqHigh - 2.0f, -12.0f, 12.0f);
                e.width     = p.width * 0.85f;
                e.roleTrimDb = -1.5f;
                break;
        }
        if (p.cardFlip)
        {
            // Analog side: bandwidth closes, saturation and tank
            // drift rise, each card in its own vintage manner.
            switch (p.cardRole)
            {
                case 1: // Clean Chaos analog: BBD-style modulated diffusion
                    e.damping = clampf (e.damping - 0.25f, -1.0f, 1.0f);
                    e.diffusion = clampf (e.diffusion + 0.10f, 0.0f, 1.0f);
                    e.lpFreq = std::min (e.lpFreq, 9000.0f);
                    e.decay *= 1.05f;
                    break;
                case 2: // Leylines analog: vintage wide network
                    e.damping = clampf (e.damping - 0.20f, -1.0f, 1.0f);
                    e.lpFreq = std::min (e.lpFreq, 8000.0f);
                    e.decay *= 1.10f;
                    e.width *= 1.08f;
                    break;
                default: // Nekral analog: driven spring/plate warmth
                    e.damping = clampf (e.damping - 0.20f, -1.0f, 1.0f);
                    e.drive = clampf (e.drive + 0.25f, 0.0f, 1.0f);
                    e.diffusion = clampf (e.diffusion - 0.10f, 0.0f, 1.0f);
                    e.lpFreq = std::min (e.lpFreq, 6500.0f);
                    e.eqLow = clampf (e.eqLow + 1.0f, -12.0f, 12.0f);
                    break;
            }
        }
        return e;
    }
    static float cardWobble (int cardRole, bool flip = false) noexcept
    {
        const float base = cardRole == 1 ? 0.5f : (cardRole == 2 ? 2.2f : 1.6f);
        return flip ? base * (cardRole == 1 ? 3.0f : 1.8f) : base;
    }
    static float analogAmount (int cardRole, bool flip) noexcept
    {
        if (! flip) return 0.0f;
        return cardRole == 1 ? 0.35f : (cardRole == 2 ? 0.50f : 0.70f);
    }

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        sr = (sampleRate > 0.0 && std::isfinite (sampleRate)) ? sampleRate : 48000.0;
        for (auto& e : engines) e.prepare (sr);
        fxPre.prepare (sr); fxPost.prepare (sr);
        rackPre.prepare (sr);
        tail.prepare (sr); shadowTail.prepare (sr);
        crushShadowActive = false;
        for (int ch = 0; ch < 2; ++ch)
        {
            predelay[ch].prepare ((int) std::lround (sr * 0.300));
            drive[ch].clear();
            hpPre[ch].clear(); lpPre[ch].clear();
        }
        // Smoother time constants: fast enough to feel immediate, slow
        // enough that no step ever zippers. Decay/size glide like a real
        // room changing; gains are near-instant but click-free.
        const Params effP = effective (params);
        const Params& p = effP;
        smDryWet.prepare (sr, 0.035, p.dryWet);
        smDecayLog.prepare (sr, 0.060, std::log (std::max (0.05f, p.decay)));
        smSize.prepare (sr, 0.080, p.size);
        smPredelay.prepare (sr, 0.080, p.predelayMs);
        smDamping.prepare (sr, 0.070, p.damping);
        smDiffusion.prepare (sr, 0.070, p.diffusion);
        smEarlyLate.prepare (sr, 0.040, p.earlyLate);
        smFxDepth.prepare (sr, 0.040, p.fxDepth);
        smFxRateLog.prepare (sr, 0.050, std::log (std::max (0.01f, p.fxRate)));
        smFxPreMix.prepare (sr, 0.040, p.fxPost ? 0.0f : 1.0f);
        smDrive.prepare (sr, 0.040, p.drive);
        smEqLow.prepare (sr, 0.050, p.eqLow);
        smEqMid.prepare (sr, 0.050, p.eqMid);
        smEqHigh.prepare (sr, 0.050, p.eqHigh);
        smHpLog.prepare (sr, 0.030, std::log (std::max (10.0f, p.hpFreq)));
        smLpLog.prepare (sr, 0.030, std::log (std::max (100.0f, p.lpFreq)));
        smFilterPreMix.prepare (sr, 0.040, p.filterPost ? 0.0f : 1.0f);
        smWidth.prepare (sr, 0.035, p.width);
        smDuck.prepare (sr, 0.040, p.duck);
        smMonoLog.prepare (sr, 0.050, std::log (std::max (20.0f, p.monoBelow)));
        smInGain.prepare (sr, 0.030, p.inGainDb); // dB domain: linear-domain gain smoothing stepped audibly on big jumps
        smOutGain.prepare (sr, 0.030, p.outGainDb);
        smWobble.prepare (sr, 0.080, cardWobble (params.cardRole, params.cardFlip));
        smAnalog.prepare (sr, 0.060, analogAmount (params.cardRole, params.cardFlip));
        smRoleTrim.prepare (sr, 0.090, dbToLin (p.roleTrimDb));
        smHarmonic.prepare (sr, 0.050, params.harmonicScale ? 1.0f : 0.0f);
        smAutoBand.prepare (sr, 0.060, params.autoBandSpace ? 1.0f : 0.0f);
        {
            // Auto Band analysis edges / centres, log-spaced.
            static const float edges[9] = { 63, 127, 255, 509, 1018,
                                            2037, 4074, 8148, 14400 };
            const float cs = (float) (1.0 - std::exp (-2.0 / (0.030 * sr)));
            for (int i = 0; i < 9; ++i)
            { abEdgeLP[i].clear(); abEdgeLP[i].setFreq (edges[i], sr); }
            for (int i = 0; i < 8; ++i)
            {
                abEnv[i] = 0.0f; abCutDb[i] = 0.0f; abAppliedDb[i] = 0.0f;
                abCrowd[i] = 0.0f;
                for (int ch = 0; ch < 2; ++ch)
                {
                    abFilter[ch][i].clear();
                    abFilter[ch][i].coeffSmooth = cs;
                    abFilter[ch][i].snapNext = true;
                    abFilter[ch][i].setPeaking (abCentre (i), 1.1f, 0.0f, sr);
                }
            }
            abCounter = 0; abSpaceAmount = 0.0f; abLoadSm = 0.0f;
            abMakeup = abMakeupTarget = 1.0f;
        }
        for (int i = 0; i < Params::rackModules; ++i)
        {
            // Crush Amount parameter is fine-grained only so
            // internal Hold can follow the approved trajectory;
            // the Amount reaching the DSP stays on the approved
            // 0.0001 grid.
            const float amt0 = clampf (params.rackAmt[i], 0.0f, 1.0f);
            smRackAmt[i].prepare (sr, 0.030,
                i == 6 ? 0.0001f * std::floor (amt0 / 0.0001f + 0.5f) : amt0);
            smRackFade[i].prepare (sr, i == 6 ? 0.090 : 0.045,
                params.rackOn[i] && ! params.modulationDefeat ? 1.0f : 0.0f);
            // Crush Hold is internal behind the one Amount knob:
            // target 0.40 through Amount 0.70, then linearly to
            // 0.80 at Amount 1.00, through the original 50 ms
            // rate smoother. Stored rackRate[6] is inert.
            const float crushAmt0 = clampf (params.rackAmt[6], 0.0f, 1.0f);
            const float crushHold0 = crushAmt0 <= 0.70f ? 0.40f
                : 0.40f + 0.40f * (crushAmt0 - 0.70f) / 0.30f;
            smRackRate[i].prepare (sr, 0.050,
                i == 6 ? crushHold0
                       : clampf (params.rackRate[i], 0.0f, 1.0f));
        }
        smRackPreMix.prepare (sr, 0.040, params.rackPost ? 0.0f : 1.0f);
        for (int i = 0; i < Params::synthModules; ++i)
        {
            smSynthAmt[i].prepare (sr, 0.030, clampf (params.synthAmt[i], 0.0f, 1.0f));
            smSynthFade[i].prepare (sr, 0.045,
                params.synthOn[i] && ! params.modulationDefeat ? 1.0f : 0.0f);
            smSynthRate[i].prepare (sr, 0.050, clampf (params.synthRate[i], 0.0f, 1.0f));
        }
        smFreeze.prepare (sr, 0.070,
            (params.freezeHold || params.mode == 10) ? 1.0f : 0.0f);
        smMonoMix.prepare (sr, 0.045, params.monoBelowOn ? 1.0f : 0.0f);
        {
            const float cs = (float) (1.0 - std::exp (-2.0 / (0.020 * sr)));
            Biquad* all[] = { &hpPre[0], &hpPre[1], &lpPre[0], &lpPre[1] };
            for (auto* b : all) { b->coeffSmooth = cs; b->snapNext = true; }
        }
        appliedEqLow = appliedEqMid = appliedEqHigh = 1.0e9f;
        appliedHp = appliedLp = appliedMono = -1.0f;
        engines[0].setMode (p.mode);
        activeEngine = 0; fading = false; fadePos = 1.0f;
        fxPre.setType (p.fxType); fxPost.setType (p.fxType);
        fxPre.fade = fxPost.fade = 1.0f;
        duckEnv = 0.0f; inputEnv = 0.0f;
        dryEnv = wetEnv = tailEnv = 0.0f;
        for (int i = 0; i < 24; ++i)
        {
            const float f = 40.0f * std::pow (16000.0f / 40.0f, (float) i / 23.0f);
            bandLP[i].clear(); bandLP[i].setFreq (f, sr); bandEnv[i] = 0.0f;
        }
        visual = VisualState {};
        prepared = true;
    }

    void reset() noexcept
    {
        for (auto& e : engines) e.clear();
        fxPre.clear(); fxPost.clear();
        rackPre.clear(); tail.clear(); shadowTail.clear();
        crushShadowActive = false;
        for (int ch = 0; ch < 2; ++ch)
        {
            predelay[ch].clear(); drive[ch].clear();
            hpPre[ch].clear(); lpPre[ch].clear();
        }
        duckEnv = inputEnv = dryEnv = wetEnv = tailEnv = 0.0f;
        for (int i = 0; i < 24; ++i) { bandLP[i].clear(); bandEnv[i] = 0.0f; }
        for (int i = 0; i < 9; ++i) abEdgeLP[i].clear();
        for (int i = 0; i < 8; ++i)
        {
            abEnv[i] = 0.0f; abCutDb[i] = 0.0f; abAppliedDb[i] = 0.0f;
            abCrowd[i] = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
            {
                abFilter[ch][i].clear();
                abFilter[ch][i].snapNext = true;
                abFilter[ch][i].setPeaking (abCentre (i), 1.1f, 0.0f, sr);
            }
        }
        abCounter = 0; abSpaceAmount = 0.0f; abLoadSm = 0.0f;
            abMakeup = abMakeupTarget = 1.0f;
    }

    // Called once per block (message or audio thread; it only writes
    // smoother targets and, on a mode change, arms the voice crossfade).
    void setParams (const Params& p) noexcept
    {
        params = p;
        if (! prepared) return;
        const Params e = effective (p);
        smDryWet.setTarget (p.tailOnly ? 1.0f : clampf (p.dryWet, 0.0f, 1.0f));
        smDecayLog.setTarget (std::log (clampf (e.decay, 0.05f, 60.0f)));
        smSize.setTarget (clampf (e.size, 0.0f, 1.0f));
        smPredelay.setTarget (clampf (e.predelayMs, 0.0f, 250.0f));
        smDamping.setTarget (clampf (e.damping, -1.0f, 1.0f));
        smDiffusion.setTarget (clampf (e.diffusion, 0.0f, 1.0f));
        smEarlyLate.setTarget (p.earlyReflections ? clampf (e.earlyLate, 0.0f, 1.0f) : 0.0f);
        smFxDepth.setTarget (p.modulationDefeat ? 0.0f : clampf (p.fxDepth, 0.0f, 1.0f));
        smFxRateLog.setTarget (std::log (clampf (p.fxRate, 0.01f, 20.0f)));
        smFxPreMix.setTarget (p.fxPost ? 0.0f : 1.0f);
        smDrive.setTarget (clampf (e.drive, 0.0f, 1.0f));
        smEqLow.setTarget (clampf (e.eqLow, -12.0f, 12.0f));
        smEqMid.setTarget (clampf (p.eqMid, -12.0f, 12.0f));
        smEqHigh.setTarget (clampf (e.eqHigh, -12.0f, 12.0f));
        smHpLog.setTarget (std::log (clampf (p.hpFreq, 10.0f, 4000.0f)));
        smLpLog.setTarget (std::log (clampf (e.lpFreq, 200.0f, 24000.0f)));
        smFilterPreMix.setTarget (p.filterPost ? 0.0f : 1.0f);
        smWidth.setTarget (p.widthLock ? 1.0f : clampf (e.width, 0.0f, 1.5f));
        smDuck.setTarget (p.duckOn ? clampf (p.duck, 0.0f, 1.0f) : 0.0f);
        smMonoLog.setTarget (std::log (std::max (20.0f, p.monoBelow)));
        smInGain.setTarget (clampf (p.inGainDb, -24.0f, 24.0f));
        smOutGain.setTarget (clampf (p.outGainDb, -24.0f, 24.0f));
        smWobble.setTarget (p.modulationDefeat ? 0.0f
                                                : cardWobble (p.cardRole, p.cardFlip));
        smHarmonic.setTarget (p.harmonicScale ? 1.0f : 0.0f);
        smAutoBand.setTarget (p.autoBandSpace ? 1.0f : 0.0f);
        smMonoMix.setTarget (p.monoBelowOn ? 1.0f : 0.0f);
        smAnalog.setTarget (analogAmount (p.cardRole, p.cardFlip));
        smRoleTrim.setTarget (dbToLin (e.roleTrimDb));
        fxPre.setType (p.fxType);
        fxPost.setType (p.fxType);
        for (int i = 0; i < Params::rackModules; ++i)
        {
            const float amtTarget = clampf (p.rackAmt[i], 0.0f, 1.0f);
            smRackAmt[i].setTarget (i == 6
                ? 0.0001f * std::floor (amtTarget / 0.0001f + 0.5f)
                : amtTarget);
            smRackFade[i].setTarget (p.rackOn[i] && ! p.modulationDefeat
                                         ? 1.0f : 0.0f);
            const float crushAmt = clampf (p.rackAmt[6], 0.0f, 1.0f);
            const float crushHoldRaw = crushAmt <= 0.70f ? 0.40f
                : 0.40f + 0.40f * (crushAmt - 0.70f) / 0.30f;
            // Approved Hold lived on a 0.0001 parameter grid.
            // Crush Amount is finer (see PluginProcessor), so
            // quantising the derived Hold back to that grid
            // reproduces the approved two-knob sweep trajectory
            // behind the one knob instead of letting sample-hold
            // capture phase drift.
            const float crushHold = 0.0001f * std::floor (crushHoldRaw / 0.0001f + 0.5f);
            smRackRate[i].setTarget (i == 6 ? crushHold
                : clampf (p.rackRate[i], 0.0f, 1.0f));
        }
        smRackPreMix.setTarget (p.rackPost ? 0.0f : 1.0f);
        for (int i = 0; i < Params::synthModules; ++i)
        {
            // Modulation Defeat defeats the Synth Rack too, same
            // as the FX rack: amounts ramp to zero, nothing clicks.
            smSynthAmt[i].setTarget (clampf (p.synthAmt[i], 0.0f, 1.0f));
            smSynthFade[i].setTarget (p.synthOn[i] && ! p.modulationDefeat
                                          ? 1.0f : 0.0f);
            smSynthRate[i].setTarget (clampf (p.synthRate[i], 0.0f, 1.0f));
        }
        // Freeze ramps in place on whatever engine is ringing
        // (loop gains -> unity, input cut): flipping the mode in
        // the same voice was an instant gain/input jump, and on
        // Plate/Spring it abandoned the tank mid-tail.
        smFreeze.setTarget ((p.freezeHold || p.mode == 10) ? 1.0f : 0.0f);
        const int wantMode = (int) clampf ((float) p.mode, 0.0f, 10.0f);
        // setParams runs EVERY block, so "already fading toward
        // wantMode" must be a no-op. The old code treated it as
        // "switched back" and reversed the fade on every block:
        // the switch oscillated between voices at block rate and
        // never landed (every mode measured identical to Space,
        // with a glitch burst each reversal -- Gary's clicky
        // activation, 2026-12-23).
        if (fading)
        {
            if (wantMode == engines[1 - activeEngine].mode)
            {
                // Already heading there: let the fade finish.
            }
            else if (wantMode == engines[activeEngine].mode)
            {
                // Switched back mid-fade: reverse direction, keep both tails.
                activeEngine = 1 - activeEngine;
                fadePos = 1.0f - fadePos;
            }
            else
            {
                // Retarget mid-fade to a third mode.
                engines[1 - activeEngine].setMode (wantMode);
            }
        }
        else if (wantMode != engines[activeEngine].mode)
        {
            engines[1 - activeEngine].setMode (wantMode); // clears that voice
            fading = true;
            fadePos = 0.0f;
        }
    }

    const Params& getParams() const noexcept { return params; }
    int getLatencySamples() const noexcept { return 0; }
    VisualState getVisualState() const noexcept { return visual; }

    void processBlock (float* left, float* right, int numSamples,
                       int numChannels) noexcept
    {
        if (! prepared) return;
        const float duckAtk = (float) (1.0 - std::exp (-1.0 / (0.005 * sr)));
        const float duckRel = (float) (1.0 - std::exp (-1.0 / (0.180 * sr)));
        const float duckRelSlow = (float) (1.0 - std::exp (-1.0 / (0.240 * sr)));
        const float envRel = (float) (1.0 - std::exp (-1.0 / (0.300 * sr)));
        const float tailRel = (float) (1.0 - std::exp (-1.0 / (1.200 * sr)));
        const float fadeStep = (float) (1.0 / (0.120 * sr)); // 120 ms mode fade

        for (int n = 0; n < numSamples; ++n)
        {
            const float dryWet = smDryWet.next();
            const float decay = expCached (smDecayLog.next(), cacheDecayIn, cacheDecayOut);
            const float size = smSize.next();
            const float predelayMs = smPredelay.next();
            const float damping = smDamping.next();
            const float diffusion = smDiffusion.next();
            const float earlyLate = smEarlyLate.next();
            const float fxDepth = smFxDepth.next();
            const float fxRate = expCached (smFxRateLog.next(), cacheFxRateIn, cacheFxRateOut);
            const float fxPreMix = smFxPreMix.next();
            const float driveAmt = smDrive.next();
            const float eqLow = smEqLow.next(), eqMid = smEqMid.next(),
                        eqHigh = smEqHigh.next();
            const float hpLog = smHpLog.next(), lpLog = smLpLog.next();
            const float hpFreq = expCached (hpLog, cacheHpIn, cacheHpOut);
            const float lpFreq = expCached (lpLog, cacheLpIn, cacheLpOut);
            const float filterPreMix = smFilterPreMix.next();
            const float width = smWidth.next();
            const float wobble = smWobble.next();
            const float analog = smAnalog.next();
            const float roleTrim = smRoleTrim.next();
            const float duckAmt = smDuck.next();
            const float harmonicAmt = smHarmonic.next();
            const float autoBandAmt = smAutoBand.next();
            const float monoMix = smMonoMix.next();
            const float monoFreq = expCached (smMonoLog.next(), cacheMonoIn, cacheMonoOut);
            const float inGain = dbToLin (smInGain.next());
            const float outGain = dbToLin (smOutGain.next());
            float rackAmt[Params::rackModules], rackFade[Params::rackModules],
                  rackRate[Params::rackModules];
            for (int i = 0; i < Params::rackModules; ++i)
            {
                rackAmt[i] = smRackAmt[i].next();
                rackFade[i] = smRackFade[i].next();
                rackRate[i] = smRackRate[i].next();
            }
            const float rackPreMix = smRackPreMix.next();
            // racks always run warm; fade 0 = identity
            float synthAmt[Params::synthModules], synthFade[Params::synthModules],
                  synthRate[Params::synthModules];
            for (int i = 0; i < Params::synthModules; ++i)
            {
                synthAmt[i] = smSynthAmt[i].next();
                synthFade[i] = smSynthFade[i].next();
                synthRate[i] = smSynthRate[i].next();
            }
            const float freezeAmt = smFreeze.next();

            updateCoefficients (eqLow, eqMid, eqHigh, hpLog, lpLog, hpFreq, lpFreq,
                                filterPreMix, monoFreq);

            float dryL = sanitizeFinite (left[n]) * inGain;
            float dryR = sanitizeFinite (numChannels > 1 ? right[n] : left[n]) * inGain;

            // Dry envelope: drives ducking and the gated trigger. Fast
            // attack, programme-dependent release (GlueMaid crest spirit:
            // the tail steps aside while the dry signal is present).
            const float dryPeak = std::max (std::fabs (dryL), std::fabs (dryR));
            // Release slows as Duck rises (180 ms at low settings,
            // toward 240 ms at maximum) so the tail blooms back
            // smoothly instead of pumping; attack stays 5 ms.
            const float duckAmtNow = duckAmt;
            const float relCoeff = duckRel + (duckRelSlow - duckRel)
                                       * duckAmtNow * duckAmtNow;
            const float dCoeff = dryPeak > duckEnv ? duckAtk : relCoeff;
            duckEnv += dCoeff * (dryPeak - duckEnv);
            inputEnv = duckEnv;

            // --- wet input: drive, pre FX, pre filters, pre-delay ------
            float wetL = drive[0].process (dryL, driveAmt);
            float wetR = drive[1].process (dryR, driveAmt);
            fxPre.process (wetL, wetR, fxDepth, fxRate, fxPreMix);
            rackPre.process (wetL, wetR, rackAmt, rackFade, rackRate, rackPreMix);
            wetL = hpPre[0].process (wetL); wetL = lpPre[0].process (wetL);
            wetR = hpPre[1].process (wetR); wetR = lpPre[1].process (wetR);
            predelay[0].write (wetL); predelay[1].write (wetR);
            const float preSamples = (float) (sr * predelayMs * 0.001);
            wetL = predelay[0].read (preSamples);
            wetR = predelay[1].read (preSamples);

            // --- engine voice(s), crossfading on mode switch -----------
            Engine::Controls ctrl;
            ctrl.sizeScale = 0.35f + size * 1.45f;
            ctrl.diffusion = diffusion;
            ctrl.earlyLate = earlyLate;
            ctrl.wobble = wobble;
            ctrl.freezeAmt = freezeAmt;
            // Gate trigger is the instantaneous dry peak: the ducking
            // envelope's 180 ms release would hold the gate open long
            // after the transient that should have closed it.
            ctrl.inputEnv = dryPeak;
            auto runEngine = [&] (Engine& e, float& oL, float& oR) {
                const ModeSpec& spec = modeSpec (e.mode);
                ctrl.rt60 = std::min (60.0f, decay * spec.rtMult);
                ctrl.damping = damping + spec.dampOffset;
                e.process (wetL, wetR, oL, oR, ctrl);
            };
            float engL, engR;
            runEngine (engines[activeEngine], engL, engR);
            if (fading)
            {
                float newL, newR;
                runEngine (engines[1 - activeEngine], newL, newR);
                fadePos = std::min (1.0f, fadePos + fadeStep);
                const float fs = fadePos * fadePos * (3.0f - 2.0f * fadePos);
                const float gNew = std::sin (1.5707963267948966f * fs);
                const float gOld = std::cos (1.5707963267948966f * fs);
                engL = engL * gOld + newL * gNew;
                engR = engR * gOld + newR * gNew;
                if (fadePos >= 1.0f) { activeEngine = 1 - activeEngine; fading = false; }
            }
            wetL = engL; wetR = engR;

            // --- wet output: post FX, EQ, post filters -----------------
            fxPost.process (wetL, wetR, fxDepth, fxRate, 1.0f - fxPreMix);
            // Protected Crush lane (Gary, 2026-12-23: "the auto
            // shouldnt affect crush"). While Crush is active in
            // post placement, a shadow tail runs the identical
            // downstream chain with Crush disabled. Its state is
            // copied from the main tail on the engage sample --
            // at that moment the main history is exactly the
            // no-Crush history -- so (main - shadow) at the Auto
            // Band input is the exact Crush contribution through
            // Ring, Synth Rack, EQ, width, mono, analog and
            // harmonics. Auto Band analyses and spaces only the
            // shadow field; the Crush contribution is added back
            // unshaped. Auto off therefore returns the approved
            // path, and Crush alone is untouched.
            const bool crushPostActive =
                rackAmt[6] * rackFade[6] * (1.0f - rackPreMix) > 0.0001f;
            float shadowL = wetL, shadowR = wetR;
            if (crushPostActive && ! crushShadowActive)
            {
                shadowTail.copyStateFrom (tail);
                crushShadowActive = true;
            }
            else if (! crushPostActive)
                crushShadowActive = false;
            tail.process (wetL, wetR, rackAmt, rackFade, rackRate,
                          1.0f - rackPreMix,
                          synthAmt, synthFade, synthRate,
                          width, params.monoBelow, monoMix,
                          analog, harmonicAmt, wetEnv, sr);
            float crushDeltaL = 0.0f, crushDeltaR = 0.0f;
            if (crushShadowActive)
            {
                float shadowFade[Params::rackModules];
                for (int i = 0; i < Params::rackModules; ++i)
                    shadowFade[i] = rackFade[i];
                shadowFade[6] = 0.0f; // Crush disabled in the shadow
                shadowTail.process (shadowL, shadowR, rackAmt, shadowFade,
                                    rackRate, 1.0f - rackPreMix,
                                    synthAmt, synthFade, synthRate,
                                    width, params.monoBelow, monoMix,
                                    analog, harmonicAmt, wetEnv, sr);
                crushDeltaL = wetL - shadowL;
                crushDeltaR = wetR - shadowR;
            }

            // --- auto band spacing (default on) ---------------------
            // Eight resonator bands meter the wet field; bands
            // crowding above the field median are spaced with a
            // gentle dynamic peaking cut, gated by how hot the
            // whole wet field is. At normal levels the gate is
            // closed and every cut is zero (approved tail exact);
            // with everything stacked the hot bands are pulled
            // back up to 7 dB so the field spaces out instead of
            // toppling into the ceiling. Analysis runs on the
            // pre-spacing wet mono, control updates every 32
            // samples, cut gains attack ~60 ms / release ~400 ms
            // (no pumping, no toggle click: the toggle fades the
            // cut targets themselves). Filters always run warm.
            // Crush is exempt: analysis, gate and spacing all
            // act on the shadow (non-Crush) field, and the exact
            // Crush contribution is recombined afterwards.
            {
                const float wetMonoIn = crushShadowActive
                    ? 0.5f * (shadowL + shadowR)
                    : 0.5f * (wetL + wetR);
                float lpPrev = 0.0f;
                float bandSig[8];
                for (int i = 0; i < 9; ++i)
                {
                    const float lp = abEdgeLP[i].process (wetMonoIn);
                    if (i > 0) bandSig[i - 1] = lp - lpPrev;
                    lpPrev = lp;
                }
                const float atk = (float) (1.0 - std::exp (-1.0 / (0.040 * sr)));
                const float rel = (float) (1.0 - std::exp (-1.0 / (0.300 * sr)));
                for (int i = 0; i < 8; ++i)
                {
                    const float e = bandSig[i] * bandSig[i];
                    abEnv[i] += (e > abEnv[i] ? atk : rel) * (e - abEnv[i]);
                }
                if ((++abCounter & 31) == 0)
                {
                    float bandDb[8], sorted[8];
                    float total = 0.0f;
                    for (int i = 0; i < 8; ++i)
                    {
                        bandDb[i] = 10.0f * std::log10 (abEnv[i] + 1.0e-12f);
                        sorted[i] = bandDb[i];
                        total += abEnv[i];
                    }
                    std::sort (sorted, sorted + 8);
                    const float median = 0.5f * (sorted[3] + sorted[4]);
                    // Stack-load gate (measured 2026-12-23: wet
                    // RMS alone is the wrong key -- the approved
                    // default tail is hotter than the loudness-
                    // neutral everything-on stack, so an RMS gate
                    // cut defaults and ignored the stack). The
                    // gate opens on how much is stacked: rack +
                    // synth module fades, drive, harmonics,
                    // freeze. Defaults load ~0 (identity exact),
                    // one or two modules stay untouched, the full
                    // stack opens it fully. A wet-presence factor
                    // releases the cuts as the tail dies.
                    float load = driveAmt * 2.0f + harmonicAmt
                               + freezeAmt * 2.0f;
                    for (int i = 0; i < Params::rackModules; ++i)
                        if (i != 6) // Crush never opens the gate
                            load += rackAmt[i] * rackFade[i];
                    for (int i = 0; i < Params::synthModules; ++i)
                        load += synthAmt[i] * synthFade[i];
                    const float loadTick = 32.0f / (float) sr;
                    abLoadSm += (1.0f - std::exp (-loadTick
                                    / (load > abLoadSm ? 0.100f : 0.400f)))
                                * (load - abLoadSm);
                    float gate = clampf ((abLoadSm - 2.5f) / 5.5f, 0.0f, 1.0f);
                    gate = gate * gate * (3.0f - 2.0f * gate);
                    const float wetRms = std::sqrt (total);
                    float wetGate = clampf ((wetRms - 0.03f) / 0.07f, 0.0f, 1.0f);
                    wetGate = wetGate * wetGate * (3.0f - 2.0f * wetGate);
                    gate *= wetGate;
                    const float tick = 32.0f / (float) sr;
                    const float cutAtk = 1.0f - std::exp (-tick / 0.060f);
                    const float cutRel = 1.0f - std::exp (-tick / 0.400f);
                    float maxCut = 0.0f;
                    for (int i = 0; i < 8; ++i)
                    {
                        // Spacing curve + resonator excess: a
                        // gentle complementary cut shape (low-mid
                        // mud and presence harshness pulled back
                        // most) scaled by the stack gate, plus
                        // 0.5x any band crowding >4 dB above the
                        // field median, capped at 7 dB total.
                        static const float baseCut[8] = {
                            1.5f, 3.0f, 3.5f, 2.0f,
                            1.5f, 2.5f, 3.0f, 2.0f };
                        const float excess = bandDb[i] - median - 4.0f;
                        const float target = autoBandAmt * gate
                            * clampf (baseCut[i]
                                      + clampf (excess, 0.0f, 8.0f) * 0.5f,
                                      0.0f, 7.0f);
                        abCutDb[i] += (target > abCutDb[i] ? cutAtk : cutRel)
                                      * (target - abCutDb[i]);
                        if (abCutDb[i] < 0.001f && target < 0.001f)
                            abCutDb[i] = 0.0f;
                        maxCut = std::max (maxCut, abCutDb[i]);
                        abCrowd[i] = clampf ((bandDb[i] - median + 12.0f) / 24.0f,
                                             0.0f, 1.0f);
                        if (std::fabs (abCutDb[i] - abAppliedDb[i]) > 0.05f)
                        {
                            abAppliedDb[i] = abCutDb[i];
                            for (int ch = 0; ch < 2; ++ch)
                                abFilter[ch][i].setPeaking (abCentre (i), 1.1f,
                                                            -abCutDb[i], sr);
                        }
                    }
                    abSpaceAmount = clampf (maxCut / 7.0f, 0.0f, 1.0f);
                    // Partial makeup: spacing is a shape change,
                    // not a volume drop. Return 40% of the mean
                    // cut (max +1.2 dB), smoothed per sample.
                    float meanCut = 0.0f;
                    for (int i = 0; i < 8; ++i) meanCut += abCutDb[i];
                    meanCut *= 0.125f;
                    abMakeupTarget = dbToLin (std::min (1.2f, meanCut * 0.4f));
                }
                float& autoL = crushShadowActive ? shadowL : wetL;
                float& autoR = crushShadowActive ? shadowR : wetR;
                for (int i = 0; i < 8; ++i)
                {
                    autoL = abFilter[0][i].process (autoL);
                    autoR = abFilter[1][i].process (autoR);
                }
                abMakeup += (float) (1.0 - std::exp (-1.0 / (0.080 * sr)))
                            * (abMakeupTarget - abMakeup);
                autoL *= abMakeup; autoR *= abMakeup;
                if (crushShadowActive)
                {
                    // Spaced non-Crush field + unshaped Crush.
                    wetL = shadowL + crushDeltaL;
                    wetR = shadowR + crushDeltaR;
                }
            }

            // --- wet clash ceiling -----------------------------------
            // Stacked racks/drive at full wet measured peaks to 3.8
            // (clipping glitch when modules clash). Soft knee only
            // above 0.90, asymptote 1.05, identity below the knee so
            // the approved tail at normal levels is bit-identical.
            {
                auto ceilWet = [] (float v) noexcept {
                    const float a = std::fabs (v);
                    if (a <= 0.90f) return v;
                    const float s = 0.90f + 0.15f * std::tanh ((a - 0.90f) / 0.15f);
                    return v < 0.0f ? -s : s;
                };
                wetL = ceilWet (wetL); wetR = ceilWet (wetR);
            }

            // --- ducking ------------------------------------------------
            // Depth curve is quadratic in the Duck control so the
            // approved low/default settings keep their depth while
            // maximum Duck reaches ~12 dB of reduction under a loud
            // dry envelope (measured burst suppression was 7.0 dB
            // with the old linear 0.68 coefficient, 2026-12-22).
            // The rational norm means quiet passages barely duck.
            // No transcendentals on the audio thread.
            const float duckNorm = duckEnv / (duckEnv + 0.08f);
            const float duckDepth = (0.68f + 0.24f * duckAmt * duckAmt)
                                    * duckAmt;
            const float duckGain = 1.0f - duckDepth * duckNorm * duckNorm;
            wetL *= duckGain * roleTrim; wetR *= duckGain * roleTrim;

            // --- visual feed (cheap, audio-thread safe) ----------------
            const float wetMono = 0.5f * (wetL + wetR);
            if ((++visualCounter & 1) == 0)
            {
            float lpPrev = 0.0f;
            for (int i = 0; i < 24; ++i) // bands[0] = lowest, [23] = highest
            {
                const float lp = bandLP[i].process (wetMono);
                const float band = std::fabs (i == 23 ? wetMono - lpPrev
                                                      : lp - lpPrev);
                bandEnv[i] += (band > bandEnv[i] ? 0.02f : 0.0008f)
                              * (band - bandEnv[i]);
                lpPrev = lp;
            }
            }
            dryEnv += (dryPeak > dryEnv ? 0.05f : envRel) * (dryPeak - dryEnv);
            const float wetPeak = std::max (std::fabs (wetL), std::fabs (wetR));
            wetEnv += (wetPeak > wetEnv ? 0.05f : envRel) * (wetPeak - wetEnv);
            tailEnv += (wetPeak > tailEnv ? 0.01f : tailRel) * (wetPeak - tailEnv);

            // --- mix -----------------------------------------------------
            // Equal-power dry/wet law: no level dip mid-travel.
            const float dryGain = std::cos (dryWet * 1.57079632679f);
            const float wetGain = std::sin (dryWet * 1.57079632679f);
            const float outL = (dryL * dryGain + wetL * wetGain) * outGain;
            const float outR = (dryR * dryGain + wetR * wetGain) * outGain;
            left[n] = flushDenormal (sanitizeFinite (outL));
            if (numChannels > 1) right[n] = flushDenormal (sanitizeFinite (outR));
            else left[n] = flushDenormal (sanitizeFinite (0.5f * (outL + outR)));
        }

        visual.dryLevel = dryEnv;
        visual.wetLevel = wetEnv;
        visual.tailEnergy = tailEnv;
        for (int i = 0; i < 24; ++i) visual.bands[i] = bandEnv[i];
        for (int i = 0; i < 8; ++i)
        {
            visual.bandCrowd[i] = abCrowd[i];
            visual.bandCutDb[i] = abCutDb[i];
        }
        visual.spaceAmount = abSpaceAmount;
        ++visual.seq;
    }

private:
    static float expCached (float logValue, float& cachedIn, float& cachedOut) noexcept
    {
        if (std::fabs (logValue - cachedIn) > 1.0e-5f)
        {
            cachedIn = logValue;
            cachedOut = std::exp (logValue);
        }
        return cachedOut;
    }
    void updateCoefficients (float eqLow, float eqMid, float eqHigh,
                             float hpLog, float lpLog, float hpFreq, float lpFreq,
                             float filterPreMix, float monoFreq) noexcept
    {
        if (std::fabs (eqLow - appliedEqLow) > 0.05f
            || std::fabs (eqMid - appliedEqMid) > 0.05f
            || std::fabs (eqHigh - appliedEqHigh) > 0.05f)
        {
            appliedEqLow = eqLow; appliedEqMid = eqMid; appliedEqHigh = eqHigh;
            for (int ch = 0; ch < 2; ++ch)
            {
                tail.eqLow[ch].setDecrampedShelf (true, 200.0f, eqLow, sr);
                tail.eqMid[ch].setPeaking (1000.0f, 0.9f, eqMid, sr);
                tail.eqHigh[ch].setDecrampedShelf (false, 6000.0f, eqHigh, sr);
                shadowTail.eqLow[ch].setDecrampedShelf (true, 200.0f, eqLow, sr);
                shadowTail.eqMid[ch].setPeaking (1000.0f, 0.9f, eqMid, sr);
                shadowTail.eqHigh[ch].setDecrampedShelf (false, 6000.0f, eqHigh, sr);
            }
        }
        // HP/LP placement: both positions always run; the inactive side is
        // ramped to flat (20 Hz / 20 kHz) as filterPreMix moves, so toggling
        // pre/post is a smooth corner sweep, never a click.
        const float key = filterPreMix * 1000.0f + hpFreq + lpFreq * 0.01f;
        if (std::fabs (key - appliedHp) > 0.01f)
        {
            appliedHp = key;
            const float hpPreF = std::exp (filterPreMix * hpLog
                                           + (1.0f - filterPreMix) * 2.995732f);
            const float lpPreF = std::exp (filterPreMix * lpLog
                                           + (1.0f - filterPreMix) * 9.903488f);
            const float hpPostF = std::exp ((1.0f - filterPreMix) * hpLog
                                            + filterPreMix * 2.995732f);
            const float lpPostF = std::exp ((1.0f - filterPreMix) * lpLog
                                            + filterPreMix * 9.903488f);
            for (int ch = 0; ch < 2; ++ch)
            {
                hpPre[ch].setHighpass (hpPreF, 0.7071f, sr);
                lpPre[ch].setLowpass (lpPreF, 0.7071f, sr);
                tail.hpPost[ch].setHighpass (hpPostF, 0.7071f, sr);
                tail.lpPost[ch].setLowpass (lpPostF, 0.7071f, sr);
                shadowTail.hpPost[ch].setHighpass (hpPostF, 0.7071f, sr);
                shadowTail.lpPost[ch].setLowpass (lpPostF, 0.7071f, sr);
            }
        }
        if (std::fabs (monoFreq - appliedMono) > 0.5f)
        {
            appliedMono = monoFreq;
            for (int ch = 0; ch < 2; ++ch)
            {
                tail.monoLP[ch].setLowpass (monoFreq, 0.7071f, sr);
                tail.monoHP[ch].setHighpass (monoFreq, 0.7071f, sr);
                tail.monoLP2[ch].setLowpass (monoFreq, 0.7071f, sr);
                tail.monoHP2[ch].setHighpass (monoFreq, 0.7071f, sr);
                shadowTail.monoLP[ch].setLowpass (monoFreq, 0.7071f, sr);
                shadowTail.monoHP[ch].setHighpass (monoFreq, 0.7071f, sr);
                shadowTail.monoLP2[ch].setLowpass (monoFreq, 0.7071f, sr);
                shadowTail.monoHP2[ch].setHighpass (monoFreq, 0.7071f, sr);
            }
        }
        (void) appliedLp;
    }

    double sr = 48000.0;
    bool prepared = false;
    Params params;
    Engine engines[2];
    int activeEngine = 0;
    bool fading = false;
    float fadePos = 1.0f;
    WetFx fxPre, fxPost;
    FxRack rackPre;
    WetTail tail, shadowTail; // shadow = same tail, Crush disabled
    bool crushShadowActive = false;
    DelayLine predelay[2];
    AdaaDrive drive[2];
    Biquad hpPre[2], lpPre[2];
    float appliedEqLow = 0, appliedEqMid = 0, appliedEqHigh = 0;
    float cacheDecayIn = 1e9f, cacheDecayOut = 1.0f;
    float cacheFxRateIn = 1e9f, cacheFxRateOut = 1.0f;
    float cacheHpIn = 1e9f, cacheHpOut = 80.0f;
    float cacheLpIn = 1e9f, cacheLpOut = 16000.0f;
    float cacheMonoIn = 1e9f, cacheMonoOut = 120.0f;
    float appliedHp = -1, appliedLp = -1, appliedMono = -1;
    Smooth smDryWet, smDecayLog, smSize, smPredelay, smDamping, smDiffusion,
           smEarlyLate, smFxDepth, smFxRateLog, smFxPreMix, smDrive,
           smEqLow, smEqMid, smEqHigh, smHpLog, smLpLog, smFilterPreMix,
           smWidth, smDuck, smMonoLog, smInGain, smOutGain, smWobble, smAnalog, smRoleTrim,
           smHarmonic, smMonoMix;
    Smooth smRackAmt[Params::rackModules], smRackFade[Params::rackModules],
           smRackRate[Params::rackModules];
    Smooth smRackPreMix, smFreeze, smAutoBand;
    // Auto Band spacing state (see processBlock). Centres are the
    // geometric means of the analysis edges.
    static float abCentre (int i) noexcept
    {
        static const float c[8] = { 90, 180, 360, 720,
                                    1440, 2880, 5760, 10240 };
        return c[i & 7];
    }
    OnePoleLP abEdgeLP[9];
    BiquadD abFilter[2][8];
    float abEnv[8] = {}, abCutDb[8] = {}, abAppliedDb[8] = {};
    float abCrowd[8] = {};
    float abSpaceAmount = 0.0f;
    float abLoadSm = 0.0f; // smoothed stack load
    float abMakeup = 1.0f, abMakeupTarget = 1.0f;
    std::uint64_t abCounter = 0;
    Smooth smSynthAmt[Params::synthModules], smSynthFade[Params::synthModules],
           smSynthRate[Params::synthModules];
    float duckEnv = 0.0f, inputEnv = 0.0f;
    float dryEnv = 0.0f, wetEnv = 0.0f, tailEnv = 0.0f;
    OnePoleLP bandLP[24];
    float bandEnv[24] = {};
    VisualState visual;
    std::uint64_t visualCounter = 0;
};

} // namespace spacemaid
