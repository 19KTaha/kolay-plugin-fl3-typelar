// AutoTuneDSP.h - JUCE'dan bagimsiz, saf C++ autotune cekirdegi.
// 1) YIN ile pitch (perde) tespiti
// 2) En yakin nota / gam notasina kilitleme
// 3) Pitch-senkron gecikme hatti ile perdeyi kaydirma
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace flp
{

//==============================================================================
// Monofonik pitch tespiti (YIN algoritmasi, 2x/4x azaltilmis hizda calisir)
class PitchTracker
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        decim = std::max (1, (int) std::lround (sr / 24000.0));
        srD = sr / (double) decim;
        tauMin = std::max (2, (int) (srD / 1000.0));            // en yuksek ~1000 Hz
        tauMax = std::min ((int) (srD / 70.0), kMaxTau);         // en dusuk ~70 Hz
        reset();
    }

    void reset()
    {
        ring.assign (kRing, 0.0f);
        frame.assign (kWin + kMaxTau + 4, 0.0f);
        diff.assign (kMaxTau + 2, 0.0f);
        cmnd.assign (kMaxTau + 2, 1.0f);
        wpos = 0; acc = 0.0f; accCount = 0; hopCount = 0;
        isVoiced = false; freq = 0.0f; periodIn = 0.0f;
    }

    // Her ornek icin cagir. Yeni bir olcum hazirsa true doner.
    bool push (float x)
    {
        acc += x;
        if (++accCount < decim)
            return false;

        ring[(size_t) wpos] = acc / (float) decim;
        wpos = (wpos + 1) & (kRing - 1);
        acc = 0.0f;
        accCount = 0;

        if (++hopCount < kHop)
            return false;

        hopCount = 0;
        detect();
        return true;
    }

    bool voiced() const        { return isVoiced; }
    float frequencyHz() const  { return freq; }
    float periodSamples() const { return periodIn; }   // giris hizinda (ornek)
    float midi() const         { return 69.0f + 12.0f * std::log2 (freq / 440.0f); }

private:
    static constexpr int kRing = 2048;
    static constexpr int kWin  = 512;
    static constexpr int kHop  = 128;
    static constexpr int kMaxTau = 480;

    void detect()
    {
        const int N = kWin + tauMax;
        // son N ornegi duzgun sirayla kopyala
        int start = (wpos - N) & (kRing - 1);
        for (int i = 0; i < N; ++i)
            frame[(size_t) i] = ring[(size_t) ((start + i) & (kRing - 1))];

        // sessizlik kapisi (~ -52 dB)
        float e = 0.0f;
        for (int i = N - kWin; i < N; ++i)
            e += frame[(size_t) i] * frame[(size_t) i];
        e /= (float) kWin;
        if (e < 6.0e-6f)
        {
            isVoiced = false;
            return;
        }

        // fark fonksiyonu
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float s = 0.0f;
            const float* a = frame.data();
            const float* b = frame.data() + tau;
            for (int j = 0; j < kWin; ++j)
            {
                const float d = a[j] - b[j];
                s += d * d;
            }
            diff[(size_t) tau] = s;
        }

        // kumulatif ortalama normalize fark
        cmnd[0] = 1.0f;
        float running = 0.0f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += diff[(size_t) tau];
            cmnd[(size_t) tau] = running > 1.0e-12f ? diff[(size_t) tau] * (float) tau / running : 1.0f;
        }

        // esigin altindaki ilk vadi
        const float threshold = 0.15f;
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (cmnd[(size_t) tau] < threshold)
            {
                while (tau + 1 < tauMax && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau])
                    ++tau;
                best = tau;
                break;
            }
        }

        if (best < 0)
        {
            isVoiced = false;
            return;
        }

        // parabolik interpolasyon
        float tauF = (float) best;
        if (best > 1 && best < tauMax)
        {
            const float s0 = cmnd[(size_t) best - 1], s1 = cmnd[(size_t) best], s2 = cmnd[(size_t) best + 1];
            const float denom = s0 - 2.0f * s1 + s2;
            if (std::fabs (denom) > 1.0e-9f)
                tauF += 0.5f * (s0 - s2) / denom;
        }

        periodIn = tauF * (float) decim;
        freq = (float) (sampleRate / (double) periodIn);
        isVoiced = freq > 60.0f && freq < 1200.0f;
    }

    double sampleRate = 48000.0, srD = 24000.0;
    int decim = 2, tauMin = 24, tauMax = 342;
    std::vector<float> ring, frame, diff, cmnd;
    int wpos = 0, accCount = 0, hopCount = 0;
    float acc = 0.0f;
    bool isVoiced = false;
    float freq = 0.0f, periodIn = 0.0f;
};

