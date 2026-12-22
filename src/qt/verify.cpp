#include "panel.hpp"
#include <QEventLoop>
#include <QKeyEvent>
static void settle(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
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
        auto shot = [&](QString name, int ms) {
            settle(ms);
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
        shot("reminder", 3500);
        command("toggle");
        settle(850);
        command("toggle");
        shot("inhale", 2320);
        shot("hold", 2200);
        shot("exhale", 5650);
        stop();
        settle(850);
        start(Sigh);
        shot("sip", 3560);
        stop();
    }
    printf("Checks failed: %d\n", failed);
    qApp->exit(failed ? 1 : 0);
}
