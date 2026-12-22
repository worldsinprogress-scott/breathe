#include "desktop.hpp"
#include "panel.hpp"
#include <QEasingCurve>
#include <QStyle>
#include <QShortcut>
#include <QLockFile>
#include <QProcess>
#include <QVariantAnimation>
#include <QPainterPath>
#include <QStandardPaths>
#include <QFileInfo>
#include <QTimer>
#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusMessage>
#endif

void Desktop::load() {
    QFile f(profile() + "/settings.json");
    auto r = QGuiApplication::primaryScreen()->availableGeometry();
    center = r.bottomRight() - QPoint(116, 119);
    if (!f.open(QIODevice::ReadOnly))
        return;
    auto d = QJsonDocument::fromJson(f.readAll()).object();
    if (d["schema"].toInt() != schemaVersion)
        return;
    s.size = d["size"].toDouble(92);
    s.opacity = d["opacity"].toDouble(.92);
    s.interval = d["interval"].toInt(15);
    s.volume = d["volume"].toDouble(.34);
    s.from = d["from"].toInt(480);
    s.to = d["to"].toInt(1080);
    s.scheduled = d["scheduled"].toBool();
    s.paused = d["paused"].toBool();
    s.cues = d["cues"].toBool();
    s.sound = d["sound"].toInt();
    s.minutes = d["minutes"].toInt(2);
    s.pattern = d["pattern"].toInt();
    s.normalize();
    center = {d["x"].toInt(center.x()), d["y"].toInt(center.y())};
    clock.next = d["deadline"].toDouble();
}
void Desktop::save() {
    saveSoon.stop();
    QJsonObject d{
        {"schema", schemaVersion}, {"size", s.size},  {"opacity", s.opacity}, {"volume", s.volume},
        {"interval", s.interval},  {"from", s.from},  {"to", s.to},           {"scheduled", s.scheduled},
        {"paused", s.paused},      {"cues", s.cues},  {"sound", s.sound},     {"pattern", s.pattern},
        {"minutes", s.minutes},    {"x", center.x()}, {"y", center.y()},      {"deadline", clock.next}};
    QSaveFile f(profile() + "/settings.json");
    auto data = QJsonDocument(d).toJson();
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        error = "Settings could not be saved";
        qWarning("Settings write failed");
    }
}
QString Desktop::status() const {
    if (!error.isEmpty())
        return error;
    if (playing)
        return reminder ? "A quiet moment" : patterns[pattern];
    if (s.paused)
        return "Reminders paused";
    if (!s.inside(minute()))
        return "Outside active hours";
    return "Next at " +
           QLocale().toString(QDateTime::fromSecsSinceEpoch(qint64(clock.next)).time(), QLocale::ShortFormat);
}
QVariantMap Desktop::state() const {
    int m = mode();
    auto p = playing ? session.phases[index] : Phase{In, 0, 0};
    auto screen = orb.screen();
    auto above =
        screen && center.y() + int(std::max(s.size, 84.) * .76) + 45 > screen->availableGeometry().bottom();
    return {{"mode", m},
            {"playing", playing},
            {"paused", s.paused},
            {"size", s.size},
            {"opacity", s.opacity},
            {"reduced", reduced},
            {"wayland", wayland},
            {"above", above},
            {"assets", QUrl::fromLocalFile(media()).toString()},
            {"label", QString::fromUtf8(playing       ? labels[p.cue]
                                        : m == Paused ? "Ⅱ"
                                        : m == Rest   ? "☾"
                                                      : "")},
            {"target", playing ? breathDiameter(s.size, p.level, reduced) : s.size}};
}
// A frame can arrive long after a transition starts. Use the session deadline
// and retain this clock even when the next session restarts elapsed.
void Desktop::beginMotion(double from, double to) {
    motion.from = from;
    motion.to = to;
    if (playing) {
        motion.clock = elapsed;
        motion.start = elapsed.nsecsElapsed() * 1e-9;
        motion.end = begin + session.phases[index].seconds;
    } else {
        motion.clock.start();
        motion.start = 0;
        motion.end = .650;
    }
}

double Desktop::motionDiameter() const {
    const double now = motion.clock.nsecsElapsed() * 1e-9;
    if (now >= motion.end)
        return motion.to;
    static const auto curve = [] {
        QEasingCurve easing(QEasingCurve::BezierSpline);
        easing.addCubicBezierSegment({.46, 0}, {.54, 1}, {1, 1});
        return easing;
    }();
    const double t = (now - motion.start) / (motion.end - motion.start);
    return motion.from + (motion.to - motion.from) * curve.valueForProgress(t);
}