//==============================================================================
class AutoTuneDSP
{
public:
    enum Scale { Chromatic = 0, Major, Minor, MajorPent, MinorPent, numScales };

    void prepare (double sr)
    {
        sampleRate = sr;
        tracker.prepare (sr);
        bufSize = 1;
        while (bufSize < (int) (sr * 0.2)) bufSize <<= 1;   // ~200 ms'den buyuk 2'nin kuvveti
        mask = bufSize - 1;
        reset();
    }

    void reset()
    {
        tracker.reset();
        for (auto& b : buf) b.assign ((size_t) bufSize, 0.0f);
        wpos = 0;
        s0 = (float) (0.012 * sampleRate);
        S = Starget = s0;
        d1 = dmin + 0.5f * S;
        corrTarget = corrSm = 0.0f;
        wet = 0.0f;
        voicedTarget = false;
        unvoicedHops = 100;
        histCount = 0; histIdx = 0;
        prevTarget = -1000;
    }

    int latencySamples() const { return (int) std::ceil (dmin + s0); }

    void setKey (int k)            { key = ((k % 12) + 12) % 12; }
    void setScale (int s)          { scale = std::clamp (s, 0, (int) numScales - 1); }
    void setSpeedMs (float ms)     { speedMs = std::max (0.0f, ms); }
    void setAmount (float a01)     { amount = std::clamp (a01, 0.0f, 1.0f); }
    void setMix (float m01)        { mix = std::clamp (m01, 0.0f, 1.0f); }

    // Yerinde isler. r bos (nullptr) olabilir (mono).
    void process (float* l, float* r, int n)
    {
        const float alpha = speedMs < 0.5f ? 1.0f
                          : 1.0f - std::exp (-1.0f / (speedMs * 0.001f * (float) sampleRate));
        const float wetCoef = 1.0f - std::exp (-1.0f / (0.008f * (float) sampleRate));
        const float slew = 0.03f;
        const int nch = r != nullptr ? 2 : 1;

        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i];
            const float inR = nch == 2 ? r[i] : inL;
            const float mono = nch == 2 ? 0.5f * (inL + inR) : inL;

            if (tracker.push (mono))
                onNewPitch();

            corrSm += alpha * (corrTarget - corrSm);
            wet += wetCoef * ((voicedTarget ? 1.0f : 0.0f) - wet);
            S += std::clamp (Starget - S, -slew, slew);

            buf[0][(size_t) wpos] = inL;
            buf[1][(size_t) wpos] = inR;

            const float ratio = std::exp2 (corrSm / 12.0f);

            // iki okuma ucu (tap)
            d1 += (1.0f - ratio);
            const float range = 2.0f * S;
            float u = (d1 - dmin) / range;
            while (u >= 1.0f) { d1 -= range; u = (d1 - dmin) / range; }
            while (u < 0.0f)  { d1 += range; u = (d1 - dmin) / range; }
            float u2 = u + 0.5f;
            if (u2 >= 1.0f) u2 -= 1.0f;
            const float d2 = dmin + u2 * range;
            const float g1 = 0.5f - 0.5f * std::cos (6.28318530718f * u);
            const float g2 = 1.0f - g1;

