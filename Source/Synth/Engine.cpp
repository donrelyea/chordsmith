#include "Synth/Engine.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace chordsmith {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr int kVoices = 12;
constexpr int kMaxDelay = 8192;
constexpr uint32_t kSeqTag = 1;

float midiFreq (int note)
{
    return 440.f * std::pow (2.f, (static_cast<float> (note) - 69.f) / 12.f);
}

float flushDenorm (float x)
{
    return std::fabs (x) < 1.0e-12f ? 0.f : x;
}

uint32_t noiseStep (uint32_t& seed)
{
    seed = seed * 1664525u + 1013904223u;
    return seed;
}

float noiseUnit (uint32_t& seed)
{
    return static_cast<float> (noiseStep (seed) >> 8 & 0xffff) / 32768.f - 1.f;
}

float polyBlep (float t, float dt)
{
    if (dt <= 1.0e-6f)
        return 0.f;
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.f;
    }
    if (t > 1.f - dt)
    {
        t = (t - 1.f) / dt;
        return t * t + t + t + 1.f;
    }
    return 0.f;
}

struct Adsr {
    float level = 0;
    float attack = 0.01f;
    float decay = 0.1f;
    float sustain = 0.7f;
    float release = 0.2f;
    int stage = 0; // 0 off, 1 attack, 2 decay, 3 sustain, 4 release

    void on()
    {
        stage = 1;
        if (level < 0.001f)
            level = 0;
    }

    void off()
    {
        if (stage != 0)
            stage = 4;
    }

    float next (double sr)
    {
        const float a = 1.f - std::exp (-1.f / std::max (1.f, attack * static_cast<float> (sr)));
        const float d = 1.f - std::exp (-1.f / std::max (1.f, decay * static_cast<float> (sr)));
        const float r = std::exp (-1.f / std::max (1.f, release * static_cast<float> (sr)));
        switch (stage)
        {
            case 1:
                level += a * (1.15f - level);
                if (level >= 1.f)
                {
                    level = 1.f;
                    stage = 2;
                }
                break;
            case 2:
                level += d * (sustain - level);
                if (std::fabs (level - sustain) < 0.002f)
                    stage = 3;
                break;
            case 3:
                level = sustain;
                break;
            case 4:
                level *= r;
                if (level < 0.0008f)
                {
                    level = 0;
                    stage = 0;
                }
                break;
            default:
                level = 0;
                break;
        }
        return level;
    }

    bool busy() const { return stage != 0; }
};

struct StringVoice {
    float buf[kMaxDelay] {};
    int len = 100;
    int pos = 0;
    float eta = 0;
    float x1 = 0;
    float y1 = 0;
    float loss = 0.99f;
    float holdLoss = 0.99f;
    float tone = 0;
    float toneCoef = 0.5f;
    float env = 0;
    float attackCoef = 0.2f;
    float relCoef = 0.999f;
    bool releasing = false;
    bool active = false;
    int pitch = -1;
    uint32_t tag = 0;
    uint32_t age = 0;
    float amp = 0.2f;
    int variant = 0; // 0 acoustic, 1 clean, 2 driven
    float modeA1[6] {};
    float modeA2[6] {};
    float modeB0[6] {};
    float modeZ1[6] {};
    float modeZ2[6] {};

    void setupMode (int i, float freq, float tau, float amount, double sr)
    {
        const float w = 2.f * kPi * freq / static_cast<float> (sr);
        const float r = std::exp (-1.f / (tau * static_cast<float> (sr)));
        modeA1[i] = -2.f * r * std::cos (w);
        modeA2[i] = r * r;
        modeB0[i] = (1.f - r) * amount;
        modeZ1[i] = modeZ2[i] = 0;
    }

    void start (int note, float velocity, double sr, int var, uint32_t noiseSeed)
    {
        variant = var;
        pitch = note;
        releasing = false;
        env = 0;
        tone = 0;
        active = true;
        const float freq = std::max (40.f, midiFreq (note));
        toneCoef = var == 0 ? 0.48f : (var == 1 ? 0.72f : 0.84f);
        const float toneGD = (1.f - toneCoef) / std::max (0.2f, toneCoef);
        float target = static_cast<float> (sr) / freq - toneGD;
        if (target < 3.f)
            target = 3.f;
        len = std::clamp (static_cast<int> (std::floor (target)), 2, kMaxDelay - 1);
        float delayFrac = target - static_cast<float> (len);
        if (delayFrac < 0.08f && len > 3)
        {
            --len;
            delayFrac += 1.f;
        }
        eta = (1.f - delayFrac) / (1.f + delayFrac);
        x1 = y1 = 0;
        pos = 0;
        for (int i = 0; i < kMaxDelay; ++i)
            buf[i] = 0;
        float y = 0;
        const float cut = var == 0 ? 0.42f : 0.2f;
        const int burst = std::max (4, len / (var == 2 ? 6 : 3));
        uint32_t seed = noiseSeed;
        for (int i = 0; i < len; ++i)
        {
            const float n = noiseUnit (seed);
            y += cut * (n - y);
            const float window = i < burst ? std::sin (kPi * static_cast<float> (i) / static_cast<float> (burst)) : 0.f;
            buf[i] = y * window;
        }
        const float pickF = var == 2 ? 0.1f : (var == 1 ? 0.15f : 0.22f);
        const int pick = std::clamp (static_cast<int> (pickF * static_cast<float> (len)), 1, len - 1);
        for (int i = len - 1; i >= pick; --i)
            buf[i] -= 0.88f * buf[i - pick];
        float peak = 1.0e-6f;
        for (int i = 0; i < len; ++i)
            peak = std::max (peak, std::fabs (buf[i]));
        const float g = (0.55f / peak) * (0.35f + 0.65f * velocity);
        for (int i = 0; i < len; ++i)
            buf[i] *= g;

        float decayT = var == 0 ? 9.0f : (var == 2 ? 5.5f : 8.0f);
        decayT *= std::clamp (std::pow (220.f / freq, 0.28f), 0.55f, 2.2f);
        holdLoss = std::pow (0.0015f, 1.f / (decayT * freq));
        loss = holdLoss;
        attackCoef = 1.f - std::exp (-1.f / static_cast<float> (sr * 0.003));
        relCoef = std::exp (-1.f / static_cast<float> (sr * (var == 0 ? 0.09f : 0.06f)));
        amp = var == 0 ? 0.9f : (var == 1 ? 0.62f : 0.5f);

        if (var == 0)
        {
            setupMode (0, 98.f, 0.09f, 0.9f, sr);
            setupMode (1, 185.f, 0.07f, 0.55f, sr);
            setupMode (2, 248.f, 0.05f, 0.4f, sr);
            setupMode (3, 330.f, 0.04f, 0.28f, sr);
            setupMode (4, 470.f, 0.03f, 0.16f, sr);
            setupMode (5, 720.f, 0.025f, 0.08f, sr);
        }
    }

