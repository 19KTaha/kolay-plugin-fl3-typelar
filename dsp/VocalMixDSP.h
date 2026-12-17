// VocalMixDSP.h - JUCE'dan bagimsiz, saf C++ vokal mix zinciri.
// Zincir: Alcak kesme + Camur kesme -> Netlik -> S sesi yumusatma -> Sikistirma -> Hava
//         -> Oturt (hafif karartma + kucuk oda) -> Cikis
#pragma once

#include "VocalVibeDSP.h"   // detail::Comb / Allpass / DelayLine / OnePole icin

#include <algorithm>
#include <cmath>
#include <vector>

namespace flp
{

struct MixParams
{
    float clean   = 0.0f;   // 0..1  alcak kesme + camur kesme
    float clarity = 0.0f;   // 0..1  netlik (3 kHz civari)
    float air     = 0.0f;   // 0..1  hava / parlaklik (10 kHz uzeri)
    float deess   = 0.0f;   // 0..1  S sesi yumusatma
    float balance = 0.0f;   // 0..1  sikistirma (ses dengesi)
    float sit     = 0.0f;   // 0..1  0 = onde, 1 = beat'in icine oturmus
    float outDb   = 0.0f;   // -12..+12 dB
};

namespace mixdetail
{
    // RBJ biquad, cift hassasiyetli (dusuk frekansli filtreler icin)
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        float process (float xf)
        {
            const double x = xf;
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }

        void reset() { z1 = z2 = 0; }

        void setCoefs (double B0, double B1, double B2, double A0, double A1, double A2)
        {
            b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
        }

        static double clampFreq (double sr, double f) { return std::min (std::max (f, 10.0), 0.45 * sr); }

        void highpass (double sr, double f, double q)
        {
            const double w = 6.283185307179586 * clampFreq (sr, f) / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
            setCoefs ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + al, -2 * cw, 1 - al);
        }

