// One NaN and one infinite input sample must not leave the engine stuck: the output has to be finite again
// within 1.5 s, for random settings and at several sample rates. Build this with the release flags (see
// .github/workflows/build.yml): -ffast-math on its own removes the engine's own non-finite checks.
#include "../plugins/Mica/ParamDefs.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <vector>
using namespace mica;

// looks at the bits, so fast-math cannot optimise it away
static bool finiteBits(float x) { uint32_t u; std::memcpy(&u, &x, 4); return (u & 0x7f800000u) != 0x7f800000u; }

int main() {
    std::mt19937 g(11); std::uniform_real_distribution<float> u(0, 1); int stuck = 0, trials = 0;
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    for (int sr : { 22050, 44100, 48000, 96000 }) for (int t = 0; t < 5; ++t, ++trials) {
        std::unique_ptr<Engine> e(new Engine); e->setSampleRate((float)sr);
        if (t > 0) for (uint32_t i = 0; i < kParamCount; ++i) {   // trial 0: the defaults
            const ParamDef& d = paramDef(i); if ((d.hints & kHintOutput) || u(g) < 0.5f) continue;
            float v = d.min + (d.max - d.min) * u(g); if (d.hints & kHintInteger) v = std::round(v); e->p[i] = v;
        }
        const int block = 512, blocks = 2 * sr / block; std::vector<float> a(block), b(block), L(block), R(block); int bad = 0;
        for (int k = 0; k < blocks; ++k) {
            for (int i = 0; i < block; ++i) { a[i] = 0.5f * (2 * u(g) - 1); b[i] = 0.5f * (2 * u(g) - 1); }
            if (k == 2) { a[100] = nan; b[100] = inf; }
            e->process(a.data(), b.data(), b.data(), a.data(), L.data(), R.data(), block);   // the sidechain is bad as well
            if (k * block >= sr * 3 / 2) for (int i = 0; i < block; ++i) bad += !finiteBits(L[i]) || !finiteBits(R[i]);
        }
        if (bad) { ++stuck; printf("  stuck: %d Hz, trial %d, %d non-finite samples\n", sr, t, bad); }
    }
    printf("recovery stuck=%d of %d\n", stuck, trials); return stuck != 0;
}