    void release (double sr)
    {
        if (! active || releasing)
            return;
        releasing = true;
        const float freq = std::max (40.f, midiFreq (pitch));
        loss = std::pow (0.001f, 1.f / (0.12f * freq));
    }

    float tick (double sr)
    {
        if (! active)
            return 0.f;
        const float s = buf[pos];
        const float fd = eta * s + x1 - eta * y1;
        x1 = s;
        y1 = flushDenorm (fd);
        tone += toneCoef * (fd - tone);
        tone = flushDenorm (tone);
        const float y = loss * tone;
        buf[pos] = y;
        pos++;
        if (pos >= len)
            pos = 0;
        env += attackCoef * (1.f - env);
        float out = y;
        if (variant == 0)
        {
            float body = 0.f;
            for (int i = 0; i < 6; ++i)
            {
                const float o = modeB0[i] * out - modeA1[i] * modeZ1[i] - modeA2[i] * modeZ2[i];
                modeZ2[i] = modeZ1[i];
                modeZ1[i] = flushDenorm (o);
                body += o;
            }
            out = out * 0.72f + body * 1.15f;
        }
        if (releasing)
            env *= relCoef;
        out *= env * amp;
        if (releasing && env < 0.001f)
            active = false;
        if (! std::isfinite (out))
        {
            active = false;
            return 0.f;
        }
        return out;
    }
};

struct PianoVoice {
    static constexpr int kPartials = 10;
    struct Bank {
        float phase[kPartials] {};
        float incr[kPartials] {};
        float amp[kPartials] {};
        float decay[kPartials] {};
        float attack[kPartials] {};
        float attackDec[kPartials] {};
        int n = 0;
    };
    Bank bank[3];
    int nStrings = 1;
    float noise = 0;
    float noiseDec = 0;
    float noiseLp = 0;
    uint32_t seed = 1;
    bool active = false;
    bool releasing = false;
    float rel = 1;
    int pitch = -1;
    uint32_t tag = 0;
    uint32_t age = 0;
    float pan = 0;

    void start (int note, float velocity, double sr, uint32_t noiseSeed)
    {
        pitch = note;
        active = true;
        releasing = false;
        seed = noiseSeed;
        noise = 0.12f * velocity * velocity;
        noiseDec = std::exp (-1.f / static_cast<float> (sr * 0.018));
        noiseLp = 0;
        rel = std::exp (-1.f / static_cast<float> (sr * 0.45));
        nStrings = note < 40 ? 1 : (note < 58 ? 2 : 3);
        const float f0 = std::max (20.f, midiFreq (note));
        float B = 0.00006f + 0.0004f * std::pow (2.f, (46.f - static_cast<float> (note)) / 12.f);
        B = std::clamp (B, 0.00004f, 0.0045f);
        int nPart = 5 + static_cast<int> (velocity * 6.f);
        nPart = std::clamp (nPart, 5, kPartials);
        const float nyq = static_cast<float> (sr) * 0.47f;
        float baseT = 3.6f * std::clamp (std::pow (2.f, (60.f - static_cast<float> (note)) / 20.f), 0.4f, 3.8f);
        if (note < 40)
            baseT *= 1.35f;
        for (int s = 0; s < nStrings; ++s)
        {
            const float cents = (static_cast<float> (s) - 0.5f * static_cast<float> (nStrings - 1)) * (1.4f + 1.8f * velocity);
            const float ratio = std::pow (2.f, cents / 1200.f);
            auto& b = bank[s];
            b.n = 0;
            for (int k = 1; k <= nPart; ++k)
            {
                const float f = f0 * ratio * static_cast<float> (k) * std::sqrt (1.f + B * static_cast<float> (k * k));
                if (f >= nyq)
                    break;
                const int i = b.n++;
                b.phase[i] = std::fmod (0.17f * static_cast<float> (s + 1) * static_cast<float> (k), 1.f);
                b.incr[i] = f / static_cast<float> (sr);
                float pk = 1.f / std::pow (static_cast<float> (k), 1.18f);
                if (k > 1)
                    pk *= 0.4f + 0.85f * std::pow (velocity, 1.15f);
                b.amp[i] = pk;
                float tk = baseT / (1.f + static_cast<float> (k - 1) * 0.62f);
                tk = std::max (0.08f, tk);
                b.decay[i] = std::exp (-1.f / (tk * static_cast<float> (sr)));
                b.attack[i] = k >= 4 ? pk * (0.4f + velocity) : 0.f;
                b.attackDec[i] = std::exp (-1.f / (static_cast<float> (sr) * (0.02f + 0.008f * static_cast<float> (k))));
            }
            float sum = 0;
            for (int i = 0; i < b.n; ++i)
                sum += b.amp[i] + b.attack[i] * 0.3f;
            const float norm = (sum > 1.0e-6f ? 0.28f / sum : 0.f) / std::sqrt (static_cast<float> (nStrings));
            const float velScale = 0.25f + 0.75f * std::pow (velocity, 1.2f);
            for (int i = 0; i < b.n; ++i)
            {
                b.amp[i] *= norm * velScale;
                b.attack[i] *= norm * velScale;
            }
        }
        pan = nStrings == 1 ? 0.f : 0.12f;
    }

