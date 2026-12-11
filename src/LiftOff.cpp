// Lift Off - a one-macro transition effect for builds, risers and drops. By ECHOSCAPE.
// SPDX-License-Identifier: MIT
//
// Push LIFT from 0 to 100 % over a build (by hand, with automation, or let AUTO RIDE do it in
// time with the song) and everything climbs together. At LIFT 0 the sound is dry; each effect
// amount sets how far that effect goes when LIFT reaches 100 %.
//
// Signal flow (per sample, L = the shaped LIFT value 0..1):
//
//   in -> PITCH rise (up to +12 st) -> CRUSH (bits + sample rate) -> FILTER (high-pass sweep, rising resonance)
//      -> + REVERB send (size and decay grow)  + DELAY send (dotted 1/8, ping-pong, feedback grows)
//      -> GATE (tempo-synced chop: 1/8 -> 1/16 -> 1/32 -> 1/64 as L rises)
//      -> WIDTH (side boost) -> + NOISE riser (band-passed white noise sweeping up)
//      -> MIX with the dry input -> OUTPUT
//
// DROP: when LIFT falls back to 0, "Cut" mutes the reverb / delay tails at once (a hard drop),
//       "Tail" lets them ring out.
// AUTO RIDE: while the MPC is playing, LIFT is driven by the song position: it climbs 0 -> 100 %
//       over 1..16 bars, then drops and starts again. When stopped, the LIFT knob is used.
// CURVE shapes LIFT: Linear, Slow Build (most of the rise at the end), Fast Build, Steps (8 steps).
#include "mpc_plugin.h"
#include "FxKit.h"
#include "LiftOffPresets.h"

using namespace fx;

class LiftOff : public mpc::Plugin
{
public:
    enum { pOutput = 0, pLift, pRide, pCurve, pMix, pDrop, pFilter, pGate, pReverb, pDelay, pNoise, pPitch, pWidth, pCrush, kNumParams };
    static constexpr int kChunk = 32;

    static mpc::PluginInfo info()
    {
        mpc::PluginInfo i; i.name = "Lift Off"; i.vendor = "ECHOSCAPE";
        i.uniqueId = MPC_FOURCC('E', 'z', 's', 'B'); i.version = 1000; i.isInstrument = false;
        i.numInputs = 2; i.numOutputs = 2; i.tailSamples = 44100 * 4;
        return i;
    }

