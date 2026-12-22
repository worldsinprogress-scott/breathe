#include "desktop.hpp"
#include <QEventLoop>
#include <QThread>
#include <cstdio>
#include <memory>
#include <mutex>
#ifdef Q_OS_WIN
#include <psapi.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#ifdef Q_OS_MACOS
#include <mach/mach.h>
#endif
#endif

namespace {
double seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Usage {
    double wall = seconds(), cpu = 0, rss = 0;
    Usage() {
#ifdef Q_OS_WIN
        FILETIME born, dead, kernel, user;
        PROCESS_MEMORY_COUNTERS memory{};
        if (!GetProcessTimes(GetCurrentProcess(), &born, &dead, &kernel, &user) ||
            !GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)))
            qFatal("Process metrics unavailable");
        auto asDouble = [](FILETIME f) {
            return (double(f.dwHighDateTime) * 4294967296. + f.dwLowDateTime) / 1e7;
        };
        cpu = asDouble(user) + asDouble(kernel);
        rss = memory.WorkingSetSize / 1048576.;
#else
        struct rusage usage{};
        getrusage(RUSAGE_SELF, &usage);
        cpu = usage.ru_utime.tv_sec + usage.ru_stime.tv_sec +
              1e-6 * (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec);
#ifdef Q_OS_MACOS
        mach_task_basic_info_data_t info{};
        mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
        task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count);
        rss = info.resident_size / 1048576.;
#else
        QFile f("/proc/self/statm");
        if (!f.open(QIODevice::ReadOnly))
            qFatal("RSS unavailable");
        rss = f.readAll().split(' ').at(1).toDouble() * sysconf(_SC_PAGESIZE) / 1048576.;
#endif
#endif
    }
    double report(const char *name, double peak) const {
        Usage end;
        auto span = end.wall - wall;
        auto pct = (end.cpu - cpu) * 100 / span;
        printf("%s %.3f s, %.3f%% of one core, sampled peak RSS %.2f MiB\n", name, span, pct, peak);
        fflush(stdout);
        return pct;
    }
};
struct Frames {
    std::mutex lock;
    std::vector<double> intervals;
    double first = 0, prev = 0;
};
void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, Qt::PreciseTimer, &loop, &QEventLoop::quit);
    loop.exec();
}
} // namespace
void Desktop::profileRun() {
    s = Settings{};
    schedule(true);
    emit animate();
    if (reduced)
        qFatal("Disable reduced motion for the motion benchmark");
    wait(60000);
    Usage idle;
    double peak = idle.rss;
    while (seconds() - idle.wall < 300) {
        if (playing)
            qFatal("Idle run interrupted");
        wait(1000);
        peak = std::max(peak, Usage{}.rss);
    }
    bool ok = idle.report("Idle", peak) < 1. && peak > 0 && peak <= 120;
    Usage active;
    peak = active.rss;
    for (int round = 0; round < 3; round++) {
        clock.next = wall();
        tick();
        bool heard = false;
        while (playing) {
            wait(200);
            peak = std::max(peak, Usage{}.rss);
            heard |= sound && sound->isPlaying();
        }
        printf("Reminder %d playback %d\n", round + 1, heard);
        ok &= heard;
    }
    ok &= active.report("Three reminders", peak) <= 5. && peak <= 160;
    start(Box);
    auto frames = std::make_shared<Frames>();
    auto link = connect(
        &orb, &QQuickWindow::frameSwapped, this,
        [frames] {
            std::lock_guard<std::mutex> guard(frames->lock);
            double t = seconds();
            if (frames->prev)
                frames->intervals.push_back((t - frames->prev) * 1000);
            else
                frames->first = t;
            frames->prev = t;
        },
        Qt::DirectConnection);
    wait(60500);
    disconnect(link);
    std::lock_guard<std::mutex> guard(frames->lock);
    auto &samples = frames->intervals;
    if (samples.empty())
        qFatal("No swaps recorded");
    std::sort(samples.begin(), samples.end());
    double duration = frames->prev - frames->first;
    double fps = samples.size() / duration, p95 = samples[std::ceil(.95 * samples.size()) - 1];
    printf("Qt frame swaps %.3f s, %.2f fps, p95 %.3f ms, max %.3f ms\n", duration, fps, p95, samples.back());
    ok &= duration >= 60 && fps >= 59 && p95 <= 18 && samples.back() <= 50;
    qApp->exit(ok ? 0 : 1);
}