        void lowpass (double sr, double f, double q)
        {
            const double w = 6.283185307179586 * clampFreq (sr, f) / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
            setCoefs ((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + al, -2 * cw, 1 - al);
        }

        void peak (double sr, double f, double q, double dB)
        {
            const double A = std::pow (10.0, dB / 40.0);
            const double w = 6.283185307179586 * clampFreq (sr, f) / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
            setCoefs (1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
        }

        void highShelf (double sr, double f, double dB)
        {
            const double A = std::pow (10.0, dB / 40.0);
            const double w = 6.283185307179586 * clampFreq (sr, f) / sr, cw = std::cos (w), sw = std::sin (w);
            const double al = sw / 2.0 * std::sqrt (2.0);                // S = 1
            const double sA = 2.0 * std::sqrt (A) * al;
            setCoefs (A * ((A + 1) + (A - 1) * cw + sA),
                      -2 * A * ((A - 1) + (A + 1) * cw),
                      A * ((A + 1) + (A - 1) * cw - sA),
                      (A + 1) - (A - 1) * cw + sA,
                      2 * ((A - 1) - (A + 1) * cw),
                      (A + 1) - (A - 1) * cw - sA);
        }
    };
} // namespace mixdetail

//==============================================================================
class VocalMixDSP
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        const double scale = sr / 44100.0;
        // kucuk oda (kisa cinlama): Freeverb uzunluklarinin ~%40'i
        static const int combT[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apT[4] = { 556, 441, 341, 225 };
        for (int i = 0; i < 8; ++i)
        {
            roomL[i].init ((int) (combT[i] * 0.40 * scale));
            roomR[i].init ((int) ((combT[i] + 23) * 0.40 * scale));
        }
        for (int i = 0; i < 4; ++i)
        {
            apL[i].init ((int) (apT[i] * scale));
            apR[i].init ((int) ((apT[i] + 23) * scale));
        }
        preDl.init ((int) (sr * 0.05));
        reset();
        setParams (p);
        for (int k = 0; k < kCtl; ++k) cs[k] = ct[k];
        updateFilters();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            hpf[c].reset(); mud[c].reset(); pres[c].reset(); airSh[c].reset(); sitSh[c].reset();
            sibHp[c].reset(); sibLp[c].reset();
        }
        for (auto& c : roomL) c.init ((int) c.b.size());
        for (auto& c : roomR) c.init ((int) c.b.size());
        for (auto& a : apL) a.init ((int) a.b.size());
        for (auto& a : apR) a.init ((int) a.b.size());
        preDl.clear();
        roomLp = {};
        sibEnv = wideEnv = 0.0f;
        compEnv = 0.0f;
    }

    void setParams (const MixParams& np)
    {
        p = np;
        ct[0] = p.clean; ct[1] = p.clarity; ct[2] = p.air; ct[3] = p.deess;
        ct[4] = p.balance; ct[5] = p.sit; ct[6] = p.outDb;
    }

    // Parametreleri hemen uygula (ilk acilista ve testlerde)
    void snap()
    {
        for (int k = 0; k < kCtl; ++k) cs[k] = ct[k];
        updateFilters();
    }

    void process (float* l, float* r, int n)
    {
        const float fs = (float) sampleRate;
        const float ctlCoef = 1.0f - std::exp (-(float) kSub / (0.03f * fs));
        const float sibAtk = std::exp (-1.0f / (0.0005f * fs)), sibRel = std::exp (-1.0f / (0.025f * fs));
        const float wideCoef = 1.0f - std::exp (-1.0f / (0.08f * fs));
        const float cAtk = std::exp (-1.0f / (0.006f * fs)), cRel = std::exp (-1.0f / (0.14f * fs));

        int i = 0;
        while (i < n)
        {
            // --- kontrol degerlerini yumusat, filtreleri guncelle (her kSub ornekte bir)
            for (int k = 0; k < kCtl; ++k) cs[k] += ctlCoef * (ct[k] - cs[k]);
            updateFilters();

            const int m = std::min (kSub, n - i);
            const float deessAmt = cs[3];
            const float balance = cs[4];
            const float sit = cs[5];
            const float outGain = std::pow (10.0f, cs[6] / 20.0f);

            // sikistirici ayarlari
            const float thrDb = -12.0f - 16.0f * balance;
            const float ratio = 1.0f + 3.5f * balance;
            const float makeupDb = kMakeup * std::pow (balance, 1.5f);   // ayara gore seviye telafisi
            const float sibThr = 0.45f - 0.30f * deessAmt;
            const float sibExp = 0.5f + 0.5f * deessAmt;
            const float roomMix = kRoomMix * sit;
            const float roomFb = 0.74f;
            const float roomHpA = 1.0f - std::exp (-6.2831853f * 200.0f / fs);

            for (int j = 0; j < m; ++j, ++i)
            {
                float x[2] = { l[i], r[i] };

                // --- EQ: alcak kesme, camur, netlik
                for (int c = 0; c < 2; ++c)
                    x[c] = pres[c].process (mud[c].process (hpf[c].process (x[c])));

                // --- S sesi yumusatma
                if (deessAmt > 0.002f)
                {
                    float sib[2];
                    for (int c = 0; c < 2; ++c) sib[c] = sibLp[c].process (sibHp[c].process (x[c]));
                    const float sl = 0.5f * (std::fabs (sib[0]) + std::fabs (sib[1]));
                    sibEnv = sl > sibEnv ? sl + sibAtk * (sibEnv - sl) : sl + sibRel * (sibEnv - sl);
                    const float wl = 0.5f * (std::fabs (x[0]) + std::fabs (x[1]));
                    wideEnv += wideCoef * (wl - wideEnv);

                    float g = 1.0f;
                    if (wideEnv > 0.003f)
                    {
                        const float rr = sibEnv / (wideEnv + 1.0e-5f);
                        if (rr > sibThr)
                            g = std::max (0.12f, std::pow (sibThr / rr, sibExp));
                    }
                    for (int c = 0; c < 2; ++c) x[c] -= sib[c] * (1.0f - g);
                }

                // --- Sikistirma (stereo bagli, otomatik seviye telafisi)
                if (balance > 0.002f)
                {
                    const float lvl = std::max (std::fabs (x[0]), std::fabs (x[1]));
                    compEnv = lvl > compEnv ? lvl + cAtk * (compEnv - lvl) : lvl + cRel * (compEnv - lvl);
                    const float lvlDb = 20.0f * std::log10 (std::max (compEnv, 1.0e-6f));
                    // yumusak diz (6 dB)
                    const float over = lvlDb - thrDb;
                    float gr = 0.0f;
                    if (over > 3.0f)       gr = over * (1.0f - 1.0f / ratio);
                    else if (over > -3.0f) gr = (over + 3.0f) * (over + 3.0f) / 12.0f * (1.0f - 1.0f / ratio);
                    const float g = std::pow (10.0f, (makeupDb - gr) / 20.0f);
                    x[0] *= g; x[1] *= g;
                }

                // --- Hava + Oturt (renk)
                for (int c = 0; c < 2; ++c)
                    x[c] = sitSh[c].process (airSh[c].process (x[c]));

                // --- Oturt: kucuk oda
                float roomOutL = 0.0f, roomOutR = 0.0f;
                if (sit > 0.002f)
                {
                    const float mid = 0.5f * (x[0] + x[1]);
                    preDl.write (mid);
                    const float dl = preDl.read (0.008f * fs);
                    const float in = (dl - roomLp.lp (dl, roomHpA)) * 0.03f;   // odaya alcak frekans girmesin
                    for (int k = 0; k < 8; ++k)
                    {
                        roomOutL += roomL[k].process (in, roomFb, 0.45f);
                        roomOutR += roomR[k].process (in, roomFb, 0.45f);
                    }
                    for (int k = 0; k < 4; ++k)
                    {
                        roomOutL = apL[k].process (roomOutL);
                        roomOutR = apR[k].process (roomOutR);
                    }
                }
                else
                {
                    preDl.write (0.0f);
                }

                l[i] = safetyLimit ((x[0] + roomOutL * roomMix) * outGain);
                r[i] = safetyLimit ((x[1] + roomOutR * roomMix) * outGain);
            }
        }
    }

