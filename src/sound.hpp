#pragma once
#include "core.hpp"
#include <array>
#include <fstream>
namespace audio {
using namespace std;
constexpr int hz = 44100;
constexpr double tau = 6.28318530718;
struct Mode {
    double ratio, gain, life, split;
};
constexpr Mode banks[3][8] = {{{1, .80, 2.10, .39},
                               {2.704, .38, 1.56, .84},
                               {5.08, .164, .95, 1.3},
                               {8.24, .059, .38, 2.4},
                               {12.01, .019, .25, 3.2},
                               {1.53, .063, .17, .5},
                               {3.91, .021, .12, 2},
                               {.5, .11, .7, .25}},
                              {{1, .70, 1.54, .58},
                               {2.009, .24, 1.13, .51},
                               {3.012, .10, .61, 1.1},
                               {4.21, .06, .37, 2},
                               {5.88, .039, .16, 1.9},
                               {.5, .32, .86, .21},
                               {1.48, .07, .23, .71},
                               {8.53, .015, .12, 2}},
                              {{1, .85, 2.6, .27},
                               {2.32, .39, 2.04, .54},
                               {4.249, .17, 1.1, 1.1},
                               {6.64, .08, .65, 1.7},
                               {9.36, .044, .32, 2.8},
                               {13.11, .019, .19, 3},
                               {1.51, .086, .24, .45},
                               {.50, .08, .33, .18}}};
// Render stereo at build time. Each struck mode has two slightly split resonances.
inline void render(string file, int id) {
    bool cue = id >= 3;
    double roots[] = {293.665, 523.251, 220, 440, 329.628, 293.665, 493.883};
    int n = hz * (cue ? 2 : 10);
    vector<double> mono(n);
    int m = 0;
    for (auto p : banks[cue ? 1 : id]) {
        double freq = p.ratio * roots[id], life = p.life * (cue ? .34 : 1.),
               gain = p.gain * (cue && m > 0 ? .22 : 1.);
        for (int i = 0; i < n; i++) {
            double t = double(i) / hz, attack = 1 - exp(-t / (cue ? .052 : .008 + .029 / (m + 1)));
            double wave = tau * freq * (t + .000083 * (1 - exp(-t / .042)));
            mono[i] += gain * attack * attack * exp(-t / life) *
                       (.58 * sin(wave + m * .7) + .42 * sin(wave + tau * p.split * t + m * .7 + .22));
        }
        m++;
    }
    // Felt contact and a small diffuse wooden room.
    uint32_t seed = 1027;
    double felt = 0;
    for (int i = 0; i < n && !cue; i++) {
        seed = seed * 1664525u + 1013904223u;
        felt += .18 * (double(seed) / 2147483648. - 1. - felt);
        double t = double(i) / hz;
        double tap = (1 - exp(-t / .003)) * exp(-t / .021);
        mono[i] +=
            tap * (.34 * felt + .32 * sin(tau * roots[id] * .69 * t) + .14 * sin(tau * roots[id] * 1.27 * t));
        mono[i] += .042 * felt * (1 - exp(-t / .012)) * exp(-t / .15);
    }
    vector<double> stereo(2 * n);
    double peak = 0;
    for (int ch = 0; ch < 2; ch++) {
        for (int i = 0; i < n; i++)
            stereo[2 * i + ch] = mono[i];
        for (int j = 0; j < 7; j++) {
            int delay = 1151 + j * 338 + ch * 173 + int((seed >> 18) % 219);
            seed = seed * 1664525u + 1013904223u;
            vector<double> ring(delay);
            double f = 0;
            for (int i = 0; i < n; i++) {
                double &v = ring[i % delay];
                f = .38 * f + .62 * v;
                stereo[2 * i + ch] += (j % 2 ? -.093 : .109) * f;
                v = mono[i] + f * .72;
            }
        }
    }
    for (double s : stereo)
        peak = max(peak, abs(s));
    ofstream out(file, ios::binary);
    auto emit = [&](int v, int bytes = 4) {
        for (int i = 0; i < bytes; i++)
            out.put(v >> (8 * i));
    };
    out << "RIFF";
    emit(n * 4 + 36);
    out << "WAVEfmt ";
    emit(16);
    emit(1, 2);
    emit(2, 2);
    emit(hz);
    emit(hz * 4);
    emit(4, 2);
    emit(16, 2);
    out << "data";
    emit(n * 4);
    for (int i = 0; i < n * 2; i++)
        emit(int(round(stereo[i] * (cue ? 5100 : 21200) / peak * breathe::ease((2 * n - i) / double(hz)))),
             2);
}
} // namespace audio
