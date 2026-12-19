// One NaN and one infinite input sample must not leave the engine stuck: within 1.5 s the output has to be finite again
// and about as loud as in a run without the bad samples (an engine stuck on silence would also be "finite").
// Random settings, several sample rates. Build this with the release flags (see .github/workflows/build.yml):
// -ffast-math on its own removes the engine's own non-finite checks.
#include "../plugins/Mica/ParamDefs.hpp"
#include <cmath>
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

struct Result { int bad = 0; double rms[2] = { 0, 0 }; };
static Result render(int sr, const std::vector<float>& set, unsigned seed, bool inject) {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    std::mt19937 g(seed); std::uniform_real_distribution<float> u(0, 1); Result res; long count = 0;
    std::unique_ptr<Engine> e(new Engine); e->setSampleRate((float)sr);
    for (uint32_t i = 0; i < kParamCount; ++i) if (finiteBits(set[i])) e->p[i] = set[i];
    const int block = 512, blocks = 2 * sr / block; std::vector<float> a(block), b(block), L(block), R(block);
    for (int k = 0; k < blocks; ++k) {
        for (int i = 0; i < block; ++i) { a[i] = 0.5f * (2 * u(g) - 1); b[i] = 0.5f * (2 * u(g) - 1); }
        if (inject && k == 2) { a[100] = nan; b[100] = inf; }
        e->process(a.data(), b.data(), b.data(), a.data(), L.data(), R.data(), block); // the sidechain is bad as well
        if (k * block < sr * 3 / 2) continue;
        for (int i = 0; i < block; ++i, ++count) {
            if (!finiteBits(L[i]) || !finiteBits(R[i])) { ++res.bad; continue; }
            res.rms[0] += (double)L[i] * L[i]; res.rms[1] += (double)R[i] * R[i];
        }
    }
    for (double& x : res.rms) x = std::sqrt(x / count);
    return res;
}

int main() {
    std::mt19937 g(11); std::uniform_real_distribution<float> u(0, 1); int stuck = 0, trials = 0;
    for (int sr : { 22050, 44100, 48000, 96000 }) for (int t = 0; t < 5; ++t, ++trials) {
        std::vector<float> set(kParamCount, std::numeric_limits<float>::infinity());   // infinity: keep the default
        if (t > 0) for (uint32_t i = 0; i < kParamCount; ++i) {                        // trial 0: the defaults
            const ParamDef& d = paramDef(i); if ((d.hints & kHintOutput) || u(g) < 0.5f) continue;
            float v = d.min + (d.max - d.min) * u(g); if (d.hints & kHintInteger) v = std::round(v); set[i] = v;
        }
        const Result ref = render(sr, set, 100 + trials, false), r = render(sr, set, 100 + trials, true);
        bool quiet = false; for (int c = 0; c < 2; ++c) quiet |= ref.rms[c] > 1e-3 && r.rms[c] < 0.7 * ref.rms[c];
        if (r.bad || quiet) { ++stuck; printf("  stuck: %d Hz, trial %d, %d non-finite, level %.4f %.4f, expected %.4f %.4f\n", sr, t, r.bad, r.rms[0], r.rms[1], ref.rms[0], ref.rms[1]); }
    }
    printf("recovery stuck=%d of %d\n", stuck, trials); return stuck != 0;
}
