#include "../src/core.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <thread>
#include <cstring>
#include <cstdio>
using namespace breathe;
int main(int argc, char **argv) {
    if (argc > 1 && std::strcmp(argv[1], "geometry") == 0) {
        for (double size : {52., 92., 176.})
            for (double scale : {1., 1.5, 2.}) {
                double d = size * scale;
                int exterior = 0, interior = 0;
                for (int j = 0; j < 720; j++)
                    for (int k = -2; k < 8; k++) {
                        double r = d / 2 + (k < 0 ? -2.1 + k : 2.1 + k);
                        double theta = j * 3.141592653589793 / 360;
                        bool hit = onOrb(r * cos(theta) / scale, r * sin(theta) / scale, size);
                        assert(hit == (k < 0));
                        hit ? interior++ : exterior++;
                    }
                printf("%.0f pt %.0f%%: %d outside %d inside, zero mismatches\n", size, scale * 100, exterior,
                       interior);
            }
        return 0;
    }
    if (argc > 1 && std::strcmp(argv[1], "deadline") == 0) {
        auto now = []() {
            return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        };
        Settings s;
        Clock c;
        double t = now();
        c.next = t - 8 * 3600;
        for (int i = 0; i < 100; i++)
            assert(!c.tick(s, t, 90));
        assert(c.next == t + 900);
        assert(!c.tick(s, t + 60, 211));  // spring gap in local minutes
        assert(!c.tick(s, t + 120, 152)); // fall fold
        c.next = now() + .3;
        double due = c.next;
        std::this_thread::sleep_for(std::chrono::milliseconds(310));
        double at = now();
        assert(c.tick(s, at, 153));
        assert(!c.tick(s, at, 153));
        printf("Single deadline fired %.3f ms late\n", (at - due) * 1000);
        assert(at - due <= 1);
        return 0;
    }
    Settings s;
    Clock c;
    c.reset(s, 100);
    assert(c.next == 1000);
    assert(!c.tick(s, 999.9, 720));
    assert(c.tick(s, 1000, 720));
    assert(!c.tick(s, 1001, 720));
    assert(c.next == 1900);
    assert(!c.tick(s, 31000, 720));
    assert(c.next == 31900);
    assert(!c.tick(s, 31900, 720, true));
    assert(c.next == 32800);
    assert(!c.tick(s, 32800, 720, false, true));
    assert(c.next == 33700);
    s.paused = true;
    assert(!c.tick(s, 33700, 720));
    s.paused = false;
    s.scheduled = true;
    s.from = 1320;
    s.to = 420;
    for (int i = 0; i < 1440; i++)
        assert(s.inside(i) == (i < 420 || i >= 1320));
    s.from = 420;
    s.to = 1320;
    for (int i = 0; i < 1440; i++)
        assert(s.inside(i) == (i >= 420 && i < 1320));
    s.from = s.to;
    assert(s.inside(720));
    s.minutes = 8;
    s.sound = 7;
    s.interval = -1;
    s.pattern = 10;
    s.size = 200;
    s.normalize();
    assert(s.minutes == 2 && s.sound == 0 && s.interval == 2 && s.pattern == 0 && s.size == 176);
    assert(breathDiameter(92, 0, true) == breathDiameter(92, 1, true));
    Session session;
    for (int p = 0; p <= 4; p++)
        for (int length : lengths) {
            session.start(p, length);
            assert(p == Quick ? session.duration == 30 : std::abs(session.duration - length * 60) <= 9.5);
            double elapsed = 0, begin = 0;
            int j = 0;
            for (auto phase : session.phases) {
                assert(session.index(elapsed, begin) == j++);
                assert(begin == elapsed);
                elapsed += phase.seconds;
            }
            assert(session.index(elapsed, begin) == -1);
        }
    puts("PASS  Shared C++ clock, busy, wake, pause, overnight/day boundaries, 5 patterns x 6 lengths");
}
