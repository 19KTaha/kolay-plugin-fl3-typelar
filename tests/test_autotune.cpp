// Autotune cekirdegini sentetik seslerle dener. Giris ve cikisi .f32 dosyasina yazar.
// Kullanim: test_autotune <senaryo> <cikis_klasoru>
#include "../dsp/AutoTuneDSP.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

static const double kSr = 48000.0;
static const double kPi = 3.14159265358979323846;

// "Sarki sesi" gibi: harmonik zengin, hafif gurultulu, istege bagli vibrato
struct Voice
{
    double phase = 0.0;
    float next (double f0)
    {
        phase += f0 / kSr;
        phase -= std::floor (phase);
        double s = 0.0;
        for (int h = 1; h <= 12; ++h)
            s += std::sin (2.0 * kPi * h * phase) / (double) h;   // 1/h harmonik
        return (float) (0.25 * s);
    }
};

static double midiToHz (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

static void writeRaw (const std::string& path, const std::vector<float>& v)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    std::fwrite (v.data(), sizeof (float), v.size(), f);
    std::fclose (f);
}

int main (int argc, char** argv)
{
    if (argc < 3) return 1;
    const std::string scen = argv[1], dir = argv[2];

    flp::AutoTuneDSP dsp;
    dsp.prepare (kSr);
    dsp.setKey (0);
    dsp.setScale (flp::AutoTuneDSP::Chromatic);
    dsp.setSpeedMs (0.0f);
    dsp.setAmount (1.0f);
    dsp.setMix (1.0f);

    const int n = (int) (kSr * 3.0);
    std::vector<float> in ((size_t) n), out;
    Voice v;
    std::mt19937 rng (1);
    std::normal_distribution<float> nd (0.0f, 1.0f);

    for (int i = 0; i < n; ++i)
    {
        const double t = i / kSr;
        double midi = 57.35;                         // A3'un 35 cent ustu
        if (scen == "steady")      midi = 57.35;
        if (scen == "flat")        midi = 56.70;     // A3'un 30 cent alti
        if (scen == "vibrato")     midi = 57.30 + 0.25 * std::sin (2.0 * kPi * 5.5 * t);
        if (scen == "steps")       { const double notes[] = { 57.3, 60.4, 63.7, 59.2, 55.6 }; midi = notes[std::min (4, (int) (t / 0.6))]; }
        float x = v.next (midiToHz (midi));
        if (scen == "noise")       x = 0.1f * nd (rng);
        if (scen == "mixed")       x = (t > 1.0 && t < 1.6) ? 0.1f * nd (rng) : x;
        else x += 0.002f * nd (rng);
        in[(size_t) i] = x;
    }

    out = in;
    const int block = 512;
    std::vector<float> l (block);
    for (int i = 0; i < n; i += block)
    {
        const int m = std::min (block, n - i);
        std::vector<float> a (in.begin() + i, in.begin() + i + m);
        std::vector<float> b = a;
        dsp.process (a.data(), b.data(), m);   // stereo (ayni icerik)
        for (int k = 0; k < m; ++k) out[(size_t) (i + k)] = a[(size_t) k];
    }

    writeRaw (dir + "/" + scen + "_in.f32", in);
    writeRaw (dir + "/" + scen + "_out.f32", out);
    std::printf ("latency=%d\n", dsp.latencySamples());
    return 0;
}