    void release()
    {
        if (active)
            releasing = true;
    }

    void tick (double sr, float& left, float& right)
    {
        (void) sr;
        if (! active)
            return;
        float acc = 0.f;
        for (int s = 0; s < nStrings; ++s)
        {
            auto& b = bank[s];
            float y = 0.f;
            const float side = nStrings == 1 ? 0.f : ((static_cast<float> (s) / static_cast<float> (nStrings - 1)) - 0.5f);
            for (int i = 0; i < b.n; ++i)
            {
                b.phase[i] += b.incr[i];
                if (b.phase[i] >= 1.f)
                    b.phase[i] -= 1.f;
                const float a = b.amp[i] + b.attack[i];
                y += a * std::sin (2.f * kPi * b.phase[i]);
                b.amp[i] *= b.decay[i];
                b.attack[i] *= b.attackDec[i];
                if (releasing)
                    b.amp[i] *= rel;
            }
            const float lGain = 0.82f - side * pan;
            const float rGain = 0.82f + side * pan;
            left += y * lGain;
            right += y * rGain;
            acc += std::fabs (b.amp[0]);
        }
        const float n = noiseUnit (seed);
        noiseLp += 0.35f * (n - noiseLp);
        const float hp = n - noiseLp;
        const float hammer = hp * noise;
        left += hammer;
        right += hammer;
        noise *= noiseDec;
        if ((acc < 1.0e-5f && noise < 1.0e-4f) || ! std::isfinite (acc))
            active = false;
    }
};

struct SubVoice {
    float phase[4] {};
    float ic1 = 0;
    float ic2 = 0;
    Adsr env;
    float fEnv = 0;
    float fDec = 0.01f;
    float fStart = 2000;
    float fEnd = 400;
    float res = 0.2f;
    int nOsc = 1;
    float detune[3] { 1, 1, 1 };
    float gain = 0.2f;
    int kind = 0; // 0 pad 1 saw 2 synth bass 3 finger
    bool active = false;
    bool releasing = false;
    int pitch = -1;
    uint32_t tag = 0;
    uint32_t age = 0;
    float vel = 0.8f;
    float harmEnv = 1;

    void start (int note, float velocity, double sr, SoundId id)
    {
        pitch = note;
        vel = velocity;
        active = true;
        releasing = false;
        ic1 = ic2 = 0;
        harmEnv = 1;
        for (int i = 0; i < 4; ++i)
            phase[i] = 0.01f * static_cast<float> (i + 1);
        env = {};
        env.on();
        const float freq = midiFreq (note);
        if (id == SoundId::Pad)
        {
            kind = 0;
            nOsc = 3;
            detune[0] = std::pow (2.f, -8.f / 1200.f);
            detune[1] = 1.f;
            detune[2] = std::pow (2.f, 8.f / 1200.f);
            env.attack = 0.45f;
            env.decay = 0.6f;
            env.sustain = 0.78f;
            env.release = 1.3f;
            fStart = 1800.f + 1200.f * velocity;
            fEnd = 700.f + 300.f * velocity;
            fDec = std::exp (-1.f / static_cast<float> (sr * 0.8f));
            res = 0.18f;
            gain = 0.16f;
        }
        else if (id == SoundId::SawPoly)
        {
            kind = 1;
            nOsc = 2;
            detune[0] = std::pow (2.f, -7.f / 1200.f);
            detune[1] = std::pow (2.f, 7.f / 1200.f);
            env.attack = 0.012f;
            env.decay = 0.22f;
            env.sustain = 0.62f;
            env.release = 0.35f;
            fStart = 2800.f + 2200.f * velocity;
            fEnd = 900.f + 500.f * velocity;
            fDec = std::exp (-1.f / static_cast<float> (sr * 0.22f));
            res = 0.28f;
            gain = 0.18f;
        }
        else if (id == SoundId::SynthBass)
        {
            kind = 2;
            nOsc = 1;
            detune[0] = 1.f;
            env.attack = 0.004f;
            env.decay = 0.18f;
            env.sustain = 0.72f;
            env.release = 0.12f;
            fStart = 900.f + 1400.f * velocity;
            fEnd = std::max (80.f, freq * 1.6f);
            fDec = std::exp (-1.f / static_cast<float> (sr * 0.16f));
            res = 0.38f;
            gain = 0.42f;
        }
        else
        {
            kind = 3;
            nOsc = 1;
            env.attack = 0.003f;
            env.decay = 0.16f;
            env.sustain = 0.55f;
            env.release = 0.1f;
            fStart = 700.f;
            fEnd = 500.f;
            fDec = std::exp (-1.f / static_cast<float> (sr * 0.2f));
            res = 0.08f;
            gain = 0.48f;
        }
        fEnv = 1.f;
        (void) freq;
    }

    void release()
    {
        releasing = true;
        env.off();
    }

