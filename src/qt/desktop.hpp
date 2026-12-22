#pragma once
#include "core.hpp"
#include <QApplication>
#include <QAccessible>
#include <QAudioDevice>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QMediaDevices>
#include <QPainter>
#include <QPainterPath>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QSoundEffect>
#include <QStandardPaths>
#include <QStyleHints>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QWidget>
#include <QPointer>
#include <QWindow>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
using namespace breathe;
inline double wall() { return QDateTime::currentMSecsSinceEpoch() * .001; }
inline int minute() {
    auto t = QTime::currentTime();
    return t.hour() * 60 + t.minute();
}
inline QString media() { return QCoreApplication::applicationDirPath() + "/assets/"; }
inline QString profile() {
    if (QCoreApplication::arguments().contains("--verify") ||
        QCoreApplication::arguments().contains("--smoke")) {
        auto dir = qEnvironmentVariable("BREATHE_TEST_ROOT");
        if (!QDir::isAbsolutePath(dir))
            qFatal("Test directory required");
        return dir;
    }
#ifdef Q_OS_WIN
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Breathe";
#else
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/breathe";
#endif
}
class Panel;
class Desktop : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
  public:
    Settings s;
    Clock clock;
    Session session;
    QElapsedTimer elapsed;
    struct {
        QElapsedTimer clock;
        double from = 0, to = 0;
        double start = 0, end = 0; // seconds on this transition's clock
    } motion;
    int lastMode = -1;
    Q_SLOT void resume(bool sleeping);
    int index = -1, pattern = 0, announcements = 0;
    bool playing = false, reminder = false, reduced = false, login = false, testing = false,
         missingAudio = false;
    bool wayland = false, fallback = false, forcedTheme = false, night = false;
    double begin = 0;
    QPoint center;
    QQuickView orb;
    QPointer<Panel> panel;
    QMenu menu;
    QSystemTrayIcon tray;
    QTimer alarm, phase, saveSoon;
    QFileSystemWatcher watcher;
    QSoundEffect *sound = nullptr;
    QString error;
    Desktop();
    ~Desktop();
    Mode mode() const { return playing ? (reminder ? Reminder : Guided) : s.background(minute()); }
    QString status() const;
    QVariantMap state() const;
    void load();
    void save();
    void schedule(bool reset = false);
    void tick();
    void play(int note);
    void silence();
    void nextPhase();
    void start(int p, bool automatic = false);
    void stop();
    void refresh();
    void moveTo(QPoint pos);
    void settings();
    void environment();
    void rebuildMenu();
    void setLogin(bool enable);
    bool loginEnabled();
    void testUI();
    void profileRun();
    void checkTray();
    Q_INVOKABLE void beginMotion(double from, double to);
    Q_INVOKABLE double motionDiameter() const;
    Q_INVOKABLE void command(QString name);
    Q_INVOKABLE void resizeOrb(double size);
    Q_INVOKABLE void moveBy(int dx, int dy);
    Q_INVOKABLE void region(double diameter, bool hover, bool above);
    Q_INVOKABLE void dragWindow();
    Q_INVOKABLE void popup();
  signals:
    void changed();
    void animate();
};
