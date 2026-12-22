#include "panel.hpp"
#include <QEventLoop>
#include <QKeyEvent>
#include <QThread>
static void settle(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, Qt::PreciseTimer, &loop, &QEventLoop::quit);
    loop.exec();
}
void Desktop::testUI() {
    int failed = 0;
    auto check = [&](bool ok, const char *name) {
        printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok)
            ++failed;
        fflush(stdout);
    };
    auto dir = profile() + "/verification/";
    QDir().mkpath(dir);
    missingAudio = true;
    s = Settings{};
    schedule(true);
    for (int d : {52, 92, 176}) {
        region(d, false, false);
        auto mask = orb.mask();
        int misses = 0, inside = 0, outside = 0;
        for (int y = -180; y <= 180; y += 2)
            for (int x = -180; x <= 180; x += 2) {
                double r = std::hypot(x + .5, y + .5);
                if (std::abs(r - d * .5) <= 2)
                    continue;
                bool hit = mask.contains(QPoint(198 + x, 198 + y));
                if (hit != (r < d * .5))
                    ++misses;
                r < d * .5 ? ++inside : ++outside;
            }
        printf("Native Qt mask %d: %d inside, %d outside, %d mismatches\n", d, inside, outside, misses);
        check(!misses && inside >= 200 && outside >= 5000, "Window input mask");
    }
    region(92, false, false);
    fallback = true;
    tray.hide();
    settings();
    check(panel->findChild<QPushButton *>("more")->isVisible(), "Tray fallback menu");
    fallback = !QSystemTrayIcon::isSystemTrayAvailable();
    if (!fallback)
        tray.show();

    settings();
    settle(200);
    panel->frequency->setValue(5);
    check(s.interval == 5, "Interval");
    panel->hours->click();
    check(s.scheduled, "Hours");
    panel->hours->click();
    panel->pause->click();
    check(s.paused, "Pause");
    panel->pause->click();
    panel->tabs[1]->click();
    for (auto b : panel->soundsList)
        b->click();
    panel->cues->click();
    panel->loudness->setValue(38);
    check(s.cues && s.volume == .38 && s.sound == 3, "Preview controls without audio");
    panel->tabs[2]->click();
    panel->diameter->setValue(120);
    panel->alpha->setValue(70);
    save();
    s = Settings{};
    load();
    check(s.size == 120 && qAbs(s.opacity - .70) < .001, "Persistence");
    moveTo({99999, 99999});
    check(QGuiApplication::screenAt(center) != nullptr, "Display loss");
    panel->tabs[3]->click();
    panel->patternsList[1]->click();
    panel->durations[0]->click();
    check(s.pattern == Box && s.minutes == 1, "Practice controls");
    panel->activateWindow();
    panel->go->setFocus();
    QKeyEvent tab(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    qApp->sendEvent(panel->go, &tab);
    check(!panel->go->hasFocus() && !panel->go->accessibleName().isEmpty(), "Keyboard traversal and name");
    reduced = true;
    int previous = announcements;
    panel->go->click();
    settle(100);
    check(announcements == previous + 1 && playing && !sound, "One phase announcement with no device");
    check(qAbs(orb.rootObject()->property("diameter").toDouble() - breathDiameter(s.size, 1, true)) < 1,
          "Reduce Motion");
    stop();
    reduced = false;
    clock.next = wall() - 8 * 3600;
    resume(false);
    for (int j = 0; j < 100; j++)
        tick();
    check(!playing && clock.next > wall(), "Wake without backlog");
    forcedTheme = true;
    for (bool dark : {false, true}) {
        night = dark;
        panel->theme();
        s = Settings{};
        schedule(true);
        moveTo(QGuiApplication::primaryScreen()->availableGeometry().center());
        emit animate();
        settings();
        panel->pages->setCurrentIndex(0);
        refresh();
        auto prefix = dir + (dark ? "dark-" : "light-");
        auto panelShot = [&](QString name) {
            settle(100);
            check(panel->grab().toImage().scaled(848, 1128).save(prefix + name + ".png"), qPrintable(name));
        };
        // Animated captures have two independent checks: session time and the
        // live QML diameter measured against the accepted 92 pt reference run.
        auto shot = [&](QString name, int ms, int expectedPhase = -1, double referencePt = 0.) {
            if (expectedPhase < 0) {
                settle(ms);
            } else {
                // Match the reference session offsets. Coarse relative sleeps can
                // fire early and accumulate timing errors between Box phases.
                for (auto now = elapsed.elapsed(); now < ms; now = elapsed.elapsed())
                    settle(int(ms - now));
                const auto at = elapsed.elapsed();
                const double diameter = orb.rootObject()->property("diameter").toDouble();
                printf("Capture %s%s: phase %d, elapsed %lld ms, diameter %.3f pt, reference %.2f pt\n",
                       dark ? "dark-" : "light-", qPrintable(name), index, static_cast<long long>(at),
                       diameter, referencePt);
                check(playing && !reduced && index == expectedPhase && at >= ms && at < ms + 150,
                      "Live capture reached the reference phase on time");
                // Allow a few frames of scheduling jitter on the steepest slope.
                // Never resize the orb or search later frames for a closer match.
                check(qAbs(diameter - referencePt) <= 3.0, "Live diameter matches reference motion");
            }
            auto image = orb.grabWindow();
            auto k = image.width() / 396.;
            QImage out(480, 432, QImage::Format_ARGB32);
            out.fill(QColor(dark ? "#17242c" : "#f5f2ea"));
            QPainter p(&out);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(out.rect(), image, QRectF(78 * k, 90 * k, 240 * k, 216 * k));
            p.end();
            check(!image.isNull() && out.save(prefix + name + ".png"), qPrintable(name));
        };
        panelShot("rhythm");
        s.scheduled = true;
        s.from = 1320;
        s.to = 420;
        refresh();
        panelShot("hours");
        s.scheduled = false;
        panel->tabs[1]->click();
        panelShot("sound");
        panel->tabs[2]->click();
        panelShot("orb");
        panel->tabs[3]->click();
        panel->patternsList[1]->click();
        panelShot("practice");
        panel->hide();
        orb.rootObject()->setProperty("over", false);
        shot("idle", 900);
        orb.rootObject()->setProperty("over", true);
        shot("hover", 150);
        orb.rootObject()->setProperty("over", false);
        command("pause");
        shot("paused", 850);
        command("pause");
        s.scheduled = true;
        s.from = (minute() + 30) % 1440;
        s.to = (minute() + 180) % 1440;
        refresh();
        shot("rest", 850);
        s.scheduled = false;
        clock.next = wall();
        tick();
        shot("reminder", 3680, 0, 139.59);
        command("toggle");
        settle(850);
        command("toggle");
        shot("inhale", 2440, 0, 125.14);
        shot("hold", 4760, 1, 139.84);
        shot("exhale", 10360, 2, 110.93);
        stop();
        settle(850);
        start(Sigh);
        shot("sip", 3740, 1, 138.48);
        stop();
    }
    // Deliberately withhold event delivery across both edges. The next
    // transition must start from where the previous one reached in real time.
    auto diameter = [&] { return orb.rootObject()->property("diameter").toDouble(); };
    start(Quick, true);
    QThread::msleep(1005);
    stop();
    check(diameter() > s.size + 3, "Delayed first frame advances the reminder");
    QThread::msleep(700);
    start(Box);
    check(qAbs(diameter() - s.size) < .1, "Missed reset frames cannot enlarge the next inhale");
    stop();
    printf("Checks failed: %d\n", failed);
    qApp->exit(failed ? 1 : 0);
}
