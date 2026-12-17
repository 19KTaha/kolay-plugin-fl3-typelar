// VocalVibe efekt zincirini dener: her ayar icin NaN/patlama kontrolu + seviye/tinlama olcumu.
// Kullanim: test_vibe <cikis_klasoru>
#include "../dsp/VocalVibeDSP.h"
#include <cstdio>
#include <string>
#include <random>

static const double kSr = 48000.0;
static const double kPi = 3.14159265358979323846;

static void writeRaw (const std::string& path, const std::vector<float>& v)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    std::fwrite (v.data(), sizeof (float), v.size(), f);
    std::fclose (f);
}

struct Preset { const char* name; flp::VibeParams p; };

int main (int argc, char** argv)
{
    if (argc < 2) return 1;
    const std::string dir = argv[1];

    // 2 sn "vokal": harmonikli ses, nota nota + 0.5 sn sessizlik sonda (kuyruk olcumu icin)
    const int n = (int) (kSr * 4.0);
    std::vector<float> inL ((size_t) n), inR ((size_t) n);
    std::mt19937 rng (3);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    double ph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / kSr;
        const double f0 = t < 1.0 ? 220.0 : 277.0;
        ph += f0 / kSr; ph -= std::floor (ph);
        double s = 0.0;
        for (int h = 1; h <= 10; ++h) s += std::sin (2.0 * kPi * h * ph) / h;
        float env = t < 2.0 ? (float) (0.5 + 0.5 * std::sin (2.0 * kPi * 2.0 * t)) : 0.0f;
        const float x = (float) (0.3 * s) * env + 0.001f * nd (rng);
        inL[(size_t) i] = x; inR[(size_t) i] = x;
    }

    std::vector<Preset> presets;
    { flp::VibeParams p; presets.push_back ({ "bypass", p }); }
    { flp::VibeParams p; p.tone = 0.35f; p.lofi = 0.30f; p.squeeze = 0.35f; p.width = 0.55f; p.echo = 0.30f; p.space = 0.55f; p.grit = 0.10f; p.outDb = -2.0f;
      presets.push_back ({ "uzgun", p }); }
    { flp::VibeParams p; p.tone = 0.78f; p.grit = 0.70f; p.squeeze = 0.75f; p.width = 0.35f; p.echo = 0.20f; p.space = 0.15f; p.lofi = 0.10f; p.outDb = -3.0f;
      presets.push_back ({ "rage", p }); }
    { flp::VibeParams p; p.tone = 0.0f; p.grit = 1.0f; p.lofi = 1.0f; p.squeeze = 1.0f; p.width = 1.0f; p.echo = 1.0f; p.space = 1.0f; p.outDb = 12.0f;
      presets.push_back ({ "max", p }); }

    int bad = 0;
    for (auto& pr : presets)
    {
        flp::VocalVibeDSP dsp;
        dsp.prepare (kSr);
        dsp.setParams (pr.p);
        dsp.snapSmoothers();

        std::vector<float> l = inL, r = inR;
        const int block = 480;
        for (int i = 0; i < n; i += block)
        {
            const int m = std::min (block, n - i);
            dsp.process (l.data() + i, r.data() + i, m);
        }

        double peak = 0.0, rms = 0.0, tail = 0.0, dc = 0.0;
        bool nan = false;
        for (int i = 0; i < n; ++i)
        {
            const float a = l[(size_t) i], b = r[(size_t) i];
            if (! std::isfinite (a) || ! std::isfinite (b)) nan = true;
            peak = std::max ({ peak, (double) std::fabs (a), (double) std::fabs (b) });
            if (i >= (int) (kSr * 0.5) && i < (int) (kSr * 2.0)) { rms += (double) a * a; dc += a; }
            if (i >= (int) (kSr * 3.5)) tail += (double) a * a;
        }
        rms = std::sqrt (rms / (kSr * 1.5));
        tail = std::sqrt (tail / (kSr * 0.5));
        dc /= (kSr * 1.5);

        double rin = 0.0;
        for (int i = (int) (kSr * 0.5); i < (int) (kSr * 2.0); ++i) rin += (double) inL[(size_t) i] * inL[(size_t) i];
        rin = std::sqrt (rin / (kSr * 1.5));

        std::printf ("%-7s peak=%.3f rmsOut/In=%+.1fdB tail(3.5-4s)=%.5f dc=%+.5f %s\n",
                     pr.name, peak, 20.0 * std::log10 (rms / rin), tail, dc, nan ? "NaN!" : "ok");
        if (nan || peak > 8.0) ++bad;

        writeRaw (dir + "/vibe_" + pr.name + "_L.f32", l);
        writeRaw (dir + "/vibe_" + pr.name + "_R.f32", r);
    }
    writeRaw (dir + "/vibe_in_L.f32", inL);
    return bad;
}
