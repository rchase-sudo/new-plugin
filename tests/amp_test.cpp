// offline harness: amp_test <in.f32> <out.f32> <fs> <type> gain bass mid treble presence master [od1 drive tone level] 
#include "../Source/dsp/Amp.h"
#include "../Source/dsp/Pedals.h"
#include <cstdio>
#include <cstdlib>
using namespace apollo;
int main (int argc, char** argv)
{
    if (argc < 11) return 1;
    FILE* fi = fopen (argv[1], "rb"); fseek (fi, 0, SEEK_END); long n = ftell (fi) / 4; fseek (fi, 0, SEEK_SET);
    std::vector<float> x ((size_t) n); if (fread (x.data(), 4, (size_t) n, fi) != (size_t) n) return 2; fclose (fi);
    double fs = atof (argv[3]);
    Amp amp; amp.prepare (fs); amp.setType ((AmpType) atoi (argv[4]));
    AmpParams p { (float) atof (argv[5]), (float) atof (argv[6]), (float) atof (argv[7]), (float) atof (argv[8]), (float) atof (argv[9]), (float) atof (argv[10]) };
    amp.setParams (p);
    GreenDrive od; od.prepare (fs); bool useOd = argc >= 14;
    if (useOd) od.set ((float) atof (argv[11]), (float) atof (argv[12]), (float) atof (argv[13]));
    for (auto& s : x) { float v = s; if (useOd) v = od.process (v); s = amp.process (v); }
    FILE* fo = fopen (argv[2], "wb"); fwrite (x.data(), 4, (size_t) n, fo); fclose (fo);
    return 0;
}
