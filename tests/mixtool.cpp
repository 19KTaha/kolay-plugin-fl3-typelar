// Test araci: mono .f32 dosyasini VocalMixDSP'den gecirir.
// Kullanim: mixtool giris.f32 cikis.f32 sr clean clarity air deess balance sit outDb
#include "../dsp/VocalMixDSP.h"
#include <cstdio>
#include <cstdlib>

int main (int argc, char** argv)
{
    if (argc < 10) return 1;
    FILE* f = std::fopen (argv[1], "rb");
    if (! f) return 2;
    std::vector<float> in;
    float v;
    while (std::fread (&v, sizeof (float), 1, f) == 1) in.push_back (v);
    std::fclose (f);

    flp::MixParams p;
    p.clean = (float) std::atof (argv[4]);
    p.clarity = (float) std::atof (argv[5]);
    p.air = (float) std::atof (argv[6]);
    p.deess = (float) std::atof (argv[7]);
    p.balance = (float) std::atof (argv[8]);
    p.sit = (float) std::atof (argv[9]);
    p.outDb = argc > 10 ? (float) std::atof (argv[10]) : 0.0f;

    flp::VocalMixDSP dsp;
    dsp.prepare (std::atof (argv[3]));
    dsp.setParams (p);
    dsp.snap();

    std::vector<float> l = in, r = in;
    const int n = (int) in.size();
    for (int i = 0; i < n; i += 480)
        dsp.process (l.data() + i, r.data() + i, std::min (480, n - i));

    bool bad = false;
    for (int i = 0; i < n; ++i)
        if (! std::isfinite (l[(size_t) i]) || ! std::isfinite (r[(size_t) i]) || std::fabs (l[(size_t) i]) > 1.0f) bad = true;

    f = std::fopen (argv[2], "wb");
    std::fwrite (l.data(), sizeof (float), l.size(), f);
    std::fwrite (r.data(), sizeof (float), r.size(), f);   // sol kanal, sonra sag kanal
    std::fclose (f);
    return bad ? 3 : 0;
}