            const float dryDelay = dmin + s0;
            const float k = mix * wet;

            for (int c = 0; c < nch; ++c)
            {
                const float shifted = g1 * readCubic (buf[(size_t) c], d1) + g2 * readCubic (buf[(size_t) c], d2);
                const float dry = readCubic (buf[(size_t) c], dryDelay);
                const float o = dry + k * (shifted - dry);
                (c == 0 ? l : r)[i] = o;
            }

            wpos = (wpos + 1) & mask;
        }
    }

    // test/gosterge icin
    float currentCorrectionSemitones() const { return corrSm; }

private:
    float readCubic (const std::vector<float>& b, float delay) const
    {
        const float pos = (float) wpos - delay;
        const float fl = std::floor (pos);
        const int i0 = (int) fl;
        const float f = pos - fl;
        const float y0 = b[(size_t) ((i0 - 1) & mask)];
        const float y1 = b[(size_t) (i0 & mask)];
        const float y2 = b[(size_t) ((i0 + 1) & mask)];
        const float y3 = b[(size_t) ((i0 + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    bool inScale (int note) const
    {
        static const uint16_t masks[numScales] = {
            0b111111111111,          // Chromatic
            0b101010110101,          // Major   0 2 4 5 7 9 11
            0b010110101101,          // Minor   0 2 3 5 7 8 10
            0b001010010101,          // Major pentatonic 0 2 4 7 9
            0b010010101001           // Minor pentatonic 0 3 5 7 10
        };
        const int rel = ((note - key) % 12 + 12) % 12;
        return (masks[scale] >> rel) & 1;
    }

    int nearestNote (float m)
    {
        const int centre = (int) std::lround (m);
        int best = centre;
        float bestDist = 1.0e9f;
        for (int n = centre - 3; n <= centre + 3; ++n)
        {
            if (! inScale (n)) continue;
            const float dist = std::fabs ((float) n - m);
            if (dist < bestDist) { bestDist = dist; best = n; }
        }
        // iki nota arasinda gidip gelmesin diye kucuk bir histerezis
        if (prevTarget != best && prevTarget > -500 && inScale (prevTarget)
            && std::fabs ((float) prevTarget - m) < bestDist + 0.15f)
            best = prevTarget;
        prevTarget = best;
        return best;
    }

    void onNewPitch()
    {
        if (tracker.voiced())
        {
            unvoicedHops = 0;
            hist[histIdx] = tracker.midi();
            histIdx = (histIdx + 1) % 3;
            histCount = std::min (histCount + 1, 3);

            float m = hist[(histIdx + 2) % 3];
            if (histCount == 3)
            {
                float a = hist[0], b = hist[1], c = hist[2];
                m = std::max (std::min (a, b), std::min (std::max (a, b), c));   // ortanca
            }

            const int target = nearestNote (m);
            corrTarget = ((float) target - m) * amount;

            const float T0 = tracker.periodSamples();
            const int nPer = std::max (1, (int) std::lround (s0 / T0));
            Starget = (float) nPer * T0;
            voicedTarget = true;
        }
        else
        {
            if (++unvoicedHops > 4)
            {
                corrTarget = 0.0f;
                voicedTarget = false;
                histCount = 0;
                prevTarget = -1000;
            }
        }
    }

    double sampleRate = 48000.0;
    PitchTracker tracker;
    std::vector<float> buf[2];
    int bufSize = 16384, mask = 16383, wpos = 0;

    const float dmin = 3.0f;
    float s0 = 576.0f, S = 576.0f, Starget = 576.0f, d1 = 0.0f;
    float corrTarget = 0.0f, corrSm = 0.0f, wet = 0.0f;
    bool voicedTarget = false;
    int unvoicedHops = 100;
    float hist[3] = { 0, 0, 0 };
    int histCount = 0, histIdx = 0;
    int prevTarget = -1000;

    int key = 0, scale = 0;
    float speedMs = 20.0f, amount = 1.0f, mix = 1.0f;
};

} // namespace flp