    float svf (float x, float cutoff, double sr)
    {
        const float fc = std::clamp (cutoff, 25.f, static_cast<float> (sr) * 0.45f);
        const float g = std::tan (kPi * fc / static_cast<float> (sr));
        const float q = 0.55f + res * 6.5f;
        const float k = 1.f / q;
        const float a1 = 1.f / (1.f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flushDenorm (2.f * v1 - ic1);
        ic2 = flushDenorm (2.f * v2 - ic2);
        ic1 = std::clamp (ic1, -3.f, 3.f);
        ic2 = std::clamp (ic2, -3.f, 3.f);
        return v2;
    }

    void tick (double sr, float& left, float& right)
    {
        if (! active)
            return;
        const float e = env.next (sr);
        if (! env.busy() && e < 0.0008f)
        {
            active = false;
            return;
        }
        const float freq = midiFreq (pitch);
        float osc = 0.f;
        if (kind == 3)
        {
            phase[0] += freq / static_cast<float> (sr);
            phase[1] += (freq * 2.f) / static_cast<float> (sr);
            phase[2] += (freq * 3.f) / static_cast<float> (sr);
            for (int i = 0; i < 3; ++i)
                if (phase[i] >= 1.f)
                    phase[i] -= 1.f;
            harmEnv *= std::exp (-1.f / static_cast<float> (sr * 0.18f));
            osc = std::sin (2.f * kPi * phase[0]) * 0.85f
                  + std::sin (2.f * kPi * phase[1]) * 0.28f * harmEnv
                  + std::sin (2.f * kPi * phase[2]) * 0.08f * harmEnv;
        }
        else
        {
            for (int i = 0; i < nOsc; ++i)
            {
                const float dt = freq * detune[i] / static_cast<float> (sr);
                float t = phase[i];
                float s = 2.f * t - 1.f;
                s -= polyBlep (t, dt);
                phase[i] += dt;
                if (phase[i] >= 1.f)
                    phase[i] -= 1.f;
                osc += s;
            }
            osc /= static_cast<float> (nOsc);
            if (kind == 2)
            {
                phase[3] += (freq * 0.5f) / static_cast<float> (sr);
                if (phase[3] >= 1.f)
                    phase[3] -= 1.f;
                osc = osc * 0.55f + std::sin (2.f * kPi * phase[3]) * 0.7f;
            }
        }
        const float cutoff = fEnd + (fStart - fEnd) * fEnv;
        fEnv *= fDec;
        float y = osc;
        if (kind != 3)
            y = svf (osc * (kind == 2 ? 1.3f : 1.f), cutoff, sr);
        else
            y = svf (osc, std::min (1800.f, cutoff), sr);
        if (kind == 2)
            y = std::tanh (y * 1.4f);
        y *= e * gain * (0.55f + 0.45f * vel);
        if (! std::isfinite (y))
        {
            active = false;
            return;
        }
        const float pan = kind == 0 ? 0.08f : 0.02f;
        left += y * (1.f - pan);
        right += y * (1.f + pan);
    }
};

struct Drums {
    float kickPhase = 0;
    float kickEnv = 0;
    float kickClick = 0;
    float snareEnv = 0;
    float snareTone = 0;
    float snarePhase = 0;
    float hatEnv = 0;
    float hatOpen = 0;
    float hatHp = 0;
    float hatHp2 = 0;
    uint32_t seed = 3;

    void trigger (int pitch, float vel)
    {
        if (pitch < 38)
        {
            kickEnv = vel;
            kickClick = vel;
            kickPhase = 0;
        }
        else if (pitch < 42)
        {
            snareEnv = vel;
            snareTone = vel;
            snarePhase = 0;
        }
        else
        {
            hatEnv = vel;
            hatOpen = pitch >= 46 ? 1.f : 0.f;
        }
    }

