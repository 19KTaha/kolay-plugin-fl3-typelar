// VocalVibeDSP.h - JUCE'dan bagimsiz, saf C++ vokal efekt zinciri.
// Zincir: Squeeze (kompresor) -> Grit (distorsiyon) -> Lo-Fi -> Tone -> Width -> Echo + Space -> Out
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace flp
{

struct VibeParams
{
    float tone = 0.5f;       // 0 karanlik ... 0.5 normal ... 1 parlak
    float grit = 0.0f;       // 0..1 distorsiyon
    float lofi = 0.0f;       // 0..1 bit/ornek hizi dusurme
    float squeeze = 0.0f;    // 0..1 kompresyon
    float width = 0.0f;      // 0..1 stereo genislik
    float echo = 0.0f;       // 0..1 yanki miktari
    float space = 0.0f;      // 0..1 reverb miktari
    float outDb = 0.0f;      // -12..+12 dB
    float echoSeconds = 0.375f;
};

namespace detail
{
    struct Smooth
    {
        float cur = 0.0f, target = 0.0f, coef = 0.001f;
        void setTarget (float t)  { target = t; }
        void snap (float v)       { cur = target = v; }
        float next()              { cur += coef * (target - cur); return cur; }
    };

    struct OnePole
    {
        float y = 0.0f;
        float lp (float x, float a) { y += a * (x - y); return y; }   // a = 1 - exp(-2*pi*fc/sr)
    };

    struct DelayLine
    {
        std::vector<float> b; int mask = 0, w = 0;
        void init (int minSize) { int s = 1; while (s < minSize) s <<= 1; b.assign ((size_t) s, 0.0f); mask = s - 1; w = 0; }
        void clear() { std::fill (b.begin(), b.end(), 0.0f); }
        void write (float x) { b[(size_t) w] = x; w = (w + 1) & mask; }
        // d ornek geriden oku (lineer interpolasyon), write'tan sonra cagrilir (d>=1)
        float read (float d) const
        {
            const float pos = (float) w - d;
            const float fl = std::floor (pos);
            const int i0 = (int) fl;
            const float f = pos - fl;
            const float a = b[(size_t) (i0 & mask)];
            const float c = b[(size_t) ((i0 + 1) & mask)];
            return a + f * (c - a);
        }
    };

    struct Comb
    {
        std::vector<float> b; int i = 0; float filt = 0.0f;
        void init (int n) { b.assign ((size_t) std::max (1, n), 0.0f); i = 0; filt = 0.0f; }
        float process (float in, float fb, float damp)
        {
            const float out = b[(size_t) i];
            filt = out * (1.0f - damp) + filt * damp;
            b[(size_t) i] = in + filt * fb;
            if (++i >= (int) b.size()) i = 0;
            return out;
        }
    };

    struct Allpass
    {
        std::vector<float> b; int i = 0;
        void init (int n) { b.assign ((size_t) std::max (1, n), 0.0f); i = 0; }
        float process (float in)
        {
            const float bo = b[(size_t) i];
            const float out = -in + bo;
            b[(size_t) i] = in + bo * 0.5f;
            if (++i >= (int) b.size()) i = 0;
            return out;
        }
    };
} // namespace detail

//==============================================================================
class VocalVibeDSP
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        const float sm = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));   // 20 ms yumusatma
        for (auto* s : { &gPre, &gComp, &gWidth, &gEcho, &gSpace, &gOut, &gTone }) s->coef = sm;

        echoL.init ((int) (sr * 2.2)); echoR.init ((int) (sr * 2.2));
        widthDl.init ((int) (sr * 0.05));
        preDl.init ((int) (sr * 0.1));

        const double scale = sr / 44100.0;
        static const int combT[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apT[4] = { 556, 441, 341, 225 };
        for (int i = 0; i < 8; ++i)
        {
            combL[i].init ((int) (combT[i] * scale));
            combR[i].init ((int) ((combT[i] + 23) * scale));
        }
        for (int i = 0; i < 4; ++i)
        {
            apL[i].init ((int) (apT[i] * scale));
            apR[i].init ((int) ((apT[i] + 23) * scale));
        }
        reset();
        setParams (p);
        snapSmoothers();
    }

    void reset()
    {
        echoL.clear(); echoR.clear(); widthDl.clear(); preDl.clear();
        for (auto& c : combL) c.init ((int) c.b.size());
        for (auto& c : combR) c.init ((int) c.b.size());
        for (auto& a : apL) a.init ((int) a.b.size());
        for (auto& a : apR) a.init ((int) a.b.size());
        env = 0.0f; compGainDb = 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            holdVal[c] = 0.0f; holdCount = 0.0f;
            lp1[c] = {}; lp2[c] = {}; shelfLp[c] = {}; dcX[c] = dcY[c] = 0.0f; fbLp[c] = {};
        }
    }

    void setParams (const VibeParams& np)
    {
        p = np;
        // kompresor
        thresholdDb = -8.0f - 22.0f * p.squeeze;
        ratio = 1.0f + 7.0f * p.squeeze;
        gComp.setTarget (p.squeeze);
        // grit
        const float preDb = 30.0f * p.grit;
        gPre.setTarget (std::pow (10.0f, preDb / 20.0f));
        // tone
        gTone.setTarget (p.tone);
        gWidth.setTarget (p.width);
        gEcho.setTarget (p.echo);
        gSpace.setTarget (p.space);
        gOut.setTarget (std::pow (10.0f, p.outDb / 20.0f));
    }

    void snapSmoothers()
    {
        for (auto* s : { &gPre, &gComp, &gWidth, &gEcho, &gSpace, &gOut, &gTone }) s->snap (s->target);
    }

    // Stereo, yerinde isler.
    void process (float* l, float* r, int n)
    {
        const float fs = (float) sampleRate;
        const float atk = std::exp (-1.0f / (0.004f * fs));
        const float rel = std::exp (-1.0f / (0.090f * fs));
        const float a2k = 1.0f - std::exp (-6.2831853f * 2500.0f / fs);   // tilt filtresi (parlaklik)
        const float fbA = 1.0f - std::exp (-6.2831853f * 3500.0f / fs);   // yanki geri besleme tonu

        const bool lofiOn = p.lofi > 0.01f;
        const float holdPeriod = 1.0f + p.lofi * p.lofi * (fs / 6000.0f - 1.0f);
        const float bits = 16.0f - 10.0f * p.lofi;
        const float levels = std::pow (2.0f, bits - 1.0f);

        const float echoDelay = std::clamp (p.echoSeconds * fs, 64.0f, (float) (echoL.b.size() - 4));
        const float widthDelay = 0.014f * fs;
        const float preDelay = 0.018f * fs;

        for (int i = 0; i < n; ++i)
        {
            float x[2] = { l[i], r[i] };

            // ---- smoothers
            const float sPre = gPre.next(), sWidth = gWidth.next(), sEcho = gEcho.next(),
                        sSpace = gSpace.next(), sOut = gOut.next(), sTone = gTone.next();
            gComp.next();

            // ---- Squeeze (kompresor, stereo bagli)
            if (p.squeeze > 0.001f)
            {
                const float lvl = std::max (std::fabs (x[0]), std::fabs (x[1]));
                env = lvl > env ? lvl + atk * (env - lvl) : lvl + rel * (env - lvl);
                const float lvlDb = 20.0f * std::log10 (std::max (env, 1.0e-6f));
                float gr = 0.0f;
                if (lvlDb > thresholdDb) gr = (thresholdDb - lvlDb) * (1.0f - 1.0f / ratio);
                const float makeup = -thresholdDb * (1.0f - 1.0f / ratio) * 0.30f;
                const float g = std::pow (10.0f, (gr + makeup) / 20.0f);
                x[0] *= g; x[1] *= g;
            }

            for (int c = 0; c < 2; ++c)
            {
                float s = x[c];

                // ---- Grit
                if (p.grit > 0.001f)
                {
                    // tipik vokal seviyesinde (0.25) giris=cikis olacak sekilde dengeli
                    const float y = std::tanh (sPre * s) * (0.25f / std::tanh (sPre * 0.25f));
                    // DC temizle
                    const float o = y - dcX[c] + 0.995f * dcY[c];
                    dcX[c] = y; dcY[c] = o;
                    s = o;
                }

                x[c] = s;
            }

            // ---- Lo-Fi (ornek tutma + bit azaltma, iki kanal birlikte)
            if (lofiOn)
            {
                holdCount += 1.0f;
                if (holdCount >= holdPeriod)
                {
                    holdCount -= holdPeriod;
                    for (int c = 0; c < 2; ++c)
                        holdVal[c] = std::round (x[c] * levels) / levels;
                }
                x[0] = holdVal[0]; x[1] = holdVal[1];
            }

            // ---- Tone
            for (int c = 0; c < 2; ++c)
            {
                float s = x[c];
                if (sTone < 0.5f)
                {
                    const float fc = 20000.0f * std::pow (0.125f, (0.5f - sTone) * 2.0f);
                    const float a = 1.0f - std::exp (-6.2831853f * std::min (fc, 0.45f * fs) / fs);
                    s = lp2[c].lp (lp1[c].lp (s, a), a);
                }
                else
                {
                    const float g = (sTone - 0.5f) * 2.0f * 2.2f;
                    const float low = shelfLp[c].lp (s, a2k);
                    s = s + g * (s - low);
                }
                x[c] = s;
            }

            // ---- Width (mono uyumlu: sag/sol'a zit isaretli gecikmeli kopya)
            const float mid = 0.5f * (x[0] + x[1]);
            widthDl.write (mid);
            const float wsig = widthDl.read (widthDelay) * sWidth * 0.7f;
            const float wNorm = 1.0f / std::sqrt (1.0f + (0.7f * sWidth) * (0.7f * sWidth));
            x[0] = (x[0] + wsig) * wNorm;
            x[1] = (x[1] - wsig) * wNorm;

            // ---- Echo (ping-pong)
            float echoOutL = 0.0f, echoOutR = 0.0f;
            if (sEcho > 0.001f)
            {
                const float eL = echoL.read (echoDelay);
                const float eR = echoR.read (echoDelay);
                const float fb = 0.30f + 0.35f * sEcho;
                echoL.write (mid + fbLp[1].lp (eR, fbA) * fb);
                echoR.write (fbLp[0].lp (eL, fbA) * fb);
                echoOutL = eL; echoOutR = eR;
            }
            else
            {
                echoL.write (0.0f); echoR.write (0.0f);
            }
            const float echoLevel = sEcho * 0.8f;

            // ---- Reverb (Freeverb tarzi)
            float revL = 0.0f, revR = 0.0f;
            if (sSpace > 0.001f)
            {
                preDl.write (mid);
                const float in = preDl.read (preDelay) * 0.03f;
                const float fb = 0.80f + 0.14f * sSpace;
                const float damp = 0.35f;
                for (int k = 0; k < 8; ++k)
                {
                    revL += combL[k].process (in, fb, damp);
                    revR += combR[k].process (in, fb, damp);
                }
                for (int k = 0; k < 4; ++k)
                {
                    revL = apL[k].process (revL);
                    revR = apR[k].process (revR);
                }
            }
            else
            {
                preDl.write (mid);
            }
            const float revLevel = sSpace * 0.9f;

            const float outL = (x[0] + echoOutL * echoLevel + revL * revLevel) * sOut;
            const float outR = (x[1] + echoOutR * echoLevel + revR * revLevel) * sOut;
            l[i] = safetyLimit (outL);
            r[i] = safetyLimit (outR);
        }
    }

private:
    // 0.9'un ustunu yumusakca sikistirir; cikis asla 1.0'i gecmez (kulak/hoparlor korumasi)
    static float safetyLimit (float v)
    {
        const float a = std::fabs (v);
        if (a <= 0.9f) return v;
        const float o = 0.9f + 0.1f * std::tanh ((a - 0.9f) / 0.1f);
        return v < 0.0f ? -o : o;
    }

    double sampleRate = 48000.0;
    VibeParams p;
    detail::Smooth gPre, gComp, gWidth, gEcho, gSpace, gOut, gTone;

    // kompresor
    float env = 0.0f, compGainDb = 0.0f, thresholdDb = -8.0f, ratio = 1.0f;
    // lofi
    float holdVal[2] = { 0, 0 };
    float holdCount = 0.0f;
    // tone / dc / feedback filtreleri
    detail::OnePole lp1[2], lp2[2], shelfLp[2], fbLp[2];
    float dcX[2] = { 0, 0 }, dcY[2] = { 0, 0 };
    // gecikme / reverb
    detail::DelayLine echoL, echoR, widthDl, preDl;
    detail::Comb combL[8], combR[8];
    detail::Allpass apL[4], apR[4];
};

} // namespace flp
