// FormantDSP.h - JUCE'dan bagimsiz, saf C++ formant kaydirici ("Karakter").
// Perde (nota) degismez, sadece ses rengi (formantlar) kayar.
//
// Yontem: STFT (sqrt-Hann, %75 ortusme). Her karede log-genlik spektrumundan
// cepstral yontemle yumusak spektral zarf cikarilir. Zarf frekans ekseninde
// 1/oran kadar kaydirilir; orijinal spektrum (faz dahil) zarf oranlariyla carpilir.
// Harmonik yapi (yani perde) bu sayede hic degismez.
#pragma once

#include "VocalMixDSP.h"   // mixdetail::Biquad icin

#include <algorithm>
#include <cmath>
#include <vector>

namespace flp
{

struct FormantParams
{
    float character = 0.0f;   // -1 (cok ince) ... 0 ... +1 (cok kalin)
    float body      = 0.0f;   // 0..1  alt frekansa (150-250 Hz) yumusak ek
    float bright    = 0.0f;   // 0..1  ust netlik (5-10 kHz)
    float mix       = 1.0f;   // 0..1  kuru/islenmis
};

namespace formantdetail
{
    struct FFT
    {
        int n = 0;
        std::vector<int> rev;
        std::vector<float> cs, sn;

        void init (int N)
        {
            n = N;
            int bits = 0;
            while ((1 << bits) < N) ++bits;
            rev.assign ((size_t) N, 0);
            for (int i = 0; i < N; ++i)
                rev[(size_t) i] = (rev[(size_t) (i >> 1)] >> 1) | ((i & 1) << (bits - 1));
            cs.resize ((size_t) N / 2);
            sn.resize ((size_t) N / 2);
            for (int k = 0; k < N / 2; ++k)
            {
                const double a = -6.283185307179586 * k / N;
                cs[(size_t) k] = (float) std::cos (a);
                sn[(size_t) k] = (float) std::sin (a);
            }
        }

        // olceklenmemis; inverse=true ise e^{+j}
        void transform (float* re, float* im, bool inverse) const
        {
            for (int i = 0; i < n; ++i)
            {
                const int j = rev[(size_t) i];
                if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
            }
            for (int len = 2; len <= n; len <<= 1)
            {
                const int half = len >> 1, step = n / len;
                for (int i = 0; i < n; i += len)
                {
                    for (int k = 0; k < half; ++k)
                    {
                        const float wr = cs[(size_t) (k * step)];
                        const float wi = inverse ? -sn[(size_t) (k * step)] : sn[(size_t) (k * step)];
                        const int a = i + k, b = a + half;
                        const float tr = re[b] * wr - im[b] * wi;
                        const float ti = re[b] * wi + im[b] * wr;
                        re[b] = re[a] - tr; im[b] = im[a] - ti;
                        re[a] += tr;        im[a] += ti;
                    }
                }
            }
        }
    };

    struct Channel
    {
        std::vector<float> inRing, ola, outq, lgPrev;
        int wpos = 0;
    };
} // namespace formantdetail

//==============================================================================
class FormantDSP
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        N = sr <= 50000.0 ? 1024 : 2048;
        hop = N / 4;
        mask = N - 1;
        half = N / 2;
        lifterQ = std::max (16, (int) std::lround (0.0020 * sr));   // ~2 ms: formantlari tutar, harmonikleri degil