    void process (float* left, float* right, int n, double sr)
    {
        const float kickDec = std::exp (-1.f / static_cast<float> (sr * 0.20f));
        const float clickDec = std::exp (-1.f / static_cast<float> (sr * 0.004f));
        const float snareDec = std::exp (-1.f / static_cast<float> (sr * 0.16f));
        const float toneDec = std::exp (-1.f / static_cast<float> (sr * 0.11f));
        const float hatClosed = std::exp (-1.f / static_cast<float> (sr * 0.04f));
        const float hatOpenDec = std::exp (-1.f / static_cast<float> (sr * 0.22f));
        for (int i = 0; i < n; ++i)
        {
            const float kFreq = 46.f + 150.f * kickEnv * kickEnv;
            kickPhase += kFreq / static_cast<float> (sr);
            if (kickPhase >= 1.f)
                kickPhase -= 1.f;
            const float click = noiseUnit (seed) * kickClick;
            const float kick = std::sin (2.f * kPi * kickPhase) * kickEnv * 0.9f + click * 0.28f;
            kickEnv *= kickDec;
            kickClick *= clickDec;

            snarePhase += 188.f / static_cast<float> (sr);
            if (snarePhase >= 1.f)
                snarePhase -= 1.f;
            const float nz = noiseUnit (seed);
            const float sn = std::sin (2.f * kPi * snarePhase) * snareTone * 0.45f + (nz - hatHp) * snareEnv * 0.5f;
            snareEnv *= snareDec;
            snareTone *= toneDec;

            const float hn = noiseUnit (seed);
            const float hp1 = hn - hatHp;
            hatHp = hn;
            const float hp2 = hp1 - hatHp2;
            hatHp2 = hp1;
            const float metal = std::sin (2.f * kPi * std::fmod (kickPhase * 17.f + snarePhase * 9.f, 1.f));
            const float hat = hp2 * hatEnv * (0.55f + 0.2f * metal);
            hatEnv *= hatOpen > 0.5f ? hatOpenDec : hatClosed;

            const float d = kick + sn + hat * 0.55f;
            left[i] += d;
            right[i] += d;
        }
    }
};

struct OnePole {
    float z = 0;
    float low (float x, float coef)
    {
        z += coef * (x - z);
        z = flushDenorm (z);
        return z;
    }
    float high (float x, float coef) { return x - low (x, coef); }
};

float coefFor (float hz, double sr)
{
    return 1.f - std::exp (-2.f * kPi * hz / static_cast<float> (sr));
}

struct Chorus {
    std::vector<float> buf;
    int write = 0;
    float phase = 0;
    void prepare (double sr)
    {
        buf.assign (static_cast<size_t> (std::max (64.0, sr * 0.05)), 0.f);
        write = 0;
        phase = 0;
    }
    void process (float& l, float& r, float rate, float depthSec, float mix, double sr)
    {
        if (buf.empty())
            return;
        const int n = static_cast<int> (buf.size());
        buf[static_cast<size_t> (write)] = 0.5f * (l + r);
        phase += rate / static_cast<float> (sr);
        if (phase >= 1.f)
            phase -= 1.f;
        auto readAt = [&] (float seconds) {
            float d = seconds * static_cast<float> (sr);
            d = std::clamp (d, 1.f, static_cast<float> (n - 2));
            float rp = static_cast<float> (write) - d;
            while (rp < 0)
                rp += static_cast<float> (n);
            const int i0 = static_cast<int> (rp) % n;
            const int i1 = (i0 + 1) % n;
            const float f = rp - std::floor (rp);
            return buf[static_cast<size_t> (i0)] * (1.f - f) + buf[static_cast<size_t> (i1)] * f;
        };
        const float lfo = 0.5f + 0.5f * std::sin (2.f * kPi * phase);
        const float lfo2 = 0.5f + 0.5f * std::sin (2.f * kPi * phase + 1.9f);
        const float wetL = readAt (0.013f + depthSec * lfo);
        const float wetR = readAt (0.015f + depthSec * lfo2);
        l = l * (1.f - mix) + wetL * mix;
        r = r * (1.f - mix) + wetR * mix;
        write++;
        if (write >= n)
            write = 0;
    }
};

struct Reverb {
    struct Comb {
        std::vector<float> buf;
        int idx = 0;
        float filter = 0;
        float damp = 0.35f;
        float feed = 0.82f;
        void setup (int n)
        {
            buf.assign (static_cast<size_t> (std::max (8, n)), 0.f);
            idx = 0;
            filter = 0;
        }
        float process (float x)
        {
            const float y = buf[static_cast<size_t> (idx)];
            filter = y * (1.f - damp) + filter * damp;
            filter = flushDenorm (filter);
            buf[static_cast<size_t> (idx)] = flushDenorm (x + filter * feed);
            if (++idx >= static_cast<int> (buf.size()))
                idx = 0;
            return y;
        }
    };
    struct Allpass {
        std::vector<float> buf;
        int idx = 0;
        void setup (int n)
        {
            buf.assign (static_cast<size_t> (std::max (8, n)), 0.f);
            idx = 0;
        }
        float process (float x)
        {
            const float y = buf[static_cast<size_t> (idx)];
            const float out = y - x * 0.5f;
            buf[static_cast<size_t> (idx)] = flushDenorm (x + y * 0.5f);
            if (++idx >= static_cast<int> (buf.size()))
                idx = 0;
            return out;
        }
    };
    Comb combL[4];
    Comb combR[4];
    Allpass apL[2];
    Allpass apR[2];

    void prepare (double sr)
    {
        const float scale = static_cast<float> (sr / 44100.0);
        const int l[4] = { 1116, 1188, 1277, 1356 };
        const int r[4] = { 1139, 1211, 1300, 1380 };
        for (int i = 0; i < 4; ++i)
        {
            combL[i].setup (static_cast<int> (l[i] * scale));
            combR[i].setup (static_cast<int> (r[i] * scale));
            combL[i].feed = combR[i].feed = 0.8f;
            combL[i].damp = combR[i].damp = 0.32f;
        }
        apL[0].setup (static_cast<int> (225 * scale));
        apL[1].setup (static_cast<int> (341 * scale));
        apR[0].setup (static_cast<int> (241 * scale));
        apR[1].setup (static_cast<int> (353 * scale));
    }

    void process (float* left, float* right, const float* sendL, const float* sendR, int n, float wet)
    {
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            for (int c = 0; c < 4; ++c)
            {
                l += combL[c].process (sendL[i]);
                r += combR[c].process (sendR[i]);
            }
            l *= 0.25f;
            r *= 0.25f;
            l = apL[1].process (apL[0].process (l));
            r = apR[1].process (apR[0].process (r));
            left[i] += l * wet;
            right[i] += r * wet;
        }
    }
};

bool isGuitar (SoundId id)
{
    return id == SoundId::AcousticGuitar || id == SoundId::ElectricClean || id == SoundId::ElectricDriven;
}
bool isPiano (SoundId id) { return id == SoundId::Piano; }
bool isSub (SoundId id)
{
    return id == SoundId::Pad || id == SoundId::SawPoly || id == SoundId::SynthBass || id == SoundId::SimpleBass;
}

struct PartSynth {
    SoundId sound = SoundId::Piano;
    StringVoice strings[kVoices];
    PianoVoice pianos[kVoices];
    SubVoice subs[kVoices];
    uint32_t age = 1;
    OnePole hp;
    OnePole lp;
    OnePole presence;
    Chorus chorus;
    float sendAmount = 0.15f;

