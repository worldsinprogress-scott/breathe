#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <string>

namespace breathe {
constexpr int schemaVersion = 1;
inline double breathDiameter(double size,double level,bool reduced){
    return std::max(84.,size)*(reduced?1.17:1.04+.48*level);
}
inline bool onOrb(double x,double y,double diameter){
    return x*x+y*y <= diameter*diameter*.25;
}
enum Mode { Calm, Reminder, Guided, Paused, Rest };
enum Pattern { Quick, Box, LongExhale, Coherent, Sigh };
enum Cue { In, Hold, Out, Sip };
struct Phase {
    Cue cue;
    double seconds, level;
};
constexpr const char *patterns[] = {"Quick calm", "Box", "4–7–8", "Coherent", "Physiological sigh"};
constexpr const char *descriptions[] = {"4 in  ·  6 out", "4 in  ·  4 hold  ·  4 out  ·  4 hold",
                                        "4 in  ·  7 hold  ·  8 out", "5 in  ·  5 out",
                                        "3 in  ·  1 more  ·  6 out"};
constexpr const char *labels[] = {"Inhale", "Hold", "Exhale", "Sip in"};
constexpr const char *sounds[] = {"River bowl", "Hinoki bell", "Dusk bronze", "Silent"};
constexpr int presets[] = {5, 10, 15, 20, 30, 45};
constexpr int lengths[] = {1, 2, 3, 5, 10, 15};
inline std::vector<Phase> cycle(int pattern) {
    switch (pattern) {
    case Box:
        return {{In, 4, 1}, {Hold, 4, 1}, {Out, 4, 0}, {Hold, 4, 0}};
    case LongExhale:
        return {{In, 4, 1}, {Hold, 7, 1}, {Out, 8, 0}};
    case Coherent:
        return {{In, 5, 1}, {Out, 5, 0}};
    case Sigh:
        return {{In, 3, .74}, {Sip, 1, 1}, {Out, 6, 0}};
    default:
        return {{In, 4, 1}, {Out, 6, 0}};
    }
}
struct Session {
    std::vector<Phase> phases;
    double duration = 0;
    void start(int pattern, int minutes) {
        phases.clear();
        duration = 0;
        auto one = cycle(pattern);
        double period = 0;
        for (auto p : one)
            period += p.seconds;
        int count = pattern == Quick ? 3 : std::max(1, int(std::round(minutes * 60 / period)));
        for (int i = 0; i < count; i++)
            for (auto p : one) {
                phases.push_back(p);
                duration += p.seconds;
            }
    }
    int index(double t, double &begin) const {
        begin = 0;
        for (int i = 0; i < (int)phases.size(); ++i) {
            if (t < begin + phases[i].seconds)
                return i;
            begin += phases[i].seconds;
        }
        return -1;
    }
};
struct Settings {
    int interval = 15, from = 8 * 60, to = 18 * 60, pattern = Quick, minutes = 2, sound = 0;
    double size = 92, opacity = .92, volume = .34;
    bool scheduled = false, paused = false, cues = false;
    void normalize(){
        interval=std::clamp(interval,2,60);
        from=std::clamp(from,0,1439); to=std::clamp(to,0,1439);
        size=std::clamp(size,52.,176.); opacity=std::clamp(opacity,.25,1.);
        volume=std::clamp(volume,0.,1.);
        if(pattern<0||pattern>4) pattern=Quick;
        if(sound<0||sound>3) sound=0;
        if(std::find(lengths,lengths+6,minutes)==lengths+6) minutes=2;
    }
    bool inside(int t) const {
        return !scheduled || from == to || (from < to ? t >= from && t < to : t >= from || t < to);
    }
    Mode background(int t) const { return paused ? Paused : inside(t) ? Calm : Rest; }
};
// Absolute Unix deadlines. Skip stale deadlines, never replay a backlog.
struct Clock {
    double next = 0;
    void reset(const Settings &s, double now) { next = now + s.interval * 60; }
    bool tick(const Settings &s, double now, int minute, bool busy = false, bool discontinuity = false) {
        double wait = next - now;
        if (discontinuity || wait > s.interval * 60 + 2 || wait < -1) {
            reset(s, now);
            return false;
        }
        if (wait > 0)
            return false;
        reset(s, now);
        return !busy && s.background(minute) == Calm;
    }
};
inline double ease(double t) {
    t = std::clamp(t, 0., 1.);
    return t * t * t * (10 + t * (-15 + 6 * t));
}
} // namespace breathe

