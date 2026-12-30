#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <vector>

namespace bw
{
constexpr int kChunk = 16;               // control-rate block
constexpr int kMaxNotches = 16;
constexpr int kMaxStack = 4;
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float killDenorm (float x) { return std::abs (x) < 1.0e-15f ? 0.0f : x; }

/** IIR phase-difference network. I and Q are 90 degrees apart (roughly 0.2% to 99.8%
    of Nyquist), each an all-pass version of the input, so there is no reported latency. */
struct Hilbert
{
    struct Branch
    {
        float x1[4] {}, x2[4] {}, y1[4] {}, y2[4] {};
        inline float run (float x, const float* c)
        {
            for (int i = 0; i < 4; ++i)
            {
                const float y = c[i] * (x + y2[i]) - x2[i];
                x2[i] = x1[i]; x1[i] = x;
                y2[i] = y1[i]; y1[i] = killDenorm (y);
                x = y;
            }
            return x;
        }
    };
    static const float* cA() { static const float c[4] = { 0.47940086558884f, 0.87621849353931f, 0.97659758950819f, 0.99749925593555f }; return c; }
    static const float* cB() { static const float c[4] = { 0.16175849836770f, 0.73302893234149f, 0.94534970032911f, 0.99059915668453f }; return c; }

    Branch a, b; float z = 0;
    inline float inPhase (float x) { const float o = z; z = a.run (x, cA()); return o; }
    inline void run (float x, float& i, float& q) { i = inPhase (x); q = b.run (x, cB()); }
    void reset() { *this = {}; }
};

/** Power-of-two circular delay with fractional reads (0 samples is allowed). */
struct DelayLine
{
    std::vector<float> buf; int mask = 0, w = 0;
    void prepare (int minSize) { const int n = juce::nextPowerOfTwo (minSize + 4); buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void push (float x) { w = (w + 1) & mask; buf[(size_t) w] = x; }
    inline float at (int d) const { return buf[(size_t) ((w - d) & mask)]; }
    inline float read (float d) const
    {
        const int i = (int) d; const float f = d - (float) i;
        if (i < 1) return at (0) + f * (at (1) - at (0));
        const float ym = at (i - 1), y0 = at (i), y1 = at (i + 1), y2 = at (i + 2);
        const float c1 = 0.5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }
};

struct Ramp { float v = 0, inc = 0; void to (float t, int n) { inc = (t - v) / (float) n; } inline float next() { v += inc; return v; } };

/** Values the core needs for one control block. */
struct CoreTargets
{
    float delay = 0, freq = 700, pinch = 0.7f, notches = 6, fbAmt = 0, fbDelay = 100;  // delays in samples
    float phase[2] {};       // rotation in radians at block end (unwrapped)
    bool invert = false, clip = true, dc = true;
};

/** One notch stage: dry path against (delay -> phase rotation -> all-pass cascade), with feedback round it. */
struct NotchStage
{
    struct Chan
    {
        Hilbert h; DelayLine dDry, dWet, dFb;
        float s1[kMaxNotches] {}, s2[kMaxNotches] {};
        float dcX = 0, dcY = 0;
    };
    Chan ch[2]; float sr = 44100, dcR = 0.995f;

    void prepare (double fs)
    {
        sr = (float) fs; dcR = 1.0f - kTwoPi * 12.0f / sr;
        for (auto& c : ch) { c.dDry.prepare ((int) (0.012 * fs)); c.dWet.prepare ((int) (0.012 * fs)); c.dFb.prepare ((int) (0.045 * fs)); }
        reset();
    }
    void reset()
    {
        for (auto& c : ch)
        {
            c.h.reset(); c.dDry.reset(); c.dWet.reset(); c.dFb.reset();
            std::fill (std::begin (c.s1), std::end (c.s1), 0.0f); std::fill (std::begin (c.s2), std::end (c.s2), 0.0f);
            c.dcX = c.dcY = 0;
        }
    }