    void prepare (double sr) { chorus.prepare (sr); }

    void silence()
    {
        for (auto& v : strings)
            v.active = false;
        for (auto& v : pianos)
            v.active = false;
        for (auto& v : subs)
            v.active = false;
    }

    template <typename V>
    V* allocate (V* voices)
    {
        V* freeVoice = nullptr;
        V* oldest = &voices[0];
        for (int i = 0; i < kVoices; ++i)
        {
            if (! voices[i].active && freeVoice == nullptr)
                freeVoice = &voices[i];
            if (voices[i].age < oldest->age)
                oldest = &voices[i];
        }
        V* v = freeVoice != nullptr ? freeVoice : oldest;
        v->age = ++age;
        v->active = true;
        return v;
    }

    void noteOn (int pitch, int velocity, uint32_t tag, double sr)
    {
        const float vel = std::clamp (static_cast<float> (velocity) / 127.f, 0.05f, 1.f);
        const uint32_t seed = static_cast<uint32_t> (pitch * 997 + velocity * 13 + static_cast<int> (sound) * 17 + 1);
        if (isGuitar (sound))
        {
            auto* v = allocate (strings);
            const int variant = sound == SoundId::AcousticGuitar ? 0 : (sound == SoundId::ElectricClean ? 1 : 2);
            v->tag = tag;
            v->start (pitch, vel, sr, variant, seed);
            v->tag = tag;
        }
        else if (isPiano (sound))
        {
            auto* v = allocate (pianos);
            v->tag = tag;
            v->start (pitch, vel, sr, seed);
            v->tag = tag;
        }
        else
        {
            auto* v = allocate (subs);
            v->tag = tag;
            v->start (pitch, vel, sr, sound);
            v->tag = tag;
        }
    }

    template <typename V>
    void releaseOne (V* voices, int pitch, uint32_t tag)
    {
        V* best = nullptr;
        for (int i = 0; i < kVoices; ++i)
        {
            if (voices[i].active && voices[i].pitch == pitch && voices[i].tag == tag && ! voices[i].releasing)
            {
                if (best == nullptr || voices[i].age < best->age)
                    best = &voices[i];
            }
        }
        if (best != nullptr)
            best->release();
    }

    void noteOff (int pitch, uint32_t tag, double sr)
    {
        if (isGuitar (sound))
        {
            StringVoice* best = nullptr;
            for (auto& v : strings)
            {
                if (v.active && v.pitch == pitch && v.tag == tag && ! v.releasing)
                    if (best == nullptr || v.age < best->age)
                        best = &v;
            }
            if (best != nullptr)
                best->release (sr);
        }
        else if (isPiano (sound))
            releaseOne (pianos, pitch, tag);
        else
            releaseOne (subs, pitch, tag);
    }

    template <typename V>
    void releaseAll (V* voices, uint32_t tag, bool anyTag)
    {
        for (int i = 0; i < kVoices; ++i)
            if (voices[i].active && (anyTag || voices[i].tag == tag))
                voices[i].release();
    }

    void releaseTag (uint32_t tag, bool anyTag, double sr)
    {
        if (isGuitar (sound))
        {
            for (auto& v : strings)
                if (v.active && (anyTag || v.tag == tag))
                    v.release (sr);
        }
        else if (isPiano (sound))
            releaseAll (pianos, tag, anyTag);
        else
            releaseAll (subs, tag, anyTag);
    }

    void process (float* left, float* right, int n, double sr, float sendScale, float* sendL, float* sendR)
    {
        std::fill (left, left + n, 0.f);
        std::fill (right, right + n, 0.f);
        if (isGuitar (sound))
        {
            for (int i = 0; i < n; ++i)
            {
                float mono = 0.f;
                for (auto& v : strings)
                    if (v.active)
                        mono += v.tick (sr);
                float y = mono;
                if (sound == SoundId::ElectricClean)
                    y = std::tanh (y * 1.65f) * 0.85f;
                else if (sound == SoundId::ElectricDriven)
                {
                    float d = y * 6.5f;
                    d = d + 0.18f * d * d;
                    y = std::tanh (d) * 0.42f;
                }
                const float hpC = coefFor (sound == SoundId::AcousticGuitar ? 50.f : 90.f, sr);
                const float lpC = coefFor (sound == SoundId::ElectricDriven ? 3400.f : (sound == SoundId::ElectricClean ? 5600.f : 9000.f), sr);
                y = hp.high (y, hpC);
                const float low = lp.low (y, lpC);
                if (sound == SoundId::ElectricDriven)
                {
                    const float pres = presence.high (y, coefFor (2200.f, sr));
                    y = low + pres * 0.18f;
                }
                else
                    y = low;
                const float width = 0.04f;
                left[i] = y * (1.f - width);
                right[i] = y * (1.f + width);
            }
            if (sound == SoundId::ElectricClean || sound == SoundId::AcousticGuitar)
            {
                for (int i = 0; i < n; ++i)
                    chorus.process (left[i], right[i], sound == SoundId::AcousticGuitar ? 0.25f : 0.33f,
                                    0.0035f, sound == SoundId::AcousticGuitar ? 0.12f : 0.22f, sr);
            }
            sendAmount = sound == SoundId::AcousticGuitar ? 0.18f : 0.12f;
        }
        else if (isPiano (sound))
        {
            for (int i = 0; i < n; ++i)
            {
                float l = 0, r = 0;
                for (auto& v : pianos)
                    if (v.active)
                        v.tick (sr, l, r);
                left[i] = l;
                right[i] = r;
            }
            sendAmount = 0.2f;
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                float l = 0, r = 0;
                for (auto& v : subs)
                    if (v.active)
                        v.tick (sr, l, r);
                left[i] = l;
                right[i] = r;
            }
            if (sound == SoundId::Pad || sound == SoundId::SawPoly)
            {
                const float mix = sound == SoundId::Pad ? 0.38f : 0.18f;
                const float depth = sound == SoundId::Pad ? 0.0045f : 0.003f;
                for (int i = 0; i < n; ++i)
                    chorus.process (left[i], right[i], 0.18f, depth, mix, sr);
            }
            sendAmount = sound == SoundId::Pad ? 0.42f : (sound == SoundId::SawPoly ? 0.2f : 0.08f);
        }
        for (int i = 0; i < n; ++i)
        {
            sendL[i] += left[i] * sendAmount * sendScale;
            sendR[i] += right[i] * sendAmount * sendScale;
        }
    }
};