void Desktop::region(double diameter, bool hover, bool above) {
    int d = qRound(diameter);
    QRegion shape(198 - d / 2, 198 - d / 2, d, d, QRegion::Ellipse);
    if (hover) {
        int delta = qRound((playing ? std::max(84., s.size) * .76 : s.size * .52) + 7);
        QPainterPath path;
        path.addRoundedRect(QRectF(102, 198 + (above ? -delta - 36 : delta), 192, 36), 18, 18);
        shape += QRegion(path.toFillPolygon().toPolygon());
    }
    // QPA translates the logical region for Win32, X11 and Wayland.
    if (orb.mask() != shape)
        orb.setMask(shape);
}
void Desktop::moveTo(QPoint pos) {
    auto screen = QGuiApplication::screenAt(pos);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    QRect r = screen->availableGeometry();
    int pad = std::max(100, int(std::ceil(std::max(84., s.size) * .76)) + 4);
    auto area = r.adjusted(pad, pad, -pad, -pad);
    center = area.isValid() ? QPoint(qBound(area.left(), pos.x(), area.right()),
                                     qBound(area.top(), pos.y(), area.bottom()))
                            : r.center();
    if (!wayland)
        orb.setPosition(center - QPoint(198, 198));
    if (panel && panel->isVisible() && !QGuiApplication::screenAt(panel->frameGeometry().center()))
        panel->move(r.center() - panel->rect().center());
    emit changed();
}
void Desktop::moveBy(int dx, int dy) {
    moveTo(center + QPoint(dx, dy));
    saveSoon.start(180);
}
void Desktop::dragWindow() { orb.startSystemMove(); }
void Desktop::resizeOrb(double size) {
    s.size = std::clamp(size, 52., 176.);
    moveTo(center);
    emit animate();
    saveSoon.start(180);
    if (panel)
        panel->sync();
}
void Desktop::silence() {
    if (!sound)
        return;
    auto old = sound;
    sound = nullptr;
    auto fade = new QVariantAnimation(old);
    fade->setStartValue(double(old->volume()));
    fade->setEndValue(0.);
    fade->setDuration(260);
    connect(fade, &QVariantAnimation::valueChanged, old, [old](QVariant v) { old->setVolume(v.toFloat()); });
    connect(fade, &QVariantAnimation::finished, old, &QObject::deleteLater);
    fade->start();
}
void Desktop::play(int n) {
    silence();
    if (s.sound == 3 || s.volume <= 0 || missingAudio || QMediaDevices::defaultAudioOutput().isNull())
        return;
    sound = new QSoundEffect(this);
    sound->setSource(QUrl::fromLocalFile(media() + "note" + QString::number(n) + ".wav"));
    sound->setVolume(float(s.volume));
    sound->play();
}
void Desktop::start(int p, bool automatic) {
    if (playing)
        stop();
    pattern = p;
    session.start(p, s.minutes);
    playing = true;
    reminder = automatic;
    elapsed.start();
    index = -1;
    nextPhase();
    if (automatic)
        play(s.sound);
}
void Desktop::nextPhase() {
    if (!playing)
        return;
    const auto t = elapsed.elapsed() * .001;
    auto i = session.index(t, begin);
    if (i < 0) {
        stop();
        return;
    }
    auto p = session.phases[i];
    if (index != i) {
        index = i;
        refresh();
        emit animate();
        QAccessibleAnnouncementEvent event(&orb, QString::fromUtf8(labels[p.cue]));
        QAccessible::updateAccessibility(&event);
        ++announcements;
        if (!reminder && s.cues && t - begin < .75)
            play(3 + p.cue);
    }
    phase.start(std::max(1, int(std::ceil((begin + p.seconds - t) * 1000))));
}
void Desktop::stop() {
    playing = false;
    phase.stop();
    silence();
    schedule(true);
    emit animate();
}
void Desktop::schedule(bool reset) {
    double now = wall();
    if (reset) {
        clock.reset(s, now);
        save();
    }
    double until = std::min(clock.next - now, 60. - std::fmod(now, 60.) + .03);
    alarm.start(std::max(1, int(std::ceil(until * 1000))));
    refresh();
}
void Desktop::tick() {
    auto old = clock.next;
    if (clock.tick(s, wall(), minute(), playing))
        start(Quick, true);
    if (old != clock.next)
        save();
    schedule();
}
void Desktop::resume(bool sleeping) {
    if (sleeping) {
        if (playing)
            stop();
        return;
    }
    schedule(clock.next <= wall() || clock.next > wall() + s.interval * 60 + 2);
}
void Desktop::refresh() {
    static const char *icons[] = {"glass00", "glass10", "glass20", "glass30", "glass40"};
    int m = mode();
    bool modeChanged = m != lastMode;
    if (modeChanged) {
        lastMode = m;
        tray.setIcon(QIcon(media() + icons[m] + ".png"));
    }
    tray.setToolTip("Breathe · " + status());
    emit changed();
    if (modeChanged && !playing)
        emit animate();
    if (panel)
        panel->sync();
}
void Desktop::settings() {
    if (!panel)
        panel = new Panel(this);
    panel->sync();
    if (panel->isMinimized())
        panel->showNormal();
    if (!panel->isVisible() && !wayland) {
        auto screen = QGuiApplication::screenAt(center);
        auto r = (screen ? screen : QGuiApplication::primaryScreen())->availableGeometry();
        int gap = qMax(84, int(s.size)) * .76 + 22;
        int x = center.x() - gap - panel->width();
        if (x < r.left() + 8)
            x = center.x() + gap;
        panel->move(qBound(r.left(), x, qMax(r.left(), r.right() - panel->width())),
                    qBound(r.top(), center.y() - 282, qMax(r.top(), r.bottom() - panel->height())));
    }
    panel->show();
    panel->raise();
    panel->activateWindow();
    if (panel->windowHandle())
        panel->windowHandle()->requestActivate();
}
void Desktop::command(QString key) {
    if (key == "toggle") {
        if (playing)
            stop();
        else
            start(s.pattern);
    }
    if (key == "pause") {
        s.paused = !s.paused;
        if (reminder && playing)
            stop();
        else
            schedule(true);
    }
    if (key == "settings")
        settings();
    if (key == "quit")
        qApp->quit();
}
void Desktop::rebuildMenu() {
    menu.clear();
    menu.addAction(status())->setEnabled(false);
    menu.addSeparator();
    auto action = [this](QString title, QString key) {
        menu.addAction(title, this, [this, key] { command(key); });
    };
    action(playing ? "End breath" : "Breathe Now", "toggle");
    auto practices = menu.addMenu("Practice");
    for (int p = 0; p < 5; ++p)
        practices->addAction(QString::fromUtf8(patterns[p]), this, [this, p] { start(p); });
    action(s.paused ? "Resume reminders" : "Pause reminders", "pause");
    action("Settings…", "settings");
    menu.addSeparator();
    action("Quit Breathe", "quit");
}
void Desktop::popup() { menu.popup(QCursor::pos()); }
static QString loginFile() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           "/autostart/org.breathe.desktop.desktop";
}
bool Desktop::loginEnabled() {
    if (testing)
        return false;
#ifdef Q_OS_WIN
    return QSettings("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                     QSettings::NativeFormat)
        .contains("BreatheDesktop");
#else
    return QFile::exists(loginFile());
#endif
}
void Desktop::setLogin(bool enable) {
    if (testing)
        return;
    QString path = QCoreApplication::applicationFilePath();
#ifdef Q_OS_WIN
    QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                  QSettings::NativeFormat);
    if (enable)
        run.setValue("BreatheDesktop", "\"" + QDir::toNativeSeparators(path) + "\"");
    else
        run.remove("BreatheDesktop");
    run.sync();
#else
    if (enable) {
        path = qEnvironmentVariable("APPIMAGE", qEnvironmentVariable("BREATHE_LAUNCHER", path));
        if (path.contains('\n') || path.contains('\r'))
            return;
        path.replace("\\", "\\\\\\\\")
            .replace("\"", "\\\\\"")
            .replace("%", "%%")
            .replace("$", "\\\\$")
            .replace("\x60", "\\\\\x60");
        QDir().mkpath(QFileInfo(loginFile()).absolutePath());
        QSaveFile f(loginFile());
        QByteArray data =
            ("[Desktop Entry]\nType=Application\nName=Breathe\nExec=\"" + path + "\"\n").toUtf8();
        if (f.open(QIODevice::WriteOnly) && f.write(data) == data.size())
            f.commit();
    } else
        QFile::remove(loginFile());
#endif
    login = loginEnabled();
    error = login == enable ? "" : "Login preference unavailable";
    refresh();
}
void Desktop::checkTray() {
    bool missing = !QSystemTrayIcon::isSystemTrayAvailable();
    if (fallback != missing) {
        fallback = missing;
        if (fallback) {
            tray.hide();
            settings();
        } else
            tray.show();
        refresh();
    }
}
void Desktop::environment() {
    if (!forcedTheme)
        night = qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    reduced = !qApp->style()->styleHint(QStyle::SH_Widget_Animate);
#ifdef Q_OS_WIN
    BOOL enabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0))
        reduced = !enabled;