private:
    static constexpr int kCtl = 7;
    static constexpr int kSub = 32;
    static constexpr float kMakeup = 10.0f;     // dB, test ile ayarli
    static constexpr float kRoomMix = 0.5f;     // test ile ayarli

    static float safetyLimit (float v)
    {
        const float a = std::fabs (v);
        if (a <= 0.9f) return v;
        const float o = 0.9f + 0.1f * std::tanh ((a - 0.9f) / 0.1f);
        return v < 0.0f ? -o : o;
    }

    void updateFilters()
    {
        const double sr = sampleRate;
        const double clean = cs[0], clarity = cs[1], air = cs[2], sit = cs[5];
        for (int c = 0; c < 2; ++c)
        {
            hpf[c].highpass (sr, 35.0 + 95.0 * clean, 0.707);                 // 35..130 Hz
            mud[c].peak (sr, 290.0, 1.0, -5.0 * clean);                      // 0..-5 dB
            pres[c].peak (sr, 3200.0, 0.8, 5.5 * clarity);                   // 0..+5.5 dB
            airSh[c].highShelf (sr, 10000.0, 6.0 * air);                     // 0..+6 dB
            sitSh[c].highShelf (sr, 6500.0, -4.0 * sit);                     // 0..-4 dB
            sibHp[c].highpass (sr, 5500.0, 0.707);
            sibLp[c].lowpass (sr, 9500.0, 0.707);
        }
    }

    double sampleRate = 48000.0;
    MixParams p;
    float ct[kCtl] = { 0, 0, 0, 0, 0, 0, 0 };     // hedef
    float cs[kCtl] = { 0, 0, 0, 0, 0, 0, 0 };     // yumusatilmis

    mixdetail::Biquad hpf[2], mud[2], pres[2], airSh[2], sitSh[2], sibHp[2], sibLp[2];
    float sibEnv = 0.0f, wideEnv = 0.0f, compEnv = 0.0f;

    detail::Comb roomL[8], roomR[8];
    detail::Allpass apL[4], apR[4];
    detail::DelayLine preDl;
    detail::OnePole roomLp;
};

} // namespace flp