struct Trig {
    int offset;
    int order;
    Part part;
    int pitch;
    int vel;
    uint32_t tag;
    bool allOff;
};

} // namespace

struct Engine::Impl {
    double sr = 44100;
    int maxBlock = 512;
    PartSynth chords;
    PartSynth bass;
    PartSynth melody;
    Drums drums;
    Reverb reverb;
    Mix mix;
    std::vector<float> bufL, bufR, sendL, sendR;
    std::vector<Trig> trigScratch;
    bool prepared = false;

    PartSynth* partFor (Part p)
    {
        if (p == Part::Bass)
            return &bass;
        if (p == Part::Melody)
            return &melody;
        if (p == Part::Chords)
            return &chords;
        return nullptr;
    }

    void ensure (int n)
    {
        if (static_cast<int> (bufL.size()) < n)
        {
            bufL.assign (static_cast<size_t> (n), 0.f);
            bufR.assign (static_cast<size_t> (n), 0.f);
            sendL.assign (static_cast<size_t> (n), 0.f);
            sendR.assign (static_cast<size_t> (n), 0.f);
        }
    }

    void applyMixSounds()
    {
        auto adopt = [] (PartSynth& p, SoundId id) {
            if (p.sound != id)
            {
                p.silence();
                p.sound = id;
            }
        };
        adopt (chords, mix.chordSound);
        adopt (bass, mix.bassSound);
        adopt (melody, mix.melodySound);
    }

    void renderChunk (float* left, float* right, int n)
    {
        if (! prepared || n <= 0)
            return;
        ensure (n);
        std::fill (sendL.begin(), sendL.begin() + n, 0.f);
        std::fill (sendR.begin(), sendR.begin() + n, 0.f);
        auto mixPart = [&] (PartSynth& p, bool on, float gain) {
            p.process (bufL.data(), bufR.data(), n, sr, on ? gain : 0.f, sendL.data(), sendR.data());
            if (! on)
                return;
            for (int i = 0; i < n; ++i)
            {
                left[i] += bufL[static_cast<size_t> (i)] * gain;
                right[i] += bufR[static_cast<size_t> (i)] * gain;
            }
        };
        mixPart (chords, mix.chordOn, mix.chord);
        mixPart (bass, mix.bassOn, mix.bass);
        mixPart (melody, mix.melodyOn, mix.melody);
        if (mix.drumOn)
        {
            std::fill (bufL.begin(), bufL.begin() + n, 0.f);
            std::fill (bufR.begin(), bufR.begin() + n, 0.f);
            drums.process (bufL.data(), bufR.data(), n, sr);
            for (int i = 0; i < n; ++i)
            {
                left[i] += bufL[static_cast<size_t> (i)] * mix.drum;
                right[i] += bufR[static_cast<size_t> (i)] * mix.drum;
                sendL[static_cast<size_t> (i)] += bufL[static_cast<size_t> (i)] * mix.drum * 0.08f;
                sendR[static_cast<size_t> (i)] += bufR[static_cast<size_t> (i)] * mix.drum * 0.08f;
            }
        }
        reverb.process (left, right, sendL.data(), sendR.data(), n, 0.28f);
        for (int i = 0; i < n; ++i)
        {
            float l = left[i];
            float r = right[i];
            if (l > 1.15f || l < -1.15f)
                l = std::tanh (l);
            if (r > 1.15f || r < -1.15f)
                r = std::tanh (r);
            left[i] = l;
            right[i] = r;
        }
    }
};

Engine::Engine() : impl (new Impl) {}
Engine::~Engine() { delete impl; }

void Engine::prepare (double sampleRate, int maxBlock)
{
    impl->sr = sampleRate > 1 ? sampleRate : 44100;
    impl->maxBlock = std::max (64, maxBlock);
    impl->chords.prepare (impl->sr);
    impl->bass.prepare (impl->sr);
    impl->melody.prepare (impl->sr);
    impl->reverb.prepare (impl->sr);
    impl->ensure (std::max (impl->maxBlock, 8192));
    impl->trigScratch.reserve (4096);
    impl->prepared = true;
}

void Engine::reset()
{
    impl->chords.silence();
    impl->bass.silence();
    impl->melody.silence();
    impl->drums = {};
    impl->reverb.prepare (impl->sr);
}

void Engine::setMix (const Mix& mix) { impl->mix = mix; }

double Engine::sampleRate() const { return impl->sr; }

void Engine::noteOn (Part part, int pitch, int velocity, uint32_t tag)
{
    impl->applyMixSounds();
    if (auto* p = impl->partFor (part))
        p->noteOn (pitch, velocity, tag, impl->sr);
    else if (part == Part::Drums)
        impl->drums.trigger (pitch, std::clamp (velocity / 127.f, 0.f, 1.f));
}

void Engine::noteOff (Part part, int pitch, uint32_t tag)
{
    if (auto* p = impl->partFor (part))
        p->noteOff (pitch, tag, impl->sr);
}