        fft.init (N);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i)
            win[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (6.283185307179586f * (float) i / (float) N));

        lift.assign ((size_t) N / 2 + 1, 0.0f);
        const int q0 = lifterQ - lifterQ / 4;
        for (int i = 0; i <= half; ++i)
        {
            if (i <= q0) lift[(size_t) i] = 1.0f;
            else if (i < lifterQ) lift[(size_t) i] = 0.5f + 0.5f * std::cos (3.14159265f * (float) (i - q0) / (float) (lifterQ - q0));
            else lift[(size_t) i] = 0.0f;
        }

        re.assign ((size_t) N, 0.0f); im.assign ((size_t) N, 0.0f);
        lre.assign ((size_t) N, 0.0f); lim.assign ((size_t) N, 0.0f);
        env.assign ((size_t) half + 1, 0.0f);
        gain.assign ((size_t) half + 1, 1.0f);
        reset();
        snap();
    }

    void reset()
    {
        for (auto& c : ch)
        {
            c.inRing.assign ((size_t) N, 0.0f);
            c.ola.assign ((size_t) N, 0.0f);
            c.outq.assign ((size_t) hop, 0.0f);
            c.lgPrev.assign ((size_t) half + 1, 0.0f);
            c.wpos = 0;
        }
        counter = 0;
        for (int c = 0; c < 2; ++c) { bodyEq[c].reset(); brightEq[c].reset(); }
    }

    int latencySamples() const { return N; }

    void setParams (const FormantParams& np)
    {
        p = np;
        tgt[0] = std::clamp (p.character, -1.0f, 1.0f);
        tgt[1] = std::clamp (p.body, 0.0f, 1.0f);
        tgt[2] = std::clamp (p.bright, 0.0f, 1.0f);
        tgt[3] = std::clamp (p.mix, 0.0f, 1.0f);
    }

    void snap()
    {
        for (int k = 0; k < 4; ++k) sm[k] = tgt[k];
        ratioSm = characterToRatio (sm[0]);
        updateEq();
    }

    // Karakter +1 -> 0.80x (kalin), -1 -> 1.25x (ince) formant orani
    static float characterToRatio (float c) { return std::pow (1.25f, -c); }

    // r == nullptr ise mono. Yerinde isler.
    void process (float* l, float* r, int n)
    {
        const int nch = r != nullptr ? 2 : 1;
        const float fs = (float) sampleRate;
        const float ctl = 1.0f - std::exp (-(float) kSub / (0.03f * fs));

        int i = 0;
        while (i < n)
        {
            for (int k = 0; k < 4; ++k) sm[k] += ctl * (tgt[k] - sm[k]);
            updateEq();
            const float mixv = sm[3];
            const int m = std::min (kSub, n - i);

            for (int j = 0; j < m; ++j, ++i)
            {
                float* data[2] = { l, r };
                for (int c = 0; c < nch; ++c)
                {
                    auto& cc = ch[c];
                    const float x = data[c][i];
                    const float wet = cc.outq[(size_t) counter];
                    const float dry = cc.inRing[(size_t) cc.wpos];      // tam N ornek gecikmis giris
                    cc.inRing[(size_t) cc.wpos] = x;
                    cc.wpos = (cc.wpos + 1) & mask;

                    const float w = brightEq[c].process (bodyEq[c].process (wet)) * eqComp;
                    data[c][i] = dry + mixv * (w - dry);
                }

                if (++counter == hop)
                {
                    counter = 0;
                    ratioSm += 0.3f * (characterToRatio (sm[0]) - ratioSm);   // kare basina yumusat
                    for (int c = 0; c < nch; ++c) processFrame (ch[c], ratioSm);
                }
            }
        }
    }