    // cosines/sines, delay and feedback arrive as per-sample arrays shared by every stage
    void process (int c, float* x, int n, const CoreTargets& t, const float* cs, const float* sn,
                  const float* delay, const float* fbDelay, const float* fbAmt, const float* notches)
    {
        auto& k = ch[c];
        const float g = std::tan (kPi * juce::jlimit (20.0f, 0.47f * sr, t.freq) / sr);
        const float kq = 1.0f / t.pinch, a1 = 1.0f / (1.0f + g * (g + kq)), kk = 2.0f * kq;
        const float sign = t.invert ? -1.0f : 1.0f;

        for (int i = 0; i < n; ++i)
        {
            const float amt = fbAmt[i];
            // the most recent feedback sample was pushed on the previous tick, hence "- 1"
            const float fb = k.dFb.read (juce::jmax (0.0f, fbDelay[i] - 1.0f));
            const float in = x[i] * (1.0f - 0.6f * amt) + sign * amt * fb;

            float I, Q; k.h.run (in, I, Q);
            k.dDry.push (I);
            k.dWet.push (I * cs[i] - Q * sn[i]);
            const float d = delay[i];
            const float dry = k.dDry.read (d < 0 ? -d : 0.0f);
            float w = k.dWet.read (d > 0 ? d : 0.0f);

            // fractional notch counts crossfade between neighbouring cascade lengths
            const int whole = (int) notches[i]; const float frac = notches[i] - (float) whole;
            const int run = juce::jmin (kMaxNotches, whole + (frac > 0 ? 1 : 0));
            float prev = w;
            for (int s = 0; s < run; ++s)
            {
                prev = w;
                const float v1 = a1 * (k.s1[s] + g * (w - k.s2[s]));
                const float v2 = k.s2[s] + g * v1;
                k.s1[s] = 2.0f * v1 - k.s1[s]; k.s2[s] = 2.0f * v2 - k.s2[s];
                w -= kk * v1;
            }
            if (frac > 0 && run > whole) w = prev + frac * (w - prev);

            float f = w;
            if (t.dc) { const float y = f - k.dcX + dcR * k.dcY; k.dcX = f; k.dcY = killDenorm (y); f = y; }
            if (t.clip) f = std::tanh (f * 0.7f) * (1.0f / 0.7f);
            else f = juce::jlimit (-16.0f, 16.0f, f);
            k.dFb.push (killDenorm (f));

            x[i] = 0.5f * (dry + w);
        }
        for (int s = 0; s < kMaxNotches; ++s) { k.s1[s] = killDenorm (k.s1[s]); k.s2[s] = killDenorm (k.s2[s]); }
    }
};

/** Runs a signal through the same in-phase all-passes as the wet path so blends stay phase-coherent. */
struct Aligner
{
    Hilbert h[2][2 + kMaxStack];
    void reset() { for (auto& a : h) for (auto& b : a) b.reset(); }
    inline float run (int c, float x, float stack)
    {
        x = h[c][0].inPhase (x); x = h[c][1].inPhase (x);
        const int whole = (int) stack; const float frac = stack - (float) whole;
        float prev = x;
        for (int s = 0; s < kMaxStack; ++s)
        {
            if (s >= whole + (frac > 0 ? 1 : 0)) break;
            prev = x; x = h[c][2 + s].inPhase (x);
        }
        return frac > 0 ? prev + frac * (x - prev) : x;
    }
};

struct SVF
{
    float s1 = 0, s2 = 0;
    struct C { float g, k, a1; };
    static C make (float f, float q, float sr) { C c; c.g = std::tan (kPi * juce::jlimit (15.0f, 0.48f * sr, f) / sr); c.k = 1.0f / q; c.a1 = 1.0f / (1.0f + c.g * (c.g + c.k)); return c; }
    inline void run (float x, const C& c, float& bp, float& lp)
    {
        bp = c.a1 * (s1 + c.g * (x - s2)); lp = s2 + c.g * bp;
        s1 = killDenorm (2.0f * bp - s1); s2 = killDenorm (2.0f * lp - s2);
    }
};

// ---------------------------------------------------------------- effects rack
struct FilterFx
{
    SVF f[2][2]; DelayLine comb[2]; float damp[2] {}, delay = 100; float sr = 44100;
    void prepare (double fs) { sr = (float) fs; for (auto& c : comb) c.prepare ((int) (fs / 18.0)); reset(); }
    void reset() { for (auto& a : f) for (auto& b : a) b = {}; for (auto& c : comb) c.reset(); damp[0] = damp[1] = 0; }
    void process (float* const* x, int n, int type, float cut, float res, float var, float mix)
    {
        const float q = 0.5f * std::pow (32.0f, res), q24 = 0.6f * std::pow (20.0f, res);
        const auto c1 = SVF::make (cut, (type == 1 || type == 4) ? 0.6f : q, sr);
        const auto c2 = SVF::make (cut, q24, sr);
        const float drive = 1.0f + 5.0f * var, inv = 1.0f / std::sqrt (drive);
        const float dTarget = juce::jlimit (2.0f, sr / 20.0f, sr / cut), dInc = (dTarget - delay) / (float) n;
        const float dampC = 1.0f - 0.9f * var;
        for (int c = 0; c < 2; ++c)
        {
            float d = delay;
            for (int i = 0; i < n; ++i)
            {
                const float in = x[c][i]; float y = 0, b, l;
                if (type == 7)
                {
                    d += dInc;
                    const float r = comb[c].read (d - 1.0f);
                    damp[c] = killDenorm (damp[c] + dampC * (r - damp[c]));
                    const float s = in + std::tanh (damp[c]) * 0.97f * res;
                    comb[c].push (s); y = 0.6f * (s + r * (1.0f - res));
                }
                else
                {
                    // on the plain shapes Var is input saturation; on Morph it sweeps low > band > high
                    const float s = (type < 6 && var > 0) ? std::tanh (in * drive) * inv : in;
                    f[c][0].run (s, c1, b, l);
                    const float hp = s - c1.k * b - l, bp = c1.k * b;
                    switch (type)
                    {
                        case 0: y = l; break;
                        case 1: f[c][1].run (l, c2, b, l); y = l; break;
                        case 2: y = bp; break;
                        case 3: y = hp; break;
                        case 4: { const float h1 = hp; f[c][1].run (h1, c2, b, l); y = h1 - c2.k * b - l; break; }
                        case 5: y = s - bp; break;
                        default: y = var < 0.5f ? l + 2 * var * (bp - l) : bp + (2 * var - 1) * (hp - bp); break;
                    }
                }
                x[c][i] = in + mix * (y - in);
            }
        }
        delay = dTarget;
    }
};

/** Waveshapers use first-order antiderivative anti-aliasing, so no oversampling latency. */
struct DistortFx
{
    double xp[2] {}; float dcX[2] {}, dcY[2] {}, held[2] {}; float count[2] {}; float sr = 44100; int last = -1;
    void prepare (double fs) { sr = (float) fs; reset(); }
    void reset() { for (int c = 0; c < 2; ++c) { xp[c] = 0; dcX[c] = dcY[c] = held[c] = count[c] = 0; } }
    static double shape (int t, double x)
    {
        switch (t) { case 0: return std::tanh (x); case 1: return juce::jlimit (-1.0, 1.0, x); case 2: return std::tanh (x + 0.5) ;
                     case 3: return std::sin (x); default: return std::abs (juce::jlimit (-1.0, 1.0, x)); }
    }
    static double lncosh (double x) { x = std::abs (x); return x + std::log1p (std::exp (-2 * x)) - 0.6931471805599453; }
    static double anti (int t, double x)
    {
        const double a = std::abs (x);
        switch (t) { case 0: return lncosh (x); case 1: return a <= 1 ? 0.5 * x * x : a - 0.5; case 2: return lncosh (x + 0.5);
                     case 3: return -std::cos (x); default: return (x < 0 ? -1 : 1) * (a <= 1 ? 0.5 * a * a : a - 0.5); }
    }
    void process (float* const* x, int n, int type, float driveDb, float outDb, float mix)
    {
        if (type != last) { reset(); last = type; }
        const float g = dbToGain (driveDb), o = dbToGain (outDb), R = 1.0f - kTwoPi * 8.0f / sr;
        const float step = std::pow (2.0f, 1.0f - 12.0f * (1.0f - driveDb / 48.0f)), hold = 1.0f + driveDb * driveDb * 0.012f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float in = x[c][i]; float y;
                if (type == 5)
                {
                    count[c] += 1.0f;
                    if (count[c] >= hold) { count[c] -= hold; held[c] = step * std::round (in / step); }
                    y = held[c];
                }
                else
                {
                    const double u = in * g, d = u - xp[c];
                    y = (float) (std::abs (d) > 1.0e-4 ? (anti (type, u) - anti (type, xp[c])) / d : shape (type, 0.5 * (u + xp[c])));
                    xp[c] = u;
                }
                const float b = y - dcX[c] + R * dcY[c]; dcX[c] = y; dcY[c] = killDenorm (b);
                x[c][i] = in + mix * (b * o - in);
            }
    }
};

struct MultibandFx
{
    using LR = juce::dsp::LinkwitzRileyFilter<float>;
    struct Stage { LR a, b, ap; float env[3] {}, gain[3] { 1, 1, 1 }; };
    Stage st[3]; float sr = 44100; int lastStack = 1;
    void prepare (double fs)
    {
        sr = (float) fs; juce::dsp::ProcessSpec s { fs, 512, 2 };
        for (auto& t : st)
        {
            t.a.prepare (s); t.b.prepare (s); t.ap.prepare (s);
            t.a.setCutoffFrequency (100.0f); t.b.setCutoffFrequency (2500.0f); t.ap.setCutoffFrequency (2500.0f);
            t.ap.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        }
        reset();
    }
    void resetStage (Stage& t) { t.a.reset(); t.b.reset(); t.ap.reset(); for (int b = 0; b < 3; ++b) { t.env[b] = 0; t.gain[b] = 1; } }
    void reset() { for (auto& t : st) resetStage (t); }
    void process (float* const* x, int n, int stack, float driveDb, float up, float down, float time, float mix, const float* thr)
    {
        for (int s = lastStack; s < stack; ++s) resetStage (st[s]);
        lastStack = stack;
        const float drive = dbToGain (driveDb);
        static const float rel[3] = { 0.140f, 0.090f, 0.060f }, att[3] = { 0.020f, 0.010f, 0.005f }, makeup[3] = { 1.6f, 1.4f, 1.6f };
        for (int s = 0; s < stack; ++s)
        {
            auto& t = st[s]; float ca[3], cr[3], inc[3];
            for (int b = 0; b < 3; ++b)
            {
                ca[b] = 1.0f - std::exp (-1.0f / (att[b] * time * sr)); cr[b] = 1.0f - std::exp (-1.0f / (rel[b] * time * sr));
                const float L = 10.0f * std::log10 (t.env[b] + 1.0e-12f), hi = -26.0f + thr[b], lo = -34.0f + thr[b];
                float g = 0;
                if (L > hi) g = -(L - hi) * 0.8f * down;
                else if (L < lo) g = juce::jmin (24.0f, (lo - L) * 0.7f) * up * juce::jlimit (0.0f, 1.0f, (L + 84.0f) / 20.0f);  // let silence stay silent
                inc[b] = (dbToGain (g) * (1.0f + (makeup[b] - 1.0f) * down) - t.gain[b]) / (float) n;
            }
            for (int i = 0; i < n; ++i)
            {
                float band[2][3], in[2];
                for (int c = 0; c < 2; ++c)
                {
                    in[c] = x[c][i] * (s == 0 ? drive : 1.0f);
                    float lo, rest, mid, hi;
                    t.a.processSample (c, in[c], lo, rest); t.b.processSample (c, rest, mid, hi);
                    band[c][0] = t.ap.processSample (c, lo); band[c][1] = mid; band[c][2] = hi;
                }
                float outL = 0, outR = 0, flatL = 0, flatR = 0;
                for (int b = 0; b < 3; ++b)
                {
                    const float p = juce::jmax (band[0][b] * band[0][b], band[1][b] * band[1][b]);
                    t.env[b] += (p > t.env[b] ? ca[b] : cr[b]) * (p - t.env[b]);
                    t.gain[b] += inc[b];
                    outL += band[0][b] * t.gain[b]; outR += band[1][b] * t.gain[b];
                    flatL += band[0][b]; flatR += band[1][b];
                }
                x[0][i] = flatL + mix * (outL - flatL); x[1][i] = flatR + mix * (outR - flatR);
            }
        }
    }
};

struct EqFx
{
    SVF f[2][2]; float sr = 44100;
    void prepare (double fs) { sr = (float) fs; reset(); }
    void reset() { for (auto& a : f) for (auto& b : a) b = {}; }
    void process (float* const* x, int n, int band, int type, float freq, float gainDb, float q)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f), rA = std::sqrt (A);
        float m0 = 1, m1 = 0, m2 = 0; SVF::C c;
        c = SVF::make (freq, type == 0 ? q * A : q, sr);
        if (type == 1 || type == 2) { c.g *= type == 1 ? 1.0f / rA : rA; c.a1 = 1.0f / (1.0f + c.g * (c.g + c.k)); }
        switch (type)
        {
            case 0: m1 = c.k * (A * A - 1); break;
            case 1: m1 = c.k * (A - 1); m2 = A * A - 1; break;
            case 2: m0 = A * A; m1 = c.k * (1 - A) * A; m2 = 1 - A * A; break;
            case 3: m1 = -c.k; m2 = -1; break;       // low cut
            default: m0 = 0; m2 = 1; break;          // high cut
        }
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            { float b, l; f[ch][band].run (x[ch][i], c, b, l); x[ch][i] = m0 * x[ch][i] + m1 * b + m2 * l; }
    }
};
}