#endif
#ifdef Q_OS_LINUX
    if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("GNOME", Qt::CaseInsensitive)) {
        QProcess probe;
        probe.start("gsettings", {"get", "org.gnome.desktop.interface", "enable-animations"});
        if (probe.waitForFinished(750) && probe.readAllStandardOutput().trimmed() == "false")
            reduced = true;
    }
#endif
    if (panel)
        panel->theme();
    refresh();
    emit animate();
}
Desktop::Desktop() {
    testing = qApp->arguments().contains("--verify") || qApp->arguments().contains("--smoke");
    wayland = QGuiApplication::platformName().startsWith("wayland");
    load();
    login = loginEnabled();
    if (clock.next <= wall() || clock.next > wall() + s.interval * 60 + 2)
        clock.reset(s, wall());
    alarm.setSingleShot(true);
    phase.setSingleShot(true);
    saveSoon.setSingleShot(true);
    alarm.setTimerType(Qt::PreciseTimer);
    phase.setTimerType(Qt::PreciseTimer);
    connect(&alarm, &QTimer::timeout, this, &Desktop::tick);
    connect(&phase, &QTimer::timeout, this, &Desktop::nextPhase);
    connect(&saveSoon, &QTimer::timeout, this, &Desktop::save);
    connect(&menu, &QMenu::aboutToShow, this, &Desktop::rebuildMenu);
    connect(&tray, &QSystemTrayIcon::activated, this, [this](auto reason) {
        if (reason == QSystemTrayIcon::Trigger)
            settings();
    });
    tray.setContextMenu(&menu);
    connect(&orb, &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible && wayland && !testing && !QCoreApplication::closingDown())
            QTimer::singleShot(0, this, [this] {
                orb.show();
                settings();
            });
    });
    connect(&orb, &QWindow::activeChanged, this, [this] {
        if (wayland && orb.isActive() && !testing && !panel)
            settings();
    });
    connect(qApp->styleHints(), &QStyleHints::colorSchemeChanged, this, &Desktop::environment);
    connect(qApp, &QGuiApplication::screenRemoved, this,
            [this] { QTimer::singleShot(0, this, [this] { moveTo(center); }); });
    connect(&orb, &QWindow::screenChanged, this, [this] { emit changed(); });
    connect(&watcher, &QFileSystemWatcher::fileChanged, this, [this] { settings(); });
    watcher.addPath(profile() + "/activate");
#ifdef Q_OS_LINUX
    QDBusConnection::systemBus().connect("org.freedesktop.login1", "/org/freedesktop/login1",
                                         "org.freedesktop.login1.Manager", "PrepareForSleep", this,
                                         SLOT(resume(bool)));
#endif
    orb.setTitle("Breathe");
    orb.setColor(Qt::transparent);
    orb.resize(396, 396);
    orb.setFlags(wayland ? Qt::WindowFlags(Qt::Window)
                         : Qt::Tool | Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                               Qt::WindowDoesNotAcceptFocus);
    orb.rootContext()->setContextProperty("host", this);
    orb.setSource(QUrl("qrc:/Orb.qml"));
    if (!orb.rootObject())
        qFatal("Orb component unavailable");
    moveTo(center);
    environment();
    orb.show();
    fallback = !QSystemTrayIcon::isSystemTrayAvailable();
    if (!fallback)
        tray.show();
    else if (!testing)
        settings();
    auto poll = new QTimer(this);
    poll->setInterval(15000);
    connect(poll, &QTimer::timeout, this, &Desktop::checkTray);
    poll->start();
    schedule();
    save();
}
Desktop::~Desktop() {
    save();
    delete panel.data();
    orb.setSource(QUrl());
}