private:
    static constexpr int kSub = 32;
    static constexpr float kGainSmooth = 0.6f;   // kareler arasi kazanc yumusatma

    void updateEq()
    {
        const double sr = sampleRate;
        for (int c = 0; c < 2; ++c)
        {
            bodyEq[c].peak (sr, 200.0, 0.8, 5.0 * sm[1]);       // 0..+5 dB, 150-250 Hz civari
            brightEq[c].peak (sr, 7500.0, 0.6, 5.0 * sm[2]);    // 0..+5 dB, 5-10 kHz civari
        }
        // gövde/parlaklik eklenince toplam seviye yukselmesin (test ile olculmus katsayi)
        eqComp = std::pow (10.0f, -0.22f * (5.0f * sm[1] + 5.0f * sm[2]) / 20.0f);
    }

    void processFrame (formantdetail::Channel& c, float ratio)
    {
        // 1) son N ornegi pencereleyip FFT
        for (int i = 0; i < N; ++i)
        {
            re[(size_t) i] = c.inRing[(size_t) ((c.wpos + i) & mask)] * win[(size_t) i];
            im[(size_t) i] = 0.0f;
        }
        fft.transform (re.data(), im.data(), false);

        // 2) log-genlik + giris enerjisi
        double eIn = 0.0;
        for (int k = 0; k <= half; ++k)
        {
            const float m2 = re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k];
            eIn += m2;
            lre[(size_t) k] = 0.5f * std::log (m2 + 1.0e-18f);
        }

        const bool silent = eIn < 1.0e-9;
        const bool neutral = std::fabs (ratio - 1.0f) < 1.0e-4f;

        if (! silent && ! neutral)
        {
            // 3) cepstrum -> lifter -> yumusak log zarf
            for (int k = 1; k < half; ++k) lre[(size_t) (N - k)] = lre[(size_t) k];
            std::fill (lim.begin(), lim.end(), 0.0f);
            fft.transform (lre.data(), lim.data(), true);                  // olceklenmemis ters FFT
            const float inv = 1.0f / (float) N;
            for (int q = 0; q <= half; ++q)
            {
                const float v = lre[(size_t) q] * inv * lift[(size_t) q];
                lre[(size_t) q] = v;
                if (q > 0 && q < half) lre[(size_t) (N - q)] = v;
            }
            std::fill (lim.begin(), lim.end(), 0.0f);
            fft.transform (lre.data(), lim.data(), false);
            for (int k = 0; k <= half; ++k) env[(size_t) k] = lre[(size_t) k];

            // 4) kaydirilmis zarf / orijinal zarf = kazanc
            double eOut = 0.0;
            for (int k = 0; k <= half; ++k)
            {
                float pos = (float) k / ratio;
                pos = std::min (pos, (float) half);
                const int i0 = (int) pos;
                const int i1 = std::min (i0 + 1, half);
                const float f = pos - (float) i0;
                const float shifted = env[(size_t) i0] + f * (env[(size_t) i1] - env[(size_t) i0]);
                float lg = shifted - env[(size_t) k];
                lg = std::clamp (lg, -2.07f, 2.07f);                      // en fazla +-18 dB
                lg = (1.0f - kGainSmooth) * lg + kGainSmooth * c.lgPrev[(size_t) k];   // kareler arasi yumusat
                c.lgPrev[(size_t) k] = lg;
                const float g = std::exp (lg);
                gain[(size_t) k] = g;
                const float m2 = re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k];
                eOut += (double) m2 * g * g;
            }

            // 5) seviye esitleme (giris enerjisi = cikis enerjisi)
            const float norm = std::clamp ((float) std::sqrt (eIn / std::max (eOut, 1.0e-20)), 0.5f, 2.0f);
            for (int k = 0; k <= half; ++k) gain[(size_t) k] *= norm;
            for (int k = 0; k <= half; ++k)
            {
                re[(size_t) k] *= gain[(size_t) k];
                im[(size_t) k] *= gain[(size_t) k];
            }
            for (int k = 1; k < half; ++k)
            {
                re[(size_t) (N - k)] *= gain[(size_t) k];
                im[(size_t) (N - k)] *= gain[(size_t) k];
            }
        }
        else
        {
            // sessiz ya da nötr kare: kazanc yok, yumusatma gecmisi de sifirlansin
            std::fill (c.lgPrev.begin(), c.lgPrev.end(), 0.0f);
        }

        // 6) ters FFT, pencere, uzerine ekle (sqrt-Hann^2 = Hann, 4x ortusme -> toplam 2)
        fft.transform (re.data(), im.data(), true);
        const float scale = 0.5f / (float) N;
        for (int i = 0; i < N; ++i)
            c.ola[(size_t) i] += re[(size_t) i] * win[(size_t) i] * scale;

        // 7) tamamlanan ilk hop ornegi cikis kuyruguna al, kalanini kaydir
        for (int i = 0; i < hop; ++i) c.outq[(size_t) i] = c.ola[(size_t) i];
        std::copy (c.ola.begin() + hop, c.ola.end(), c.ola.begin());
        std::fill (c.ola.end() - hop, c.ola.end(), 0.0f);
    }

    double sampleRate = 48000.0;
    int N = 1024, hop = 256, mask = 1023, half = 512, lifterQ = 60;
    formantdetail::FFT fft;
    std::vector<float> win, lift, re, im, lre, lim, env, gain;
    formantdetail::Channel ch[2];
    int counter = 0;

    FormantParams p;
    float tgt[4] = { 0, 0, 0, 1 };
    float sm[4] = { 0, 0, 0, 1 };
    float ratioSm = 1.0f;
    float eqComp = 1.0f;
    mixdetail::Biquad bodyEq[2], brightEq[2];
};

} // namespace flp