void Engine::releaseTag (uint32_t tag)
{
    const bool any = false;
    impl->chords.releaseTag (tag, any, impl->sr);
    impl->bass.releaseTag (tag, any, impl->sr);
    impl->melody.releaseTag (tag, any, impl->sr);
}

void Engine::process (float* left, float* right, int numSamples)
{
    impl->applyMixSounds();
    impl->renderChunk (left, right, numSamples);
}

bool Engine::renderPhrase (float* left, float* right, int numSamples, const Phrase& phrase, double startBeat,
                           double beatsPerSample, bool loop, const LiveEvent* live, int numLive, double* beatOut,
                           bool playPhrase)
{
    if (left == nullptr || right == nullptr || numSamples <= 0)
        return false;
    std::fill (left, left + numSamples, 0.f);
    std::fill (right, right + numSamples, 0.f);
    impl->applyMixSounds();
    if (! impl->prepared)
        prepare (44100, std::max (numSamples, 512));

    const double phraseLen = std::max (0.25, phraseLengthBeats (phrase.settings));
    const double bps = std::max (1.0e-8, beatsPerSample);
    auto& trigs = impl->trigScratch;
    trigs.clear();

    auto addNotes = [&] (const std::vector<NoteEvent>& notes, Part part, double regionStart, double regionEnd, int origin) {
        for (const auto& note : notes)
        {
            auto map = [&] (double beat, int order, int vel) {
                if (beat < regionStart || beat >= regionEnd - 1.0e-9)
                    return;
                int off = origin + static_cast<int> (std::floor ((beat - regionStart) / bps + 1.0e-9));
                off = std::clamp (off, 0, numSamples - 1);
                Trig t;
                t.offset = off;
                t.order = order;
                t.part = part;
                t.pitch = note.pitch;
                t.vel = vel;
                t.tag = kSeqTag;
                t.allOff = false;
                trigs.push_back (t);
            };
            map (note.startBeat, 2, note.velocity);
            map (note.startBeat + note.durationBeats, 1, 0);
        }
    };

    double beat = startBeat;
    if (beat < 0)
        beat = 0;
    int pos = 0;
    bool finished = false;
    while (playPhrase && pos < numSamples)
    {
        if (beat >= phraseLen - 1.0e-8)
        {
            if (! loop)
            {
                finished = true;
                Trig t;
                t.offset = pos;
                t.order = 0;
                t.allOff = true;
                t.tag = kSeqTag;
                trigs.push_back (t);
                break;
            }
            beat = std::fmod (beat, phraseLen);
        }
        const double remain = phraseLen - beat;
        int until = static_cast<int> (std::floor (remain / bps));
        if (until < 1)
            until = 1;
        const int can = std::min (numSamples - pos, until);
        const double regionEnd = std::min (phraseLen, beat + static_cast<double> (can) * bps + 1.0e-8);
        addNotes (phrase.chordNotes, Part::Chords, beat, regionEnd, pos);
        addNotes (phrase.bassNotes, Part::Bass, beat, regionEnd, pos);
        addNotes (phrase.melodyNotes, Part::Melody, beat, regionEnd, pos);
        if (phrase.settings.drums)
            addNotes (phrase.drumNotes, Part::Drums, beat, regionEnd, pos);
        pos += can;
        beat += static_cast<double> (can) * bps;
        if (beat >= phraseLen - 1.0e-6)
        {
            Trig t;
            t.offset = std::clamp (pos, 0, numSamples - 1);
            t.order = 0;
            t.allOff = true;
            t.tag = kSeqTag;
            trigs.push_back (t);
            if (! loop)
            {
                finished = true;
                break;
            }
            beat = 0;
        }
    }

    if (live != nullptr)
    {
        for (int i = 0; i < numLive; ++i)
        {
            Trig t;
            t.offset = std::clamp (live[i].sampleOffset, 0, numSamples - 1);
            t.order = live[i].velocity > 0 ? 2 : 1;
            t.part = live[i].part;
            t.pitch = live[i].pitch;
            t.vel = live[i].velocity;
            t.tag = live[i].tag == 0 ? 2u : live[i].tag;
            t.allOff = false;
            trigs.push_back (t);
        }
    }

    std::sort (trigs.begin(), trigs.end(), [] (const Trig& a, const Trig& b) {
        if (a.offset != b.offset)
            return a.offset < b.offset;
        return a.order < b.order;
    });

    int cursor = 0;
    size_t ti = 0;
    while (cursor < numSamples)
    {
        while (ti < trigs.size() && trigs[ti].offset == cursor)
        {
            const Trig& t = trigs[ti];
            if (t.allOff)
                releaseTag (kSeqTag);
            else if (t.vel > 0)
                noteOn (t.part, t.pitch, t.vel, t.tag);
            else if (t.part != Part::Drums)
                noteOff (t.part, t.pitch, t.tag);
            ++ti;
        }
        int next = numSamples;
        if (ti < trigs.size())
            next = trigs[ti].offset;
        if (next < cursor)
            next = cursor;
        const int count = next - cursor;
        if (count > 0)
        {
            process (left + cursor, right + cursor, count);
            cursor += count;
        }
        else if (ti >= trigs.size())
            break;
    }

    if (beatOut != nullptr)
    {
        double advanced = startBeat + static_cast<double> (numSamples) * bps;
        if (loop)
        {
            advanced = std::fmod (advanced, phraseLen);
            if (advanced < 0)
                advanced += phraseLen;
        }
        else
            advanced = std::min (advanced, phraseLen);
        *beatOut = advanced;
    }
    return ! finished;
}

} // namespace chordsmith
