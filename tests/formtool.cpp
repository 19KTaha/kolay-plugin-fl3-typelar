// Test araci: mono veya stereo .f32 dosyasini FormantDSP'den gecirir.
// Kullanim: formtool giris.f32 cikis.f32 sr karakter(-100..100) govde(0..100) parlaklik(0..100) karisim(0..100) [stereo]
#include "../dsp/FormantDSP.h"
#include <cstdio>
#include <cstdlib>

int main (int argc, char** argv)
{
    if (argc < 8) return 1;
    FILE* f = std::fopen (argv[1], "rb");
    if (! f) return 2;
    std::vector<float> in;
    float v;
    while (std::fread (&v, sizeof (float), 1, f) == 1) in.push_back (v);
    std::fclose (f);

    flp::FormantParams p;
    p.character = (float) std::atof (argv[4]) / 100.0f;
    p.body      = (float) std::atof (argv[5]) / 100.0f;
    p.bright    = (float) std::atof (argv[6]) / 100.0f;
    p.mix       = (float) std::atof (argv[7]) / 100.0f;
    const bool stereo = argc > 8;

    flp::FormantDSP dsp;
    dsp.prepare (std::atof (argv[3]));
    dsp.setParams (p);
    dsp.snap();

    std::vector<float> l = in, r = in;
    const int n = (int) in.size();
    for (int i = 0; i < n; i += 480)
    {
        const int m = std::min (480, n - i);
        dsp.process (l.data() + i, stereo ? r.data() + i : nullptr, m);
    }

    bool bad = false;
    for (int i = 0; i < n; ++i)
        if (! std::isfinite (l[(size_t) i]) || (stereo && ! std::isfinite (r[(size_t) i]))) bad = true;

    f = std::fopen (argv[2], "wb");
    std::fwrite (l.data(), sizeof (float), l.size(), f);
    if (stereo) std::fwrite (r.data(), sizeof (float), r.size(), f);
    std::fclose (f);
    std::printf ("latency=%d\n", dsp.latencySamples());
    return bad ? 3 : 0;
}
