#pragma once
#include "core.hpp"
#include <array>
namespace art {
using namespace std;
constexpr double pi = 3.141592653589793;
struct RGB {
    double r, g, b;
    RGB operator+(RGB c) const { return {r + c.r, g + c.g, b + c.b}; }
    RGB operator*(double t) const { return {r * t, g * t, b * t}; }
};
inline RGB hex(int c) { return {double(c >> 16), double(c >> 8 & 255), double(c & 255)}; }
inline double sat(double x) { return clamp(x, 0., 1.); }
inline double sq(double x) { return x * x; }
inline double bell(double x) { return exp(-x * x); }
inline double smooth(double a, double b, double t) {
    t = sat((t - a) / (b - a));
    return t * t * (3 - 2 * t);
}
inline RGB mix(RGB a, RGB b, double t) { return a + (b + a * (-1)) * sat(t); }
inline double rand2(int x, int y) {
    uint32_t n = uint32_t(x) * 1973u + uint32_t(y) * 9277u + 89191u;
    n = (n << 13) ^ n;
    return double(n * (n * n * 15731u + 789221u) + 1376312589u) / 4294967296.;
}
inline double noise(double x, double y) {
    int i = floor(x), j = floor(y);
    double u = smooth(0, 1, x - i), v = smooth(0, 1, y - j);
    return (1 - u) * ((1 - v) * rand2(i, j) + v * rand2(i, j + 1)) +
           u * ((1 - v) * rand2(i + 1, j) + v * rand2(i + 1, j + 1));
}
struct Pixel {
    RGB color;
    double alpha;
};
struct Palette {
    int shade, deep, tint, light, fire, veil;
};
constexpr Palette glass[] = {{0x113c49, 0x107575, 0x64d0bb, 0xd1f7e0, 0xffd9a4, 0x92b1f3},
                             {0x602d42, 0xbd5155, 0xff9973, 0xffefb2, 0xffec94, 0xe394dc},
                             {0x262960, 0x4e5caa, 0x91a6fc, 0xc5fcff, 0xffd2ac, 0x76eddc},
                             {0x414755, 0x767e86, 0xaeb8bd, 0xeceee4, 0xd3cabb, 0xc3bfdb},
                             {0x272447, 0x484872, 0x817fb0, 0xd5d5f5, 0xffdfaf, 0x87a6d9}};
// Coordinates on a unit disc. A fixed shell and a separately drifting inner volume.
inline Pixel orb(int state, double x, double y, int layer) {
    auto p = glass[state];
    RGB dark = hex(p.shade), deep = hex(p.deep), tint = hex(p.tint), light = hex(p.light), warm = hex(p.fire),
        op = hex(p.veil), white = hex(0xfffef5);
    double r = hypot(x, y);
    if (r > 1.002)
        return {{}, 0};
    double z = sqrt(max(0., 1 - r * r)), a = atan2(y, x);
    double glow = bell((x + .34) * 1.6) * bell((y + .58) * 2.6);
    if (layer == 1) {
        double edge = smooth(.79, .994, r);
        RGB c = mix(deep, dark, .7 + .3 * cos(a * 2));
        double alpha = edge * .62;
        auto coat = [&](RGB col, double t) {
            t = sat(t);
            double b = alpha * (1 - t) + t;
            if (b > 0)
                c = mix(c, col, t / b);
            alpha = b;
        };
        coat(light, .16 * bell((r - .88) / .065));
        coat(op, .55 * bell((r - .948) / .029) * sq(sin(a + .4)));
        coat(white, bell((r - .977) / .014) * (.48 + .52 * sq(cos(a - .78))));
        coat(dark, .6 * smooth(.987, 1, r));
        // broad softbox reflection, narrow grazing highlights, warm transmitted light
        double u = x * .78 + y * .626, v = y * .78 - x * .626;
        coat(white, .34 * bell((u + .77 + .57 * v * v) / .102) * bell((v - .08) / .5));
        coat(white, .79 * bell((u + .837 + .61 * v * v) / .024) * bell((v + .04) / .29));
        coat(white, .93 * bell((u + .78) / .046) * bell((v - .20) / .076));
        coat(white, .84 * bell((u + .76) / .019) * bell((v - .31) / .023));
        coat(light, .66 * bell((r - .916) / .012) * bell((a + .34) / .25));
        coat(white, .86 * bell((r - .91) / .01) * bell((a - 2.83) / .24));
        coat(warm, .88 * bell((r - .875) / .046) * bell((a - .91) / .44));
        coat(white, .96 * bell((r - .884) / .016) * bell((a - .96) / .26));
        return {c, alpha * smooth(1.002, .997, r)};
    }
    double X = x * (1 + .24 * (1 - z)), Y = y * (1 + .24 * (1 - z));
    double w = noise(3 * X + 6, 3 * Y + .4);
    RGB c = mix(dark, deep, .72 - .27 * Y + .32 * X);
    c = mix(c, tint, .62 - .46 * Y + .30 * X + .19 * w);
    c = mix(c, light, glow * .72);
    c = mix(c, op, .77 * bell((X - .57) / .49) * bell((Y + .47) / .54));
    c = mix(c, warm, .98 * bell((X - .32) / .57) * bell((Y - .59) / .49));
    // Thin fluid membranes, with folds changing thickness as they turn edge on.
    for (int k = 0; k < 4; k++) {
        double line = 0;
        switch (k) {
        case 0:
            line = Y + .15 + .30 * sin(X * 2.7 + .35) - .22 * X * X;
            break;
        case 1:
            line = Y - .08 - .28 * sin(X * 2.35 + 1.55) + .44 * X * X + .14 * X;
            break;
        case 2:
            line = Y - .27 + .25 * sin(X * 2.55 - .07) + .19 * X;
            break;
        case 3:
            line = Y - .5 - .22 * sin(X * 3.4 - .32) + .42 * X * X;
            break;
        }
        double q = line + .024 * (w - .5), f = .5 + .5 * sin(4 * X + 2.45 * k + Y);
        RGB col = k == 0 ? light : k == 1 ? op : k == 2 ? tint : warm;
        c = mix(c, k == 1 ? deep : dark, (k == 2 ? .8 : .50) * smooth(-.02, .17, q) * bell((q - .14) / .33));
        c = mix(c, col, (.28 + .50 * f) * bell((q + .052) / (.05 + .11 * f)));
        c = mix(c, white, (.11 + .50 * f) * bell(q / (.005 + .013 * f)));
        c = mix(c, col, .37 * f * bell((q + .027 + .044 * f) / .006));
    }
    c = mix(c, deep, .50 * smooth(.63, .98, r));
    c = mix(c, light, .62 * bell((r - .81) / .1) * bell((a - 2.26) / .6));
    c = mix(c, warm, .93 * bell((X - .46) / .43) * bell((Y - .60) / .23));
    c = mix(c, white, .56 * bell((r - .74) / .04) * bell((a - .74) / .35));
    c = mix(c, white, .18 * glow);
    for (int j = 0; j < 2; j++) {
        double xx = x * (j ? 19 : 7), yy = y * (j ? 19 : 7);
        int u = floor(xx), v = floor(yy);
        if (rand2(u - 37, v) > .77)
            c = mix(c, white,
                    .73 * bell((xx - u - .2 - .6 * rand2(u, v)) / .052) *
                        bell((yy - v - .2 - .6 * rand2(v, u)) / .052));
    }
    return {c, (.67 + .22 * r + .10 * glow) * smooth(1., .995, r)};
}
inline Pixel hills(double x, double y, bool night) {
    double d = hypot((x - .735) * 3.2, y - .39);
    RGB sky = night ? hex(0x1a282e) : hex(0xf9f6ed);
    RGB c = mix(sky, night ? hex(0x60828b) : hex(0xffd7a6),
                (.67 * y + .49 * bell(d / .57)) * smooth(.08, .81, x));
    c = mix(c, night ? hex(0xffe8b9) : hex(0xffac66), smooth(.122, .114, d));
    for (int j = 0; j < 5; j++) {
        double t = x * 5 + 8 * j;
        double edge = .51 + .093 * j + .076 * sin(4.3 * x + 2 * j) + .044 * sin(t * 3) +
                      .2 * (noise(t, 4) - .5) + .087 * (noise(t * 3, 1) - .5) +
                      .035 * (noise(t * 13, 7) - .5) + .019 * (noise(t * 33, 8) - .5) +
                      .011 * (noise(t * 81, 2) - .5) + (.72 - x) * (.27 + j * .061);
        RGB ink = mix(night ? hex(0x80a0a2) : hex(0xe2bd99), night ? hex(0x112e36) : hex(0x245453), j * .25);
        ink = mix(ink, night ? hex(0xa2bbc0) : sky, .43 * smooth(edge, edge + .29, y));
        c = mix(c, ink, .88 * smooth(edge - .004, edge + .003, y));
    }
    c = mix(sky, c, smooth(.13, .67, x + .105 * y));
    return {c + RGB{1, 1, 1} * ((rand2(int(x * 1800), int(y * 560)) - .5) * (night ? 6 : 10)), 1};
}
} // namespace art
