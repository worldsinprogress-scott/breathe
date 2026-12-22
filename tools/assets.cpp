#include "../src/art.hpp"
#include "../src/sound.hpp"
#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <dispatch/dispatch.h>
#else
#include <QImage>
#endif
using namespace art;
template <typename F> void png(string name, int w, int h, F fn) {
    vector<uint8_t> data(w * h * 4);
    auto bytes = data.data();
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; i++) {
            auto p = fn((i + .5) / w, (j + .5) / h);
            auto b = bytes + 4 * (i + j * w);
            int k = 0;
            for (double c : {p.color.r, p.color.g, p.color.b})
                b[k++] = clamp(round(c), 0., 255.);
            b[3] = round(255 * sat(p.alpha));
        }
    }
#ifdef __APPLE__
    auto url = CFURLCreateFromFileSystemRepresentation(nullptr, (UInt8 *)name.data(), name.size(), false);
    auto dest = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
    auto space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto provider = CGDataProviderCreateWithData(nullptr, bytes, data.size(), nullptr);
    auto img = CGImageCreate(w, h, 8, 32, w * 4, space, kCGImageAlphaLast, provider, nullptr, true,
                             kCGRenderingIntentDefault);
    CGImageDestinationAddImage(dest, img, nullptr);
    if (!CGImageDestinationFinalize(dest))
        abort();
    CGImageRelease(img);
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(space);
    CFRelease(dest);
    CFRelease(url);
#else
    if (!QImage(bytes, w, h, QImage::Format_RGBA8888).save(QString::fromStdString(name)))
        abort();
#endif
}
int main() {
    for (int i = 0; i < 5; i++)
        for (int j = 0; j < 2; j++)
            png("glass" + to_string(i) + to_string(j) + ".png", 576, 576,
                [=](double x, double y) { return orb(i, 2 * x - 1, 2 * y - 1, j); });
    for (int i = 0; i < 2; i++)
        png("hill" + to_string(i) + ".png", 1320, 414, [=](double x, double y) { return hills(x, y, i); });
    png("Icon.png", 1024, 1024, [](double x, double y) {
        auto c = orb(0, (x - .5) * 2.35, (y - .5) * 2.35, 0), p = orb(0, (x - .5) * 2.35, (y - .5) * 2.35, 1);
        return Pixel{mix(c.color, p.color, p.alpha), sat(2 * c.alpha + p.alpha)};
    });
    for (int i = 0; i < 7; i++)
        audio::render("note" + to_string(i) + ".wav", i);
}