    LiftOff() : mpc::Plugin(info())
    {
        using namespace mpc;
        addParam(floatParam("output", "Output", -24.0f, 12.0f, 0.0f, "dB", 1));       // 0  harmless when nudged
        addParam(floatParam("lift", "Lift", 0.0f, 100.0f, 0.0f, "%", 0));             // 1  THE macro
        addParam(choiceParam("ride", "Auto Ride", { "Manual", "1 Bar", "2 Bars", "4 Bars", "8 Bars", "16 Bars" }, 0));
        addParam(choiceParam("curve", "Curve", { "Linear", "Slow Build", "Fast Build", "Steps" }, 0));
        addParam(floatParam("mix", "Mix", 0.0f, 100.0f, 100.0f, "%", 0));
        addParam(choiceParam("drop", "Drop", { "Cut", "Tail" }, 0));
        addParam(floatParam("filter", "Filter", 0.0f, 100.0f, 70.0f, "%", 0));        // high-pass sweep depth
        addParam(floatParam("gate", "Gate", 0.0f, 100.0f, 60.0f, "%", 0));            // stutter depth
        addParam(floatParam("reverb", "Reverb", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam("delay", "Delay", 0.0f, 100.0f, 40.0f, "%", 0));
        addParam(floatParam("noise", "Noise", 0.0f, 100.0f, 30.0f, "%", 0));          // white-noise riser
        addParam(floatParam("pitch", "Pitch", 0.0f, 100.0f, 0.0f, "%", 0));           // 100 % = +12 semitones
        addParam(floatParam("width", "Width", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam("crush", "Crush", 0.0f, 100.0f, 0.0f, "%", 0));
        for (const auto& p : lo_presets::all()) addProgram(p.name, p.values);
    }

    void prepare(double sampleRate, int) override
    {
        kSR = (float)(sampleRate >= 8000.0 && sampleRate <= 384000.0 ? sampleRate : 44100.0);
        rev_.prepare(2.2f, 50.0f);
        dl_.prepare((int)(kSR * 2.2f)); dr_.prepare((int)(kSR * 2.2f));
        pitch_.prepare(45.0f);
        liftSm_ = 1.0f - std::exp(-1.0f / (0.012f * kSR));
        outSm_ = 1.0f - std::exp(-1.0f / (0.02f * kSR));
        gateSm_ = 1.0f - std::exp(-1.0f / (0.0015f * kSR));
        tailSm_ = 1.0f - std::exp(-1.0f / (0.006f * kSR));
        dampL_.setHz(5500.0f); dampR_.setHz(5500.0f);
        dcL_.setHz(10.0f); dcR_.setHz(10.0f);
    }

    void reset() override
    {
        rev_.reset(); dl_.reset(); dr_.reset(); pitch_.reset(); dec_.reset();
        hp_.reset(); nzL_.reset(); nzR_.reset(); dampL_.reset(); dampR_.reset(); dcL_.reset(); dcR_.reset();
        L_ = 0.0f; gateG_ = 1.0f; tailG_ = 1.0f; out_ = fx::dbToGain(get(pOutput)); clock_ = 0.0; lastRevQ_ = -1;
        delayTime_ = 0.0f;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const auto& tr = ctx.transport;
        const double bpm = (tr.tempoValid && tr.bpm > 1.0) ? tr.bpm : 120.0;
        const double bps = bpm / (60.0 * kSR);                    // beats per sample
        const bool synced = tr.playing && tr.ppqValid;
        double beat = synced ? tr.ppqPos : clock_;
        const int rideIdx = getInt(pRide);
        static const double kRideBars[6] = { 0, 1, 2, 4, 8, 16 };
        const double rideBeats = kRideBars[rideIdx] * 4.0;
        const bool riding = rideIdx > 0 && tr.playing;
        const int curve = getInt(pCurve);
        const bool cut = getInt(pDrop) == 0;

        const float liftKnob = get(pLift) * 0.01f, mix = get(pMix) * 0.01f;
        const float aFilt = get(pFilter) * 0.01f, aGate = get(pGate) * 0.01f, aRev = get(pReverb) * 0.01f;
        const float aDel = get(pDelay) * 0.01f, aNoise = get(pNoise) * 0.01f, aPitch = get(pPitch) * 0.01f;
        const float aWidth = get(pWidth) * 0.01f, aCrush = get(pCrush) * 0.01f;
        const float outT = fx::dbToGain(get(pOutput));

        // dotted 1/8 echo, glided so tempo changes do not click
        const float delT = clampf((float)(0.75 * 60.0 / bpm) * kSR, 64.0f, (float)dl_.size() - 8.0f);
        if (delayTime_ <= 0.0f) delayTime_ = delT;

        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* oL = ctx.outputs[0];
        float* oR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];

        for (int off = 0; off < ctx.numFrames; off += kChunk)
        {
            const int n = std::min(kChunk, ctx.numFrames - off);

            // ---- target lift for this chunk
            float raw = liftKnob;
            if (riding && rideBeats > 0.0)
            {
                const double ph = beat / rideBeats;
                raw = (float)(ph - std::floor(ph));
                // the last 1/16 of the ride holds at the top so the drop lands on the downbeat
                raw = std::min(1.0f, raw * 1.0625f);
            }
            float tgt = shape(clampf(raw, 0.0f, 1.0f), curve);

            // ---- per-chunk coefficients (from the lift at the chunk start)
            const float Lc = L_;
            const float fHz = 20.0f * fastExp2(9.0f * aFilt * Lc * Lc * 0.6f + 9.0f * aFilt * Lc * 0.4f);   // 20 Hz .. ~10 kHz
            hp_.set(fHz, 0.707f + 2.2f * aFilt * Lc * Lc);
            const float nzHz = 300.0f * fastExp2(5.6f * Lc);
            nzL_.set(nzHz, 1.6f); nzR_.set(nzHz * 1.07f, 1.6f);
            const int rq = (int)(Lc * aRev * 24.0f);
            if (rq != lastRevQ_)
            {
                lastRevQ_ = rq;
                const float t = rq / 24.0f;
                rev_.setSize(0.8f + 1.3f * t);
                rev_.set(0.55f + 0.43f * t, 0.35f - 0.2f * t, 1.0f, 12.0f);
            }
            const float ratio = fastExp2(aPitch * Lc);              // +12 st at full
            const float pitchMix = std::min(1.0f, aPitch * Lc * 6.0f);
            const float levels = fastExp2(16.0f - 12.5f * aCrush * Lc);
            const float hold = 1.0f + 14.0f * aCrush * Lc * Lc;
            const float crushMix = std::min(1.0f, aCrush * Lc * 5.0f);
            const float revSend = aRev * std::pow(Lc, 1.3f) * 1.1f;
            const float delSend = aDel * std::pow(Lc, 1.2f);
            const float fb = clampf(0.2f + 0.62f * aDel * Lc, 0.0f, 0.86f);
            const float side = 1.0f + 1.6f * aWidth * Lc;
            const float nzLvl = aNoise * Lc * Lc * 0.22f;
            const float gDepth = aGate * std::min(1.0f, Lc * 1.6f);
            const double gRate = Lc < 0.3f ? 2.0 : (Lc < 0.6f ? 4.0 : (Lc < 0.85f ? 8.0 : 16.0));   // chops per beat
            const float hpMix = std::min(1.0f, aFilt * Lc * 25.0f);          // fully transparent at LIFT 0
            const float makeup = dbToGainF(10.0f * aFilt * Lc * Lc + 3.0f * gDepth * Lc);   // the sweep and gate take energy away: give it back
            const bool wetQuiet = cut && tgt < 0.005f && Lc < 0.02f;

            for (int i = 0; i < n; ++i)
            {
                L_ += liftSm_ * (tgt - L_);
                const float x = inL[off + i], y = inR[off + i];
                float l = x, r = y;

                // pitch rise
                if (pitchMix > 0.0f)
                {
                    float pl, pr; pitch_.run(l, r, ratio, pl, pr);
                    l = lerp(l, pl, pitchMix); r = lerp(r, pr, pitchMix);
                }
                else { float pl, pr; pitch_.run(l, r, 1.0f, pl, pr); }   // keep the buffer filled
                // crush
                if (crushMix > 0.0f)
                {
                    float cl = quantize(l, levels), cr = quantize(r, levels);
                    dec_.run(cl, cr, hold);
                    l = lerp(l, cl, crushMix); r = lerp(r, cr, crushMix);
                }
                // high-pass sweep
                hp_.l.run(l); hp_.r.run(r);
                l = lerp(l, hp_.l.hp, hpMix); r = lerp(r, hp_.r.hp, hpMix);

                // sends (tail gain mutes the returns on a Cut drop)
                tailG_ += tailSm_ * ((wetQuiet ? 0.0f : 1.0f) - tailG_);
                float rl, rr; rev_.run(l * revSend, r * revSend, rl, rr);
                delayTime_ += 0.0005f * (delT - delayTime_);
                const float el = dl_.tap(delayTime_), er = dr_.tap(delayTime_);
                dl_.push(flushDenormal(l * delSend + dampR_.run(er) * fb));        // ping-pong: each side feeds the other
                dr_.push(flushDenormal(r * delSend * 0.6f + dampL_.run(el) * fb));
                l += (rl + el) * tailG_; r += (rr + er) * tailG_;

                // gate
                const double gb = (beat + bps * (double)i) * gRate;
                const bool open = (gb - std::floor(gb)) < 0.5;
                gateG_ += gateSm_ * ((open ? 1.0f : 1.0f - gDepth) - gateG_);
                l *= gateG_; r *= gateG_;

                // width
                const float m = 0.5f * (l + r), s = 0.5f * (l - r) * side;
                l = m + s; r = m - s;

                // noise riser
                if (nzLvl > 0.0f)
                {
                    nzL_.run(rng_.bi()); nzR_.run(rng_.bi());
                    l += (nzL_.bp * 0.7f + nzL_.hp * 0.3f) * nzLvl;
                    r += (nzR_.bp * 0.7f + nzR_.hp * 0.3f) * nzLvl;
                }

                l *= makeup; r *= makeup;
                out_ += outSm_ * (outT - out_);
                oL[off + i] = safety(lerp(x, l, mix) * out_);
                oR[off + i] = safety(lerp(y, r, mix) * out_);
            }
            beat += bps * n;
        }
        if (!synced) clock_ = beat;
    }

private:
    static float shape(float v, int curve)
    {
        switch (curve)
        {
            case 1: return v * v * (0.4f + 0.6f * v);                         // slow build
            case 2: { const float u = 1.0f - v; return 1.0f - u * u * (0.4f + 0.6f * u); }   // fast build
            case 3: return std::floor(v * 8.0f + 0.001f) / 8.0f;              // 8 steps
            default: return v;
        }
    }
    static inline float safety(float y)
    {
        if (!std::isfinite(y)) return 0.0f;
        const float a = std::fabs(y);
        if (a <= 0.95f) return y;
        const float s = 0.95f + 0.05f * fastTanh((a - 0.95f) * 20.0f);
        return y < 0.0f ? -s : s;
    }

    Reverb rev_;
    Delay dl_, dr_;
    PitchShifter pitch_;
    Decimator dec_;
    StereoSvf hp_;
    Svf nzL_, nzR_;
    OnePole dampL_, dampR_, dcL_, dcR_;
    Rng rng_;
    float L_ = 0.0f, liftSm_ = 0.001f, out_ = 1.0f, outSm_ = 0.001f, gateG_ = 1.0f, gateSm_ = 0.01f, tailG_ = 1.0f, tailSm_ = 0.01f;
    float delayTime_ = 0.0f;
    double clock_ = 0.0;
    int lastRevQ_ = -1;
};

MPC_PLUGIN_ENTRY(LiftOff)
