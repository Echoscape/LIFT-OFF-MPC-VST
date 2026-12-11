// FxKit.h - small, allocation-free (after prepare) DSP building blocks shared by the ECHOSCAPE
// one-knob effect plugins. Header-only. 44.1 kHz host. SPDX-License-Identifier: MIT
#pragma once

#include "dsp/math.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>

namespace fx {

using mpc::dsp::kPi;
using mpc::dsp::flushDenormal;
using mpc::dsp::fastTanh;
using mpc::dsp::fastSin01;
inline float kSR = 44100.0f;   // the host's rate: set by FxGrid::prepare() (44100 on the MPC)
constexpr float kTwoPi = 6.28318530718f;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float ease(float t) { return t * t * (3.0f - 2.0f * t); }

// ---- fast log2 / exp2 (polynomial, ~0.01 dB error; fine for dynamics) --------------------------
inline float fastLog2(float x)
{
    union { float f; uint32_t i; } v{ x < 1e-20f ? 1e-20f : x };
    const float e = (float)(int)((v.i >> 23) & 255) - 128.0f;
    v.i &= ~(255u << 23); v.i += 127u << 23;
    const float m = v.f;
    return ((-0.34484843f * m + 2.02466578f) * m - 0.67487759f) + e;
}
inline float fastExp2(float p)
{
    p = clampf(p, -126.0f, 126.0f);
    const float w = std::floor(p), z = p - w;
    union { uint32_t i; float f; } v{ (uint32_t)((1u << 23) * (p + 121.2740575f + 27.7280233f / (4.84252568f - z) - 1.49012907f * z)) };
    return v.f;
}
inline float gainToDbF(float g) { return 6.0205999f * fastLog2(g); }
inline float dbToGainF(float db) { return fastExp2(db * 0.16609640f); }
inline float dbToGain(float db) { return std::pow(10.0f, db * 0.05f); }

// ---- filters ----------------------------------------------------------------------------------
// TPT state-variable filter (Zavalishin). set() costs a tan(): call per block, not per sample.
struct Svf
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1.414f;
    float lp = 0, bp = 0, hp = 0;
    void reset() { ic1 = ic2 = 0.0f; }
    void set(float fc, float q)
    {
        const float g = std::tan(kPi * clampf(fc, 15.0f, 19800.0f) / kSR);
        k = 1.0f / clampf(q, 0.1f, 40.0f);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline void run(float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flushDenormal(2.0f * v1 - ic1); ic2 = flushDenormal(2.0f * v2 - ic2);
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    inline float runLP(float x) { run(x); return lp; }
    inline float runHP(float x) { run(x); return hp; }
    inline float runBP(float x) { run(x); return bp; }
};
struct StereoSvf
{
    Svf l, r;
    void reset() { l.reset(); r.reset(); }
    void set(float fc, float q) { l.set(fc, q); r.k = l.k; r.a1 = l.a1; r.a2 = l.a2; r.a3 = l.a3; }
};

// RBJ biquad (transposed direct form II)
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0.0f; }
    inline float run(float x)
    {
        const float y = b0 * x + z1;
        z1 = flushDenormal(b1 * x - a1 * y + z2);
        z2 = flushDenormal(b2 * x - a2 * y);
        return y;
    }
    void norm(double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = (float)(B0 / A0); b1 = (float)(B1 / A0); b2 = (float)(B2 / A0); a1 = (float)(A1 / A0); a2 = (float)(A2 / A0);
    }
    void peak(float f, float q, float db)
    {
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * 3.14159265358979 * clampf(f, 20, 19000) / kSR, al = std::sin(w) / (2.0 * q), c = std::cos(w);
        norm(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf(float f, float db, float S = 1.0f)
    {
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * 3.14159265358979 * clampf(f, 20, 19000) / kSR, c = std::cos(w), s = std::sin(w);
        const double al = s / 2.0 * std::sqrt((A + 1 / A) * (1 / S - 1) + 2), sa = 2 * std::sqrt(A) * al;
        norm(A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
             (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void highShelf(float f, float db, float S = 1.0f)
    {
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * 3.14159265358979 * clampf(f, 20, 19000) / kSR, c = std::cos(w), s = std::sin(w);
        const double al = s / 2.0 * std::sqrt((A + 1 / A) * (1 / S - 1) + 2), sa = 2 * std::sqrt(A) * al;
        norm(A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
             (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
    void lowPass(float f, float q = 0.7071f)
    {
        const double w = 2.0 * 3.14159265358979 * clampf(f, 20, 19500) / kSR, al = std::sin(w) / (2.0 * q), c = std::cos(w);
        norm((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highPass(float f, float q = 0.7071f)
    {
        const double w = 2.0 * 3.14159265358979 * clampf(f, 10, 19500) / kSR, al = std::sin(w) / (2.0 * q), c = std::cos(w);
        norm((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void bandPass(float f, float q)
    {
        const double w = 2.0 * 3.14159265358979 * clampf(f, 20, 19000) / kSR, al = std::sin(w) / (2.0 * q), c = std::cos(w);
        norm(al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
};
struct StereoBiquad
{
    Biquad l, r;
    void reset() { l.reset(); r.reset(); }
    void copy() { r.b0 = l.b0; r.b1 = l.b1; r.b2 = l.b2; r.a1 = l.a1; r.a2 = l.a2; }
    inline void run(float& a, float& b) { a = l.run(a); b = r.run(b); }
};

struct OnePole   // lowpass; hp = x - lp
{
    float a = 0.1f, z = 0.0f;
    void setHz(float hz) { a = 1.0f - std::exp(-kTwoPi * clampf(hz, 1.0f, 20000.0f) / kSR); }
    void reset() { z = 0.0f; }
    inline float run(float x) { z = flushDenormal(z + a * (x - z)); return z; }
};

// Linkwitz-Riley 4th order 2-band crossover (two cascaded Butterworth SVF sections).
struct Crossover
{
    Svf a, b, c, d;
    void set(float fc) { a.set(fc, 0.7071f); b = a; c = a; d = a; reset(); }
    void setKeep(float fc) { float s[8] = { a.ic1, a.ic2, b.ic1, b.ic2, c.ic1, c.ic2, d.ic1, d.ic2 };
        a.set(fc, 0.7071f); b.k = c.k = d.k = a.k; b.a1 = c.a1 = d.a1 = a.a1; b.a2 = c.a2 = d.a2 = a.a2; b.a3 = c.a3 = d.a3 = a.a3;
        a.ic1 = s[0]; a.ic2 = s[1]; b.ic1 = s[2]; b.ic2 = s[3]; c.ic1 = s[4]; c.ic2 = s[5]; d.ic1 = s[6]; d.ic2 = s[7]; }
    void reset() { a.reset(); b.reset(); c.reset(); d.reset(); }
    inline void run(float x, float& lo, float& hi)
    {
        a.run(x); b.run(a.lp); lo = b.lp;
        c.run(x); d.run(c.hp); hi = d.hp;
    }
};

// ---- dynamics ---------------------------------------------------------------------------------
struct EnvFollower
{
    float att = 0.01f, rel = 0.001f, env = 0.0f;
    void setMs(float aMs, float rMs) { att = 1.0f - std::exp(-1.0f / (aMs * 0.001f * kSR)); rel = 1.0f - std::exp(-1.0f / (rMs * 0.001f * kSR)); }
    void reset() { env = 0.0f; }
    inline float run(float x) { x = std::fabs(x); env = flushDenormal(env + (x > env ? att : rel) * (x - env)); return env; }
};

// Feed-forward compressor, peak/RMS-ish detector, gain smoothed in dB. Returns linear gain.
struct Compressor
{
    float thr = -18.0f, ratio = 4.0f, knee = 6.0f, att = 0.01f, rel = 0.001f, gr = 0.0f, makeup = 1.0f;
    void set(float thrDb, float r, float aMs, float rMs, float kneeDb = 6.0f, float makeupDb = 0.0f)
    {
        thr = thrDb; ratio = std::max(1.0f, r); knee = kneeDb;
        att = 1.0f - std::exp(-1.0f / (std::max(0.05f, aMs) * 0.001f * kSR));
        rel = 1.0f - std::exp(-1.0f / (std::max(1.0f, rMs) * 0.001f * kSR));
        makeup = dbToGain(makeupDb);
    }
    void reset() { gr = 0.0f; }
    inline float target(float lvlDb) const
    {
        const float o = lvlDb - thr;
        const float slope = 1.0f - 1.0f / ratio;
        if (o <= -0.5f * knee) return 0.0f;
        if (o >= 0.5f * knee) return -slope * o;
        const float t = o + 0.5f * knee;
        return -slope * t * t / (2.0f * knee);
    }
    inline float run(float detector)   // detector: |x| (linear)
    {
        const float want = target(gainToDbF(detector + 1e-9f));
        gr += (want < gr ? att : rel) * (want - gr);
        return dbToGainF(gr) * makeup;
    }
};

// Upward + downward (OTT-style) band processor
struct UpDown
{
    EnvFollower e;
    float down = -20.0f, up = -40.0f, rd = 4.0f, ru = 3.0f, g = 0.0f, sm = 0.002f;
    void reset() { e.reset(); g = 0.0f; }
    inline float gain(float x)
    {
        const float lvl = gainToDbF(e.run(x) + 1e-9f);
        float want = 0.0f;
        if (lvl > down) want = -(lvl - down) * (1.0f - 1.0f / rd);
        else if (lvl < up && lvl > up - 36.0f) want = (up - lvl) * (1.0f - 1.0f / ru);
        want = clampf(want, -30.0f, 18.0f);
        g += sm * (want - g);
        return dbToGainF(g);
    }
};

// ---- delays -----------------------------------------------------------------------------------
struct Delay
{
    std::vector<float> b; int mask = 0, w = 0;
    void prepare(int maxSamples) { int n = 1; while (n < maxSamples + 4) n <<= 1; b.assign((size_t)n, 0.0f); mask = n - 1; w = 0; }
    void reset() { std::fill(b.begin(), b.end(), 0.0f); w = 0; }
    inline void push(float x) { b[(size_t)w] = x; w = (w + 1) & mask; }
    inline float tap(float d) const   // d >= 1 (samples behind the last pushed sample)
    {
        float p = (float)w - d; const float fl = std::floor(p); const float f = p - fl;
        const int i0 = (int)fl & mask, i1 = (i0 + 1) & mask;
        return b[(size_t)i0] + (b[(size_t)i1] - b[(size_t)i0]) * f;
    }
    inline float tapInt(int d) const { return b[(size_t)((w - d) & mask)]; }
    int size() const { return mask + 1; }
};

struct Comb
{
    std::vector<float> buf; int idx = 0, len = 1; float store = 0.0f;
    void prepare(int cap) { buf.assign((size_t)std::max(2, cap), 0.0f); idx = 0; len = (int)buf.size(); }
    void setLen(int l) { len = std::max(2, std::min(l, (int)buf.size())); if (idx >= len) idx = 0; }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); store = 0.0f; idx = 0; }
    inline float run(float x, float fb, float damp)
    {
        const float o = buf[(size_t)idx];
        store = flushDenormal(o + (store - o) * damp);
        buf[(size_t)idx] = x + store * fb;
        if (++idx >= len) idx = 0;
        return o;
    }
};
struct Allpass
{
    std::vector<float> buf; int idx = 0, len = 1;
    void prepare(int cap) { buf.assign((size_t)std::max(2, cap), 0.0f); idx = 0; len = (int)buf.size(); }
    void setLen(int l) { len = std::max(2, std::min(l, (int)buf.size())); if (idx >= len) idx = 0; }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); idx = 0; }
    inline float run(float x, float g = 0.5f)
    {
        const float b = buf[(size_t)idx];
        buf[(size_t)idx] = flushDenormal(x + b * g);
        if (++idx >= len) idx = 0;
        return b - x * g;   // (Freeverb uses g=0.5: b - x)
    }
    // true Schroeder allpass (unity gain at all frequencies): safe inside feedback loops
    inline float runTrue(float x, float g)
    {
        const float b = buf[(size_t)idx];
        const float y = b - g * x;
        buf[(size_t)idx] = flushDenormal(x + g * y);
        if (++idx >= len) idx = 0;
        return y;
    }
};

// Freeverb-style stereo reverb (8 combs + 4 allpasses per side) with a size scale, pre-delay,
// damping and width. Feed it mono or stereo; it returns the wet signal only.
struct Reverb
{
    Comb cl[8], cr[8]; Allpass al[4], ar[4]; Delay pre;
    float fb = 0.84f, damp = 0.3f, width = 1.0f, preSamples = 0.0f, maxScale = 2.0f, hpZ = 0.0f, hpA = 0.0071f;   // ~50 Hz input high-pass
    void prepare(float maxSizeScale = 2.0f, float maxPreMs = 250.0f)
    {
        static const int ct[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int at[4] = { 556, 441, 341, 225 };
        maxScale = maxSizeScale;
        for (int i = 0; i < 8; ++i) { cl[i].prepare((int)(ct[i] * maxScale) + 2); cr[i].prepare((int)((ct[i] + 23) * maxScale) + 2); }
        for (int i = 0; i < 4; ++i) { al[i].prepare((int)(at[i] * std::max(1.0f, maxScale * 0.7f)) + 2); ar[i].prepare((int)((at[i] + 23) * std::max(1.0f, maxScale * 0.7f)) + 2); }
        pre.prepare((int)(maxPreMs * 0.001f * kSR) + 8);
        setSize(1.0f);
    }
    void setSize(float s)
    {
        static const int ct[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int at[4] = { 556, 441, 341, 225 };
        s = clampf(s, 0.1f, maxScale);
        for (int i = 0; i < 8; ++i) { cl[i].setLen((int)(ct[i] * s)); cr[i].setLen((int)((ct[i] + 23) * s)); }
        const float sa = clampf(s, 0.3f, maxScale * 0.7f);
        for (int i = 0; i < 4; ++i) { al[i].setLen((int)(at[i] * sa)); ar[i].setLen((int)((at[i] + 23) * sa)); }
    }
    // decay: 0..1 (feedback 0.7 .. 0.985), damping 0..1
    void set(float decay, float dmp, float wid = 1.0f, float preMs = 0.0f)
    {
        fb = 0.7f + 0.285f * clampf(decay, 0.0f, 1.0f); damp = clampf(dmp, 0.0f, 0.95f); width = wid;
        preSamples = clampf(preMs * 0.001f * kSR, 1.0f, (float)(pre.size() - 4));
    }
    void reset() { for (auto& c : cl) c.reset(); for (auto& c : cr) c.reset(); for (auto& a : al) a.reset(); for (auto& a : ar) a.reset(); pre.reset(); hpZ = 0.0f; }
    inline void run(float inL, float inR, float& outL, float& outR)
    {
        // high-pass the input: no DC or sub rumble builds up in the tank (matters when reverbs are chained)
        const float m = 0.5f * (inL + inR);
        hpZ = flushDenormal(hpZ + hpA * (m - hpZ));
        pre.push(m - hpZ);
        const float in = pre.tap(preSamples) * 0.015f;
        float l = 0.0f, r = 0.0f;
        for (int i = 0; i < 8; ++i) { l += cl[i].run(in, fb, damp); r += cr[i].run(in, fb, damp); }
        for (int i = 0; i < 4; ++i) { l = al[i].run(l); r = ar[i].run(r); }
        const float w1 = 0.5f * (1.0f + width), w2 = 0.5f * (1.0f - width);
        outL = (l * w1 + r * w2) * 3.0f; outR = (r * w1 + l * w2) * 3.0f;
    }
};

// Granular two-tap pitch shifter (stereo). ratio 0.25 .. 4.
struct PitchShifter
{
    std::vector<float> l, r; int w = 0, n = 8192; float phase = 0.0f, win = 2205.0f;
    void prepare(float winMs = 50.0f) { win = winMs * 0.001f * kSR; n = 1; while (n < (int)(win * 4.5f) + 8) n <<= 1; l.assign((size_t)n, 0.0f); r.assign((size_t)n, 0.0f); w = 0; phase = 0.0f; }
    void reset() { std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f); phase = 0.0f; }
    inline float tap(const std::vector<float>& b, float d) const
    {
        float p = (float)w - d; if (p < 0.0f) p += (float)n;
        const int ip = (int)p; const float f = p - (float)ip;
        const int i0 = ip & (n - 1), i1 = (ip + 1) & (n - 1);   // masked: float rounding can land exactly on n
        return b[(size_t)i0] + (b[(size_t)i1] - b[(size_t)i0]) * f;
    }
    inline void run(float inL, float inR, float ratio, float& outL, float& outR)
    {
        l[(size_t)w] = inL; r[(size_t)w] = inR;
        phase += (1.0f - ratio) / win; phase -= std::floor(phase);
        float p2 = phase + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
        const float d1 = 2.0f + phase * win, d2 = 2.0f + p2 * win;
        const float g1 = fastSin01(phase * 0.5f), g2 = fastSin01(p2 * 0.5f);
        outL = tap(l, d1) * g1 + tap(l, d2) * g2;
        outR = tap(r, d1) * g1 + tap(r, d2) * g2;
        w = (w + 1) & (n - 1);
    }
};

// ---- shapers ----------------------------------------------------------------------------------
inline float satTanh(float x) { return fastTanh(x); }
inline float satAsym(float x) { return x >= 0.0f ? fastTanh(x) : fastTanh(0.6f * x) * 1.25f; }
inline float fold(float x)   // triangle wavefolder, any input; fold(x) == x for |x| <= 1 (it keeps polarity, so a
{                            // dry/wet blend never cancels)
    x = 0.25f * x + 0.25f; x -= std::floor(x);
    return 1.0f - 4.0f * std::fabs(x - 0.5f);
}
inline float hardClip(float x, float c = 1.0f) { return clampf(x, -c, c); }
inline float quantize(float x, float levels) { return std::floor(x * levels + 0.5f) / levels; }

// Sample-rate reducer (hold)
struct Decimator
{
    float cnt = 0.0f, hl = 0.0f, hr = 0.0f;
    void reset() { cnt = 0.0f; hl = hr = 0.0f; }
    inline void run(float& l, float& r, float hold)
    {
        cnt += 1.0f;
        if (cnt >= hold) { cnt -= hold; hl = l; hr = r; }
        l = hl; r = hr;
    }
};

// Fast xorshift noise
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 0x9E3779B9u; }
    inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    inline float bi() { return uni() * 2.0f - 1.0f; }
};

// Equal-power pan using a cheap sine
inline void panGains(float p, float& gl, float& gr)   // p in -1..1
{
    const float t = (clampf(p, -1.0f, 1.0f) + 1.0f) * 0.125f;   // 0..0.25 of a cycle
    gl = fastSin01(t + 0.25f); gr = fastSin01(t);
}

// Beat-synced chunk reverser: writes into one buffer half while reading the previous chunk backwards.
struct Reverser
{
    std::vector<float> l, r; int len = 1, pos = 0, cap = 1; bool flip = false, primed = false;
    void prepare(int maxLen) { cap = maxLen; l.assign((size_t)(2 * cap), 0.0f); r.assign((size_t)(2 * cap), 0.0f); pos = 0; len = cap; }
    void reset() { std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f); pos = 0; flip = false; primed = false; }
    void setLen(int n) { n = std::max(64, std::min(n, cap)); if (n != len) { len = n; pos = 0; primed = false; } }
    inline void run(float inL, float inR, float& outL, float& outR)
    {
        const int wb = flip ? cap : 0, rb = flip ? 0 : cap;
        l[(size_t)(wb + pos)] = inL; r[(size_t)(wb + pos)] = inR;
        const int rp = rb + (len - 1 - pos);
        // short fades at the chunk edges
        const float e = std::min(1.0f, (float)std::min(pos, len - 1 - pos) / 96.0f);
        if (primed) { outL = l[(size_t)rp] * e; outR = r[(size_t)rp] * e; }
        else { outL = inL * e; outR = inR * e; }   // nothing recorded yet: pass the input until the first chunk is in
        if (++pos >= len) { pos = 0; flip = !flip; primed = true; }
    }
};

} // namespace fx
