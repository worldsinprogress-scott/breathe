#include "desktop.hpp"
#include "panel.hpp"
#include <QLockFile>
#include <QThread>
#include <QFileInfo>
#include <QAbstractNativeEventFilter>
#include <QStyleFactory>

#include <QAbstractButton>
#include <QProcess>

#ifdef Q_OS_WIN
struct NativeEvents : QAbstractNativeEventFilter {
    Desktop *app;
    bool nativeEventFilter(const QByteArray &, void *msg, qintptr *) override {
        auto event = static_cast<MSG *>(msg);
        if (event->message == WM_SETTINGCHANGE)
            QTimer::singleShot(0, app, &Desktop::environment);
        if (event->message == WM_TIMECHANGE || event->message == WM_POWERBROADCAST) {
            bool sleeping = event->message == WM_POWERBROADCAST && event->wParam == PBT_APMSUSPEND;
            QTimer::singleShot(0, app, [this, sleeping] { app->resume(sleeping); });
        }
        if (event->message == WM_DPICHANGED)
            QTimer::singleShot(0, app, [this] { app->moveTo(app->center); });
        return false;
    }
};
#endif
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("Breathe");
    app.setQuitOnLastWindowClosed(false);
    app.setWindowIcon(QIcon(media() + "Icon.png"));
    if (!QDir().mkpath(profile()))
        return 2;
    QLockFile lock(profile() + "/breathe.lock");
    lock.setStaleLockTime(0);
    QFile activate(profile() + "/activate");
    if (!lock.tryLock()) {
        if (lock.error() != QLockFile::LockFailedError ||
            !activate.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return 3;
        activate.write("focus");
        activate.close();
        return 0;
    }
    if (!activate.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return 4;
    activate.close();
    Desktop host;
#ifdef Q_OS_WIN
    NativeEvents events;
    events.app = &host;
    app.installNativeEventFilter(&events);
#endif
    if (app.arguments().contains("--verify")) {
        if (app.arguments().contains("--profile"))
            QTimer::singleShot(800, &host, &Desktop::profileRun);
        else
            QTimer::singleShot(800, &host, &Desktop::testUI);
    }
    if (app.arguments().contains("--smoke"))
        QTimer::singleShot(500, &host, [&] {
            QProcess second;
            second.start(QCoreApplication::applicationFilePath(), {"--smoke", "--secondary"});
            if (app.arguments().contains("--secondary") || !second.waitForFinished(8000) ||
                second.exitCode() != 0) {
                app.exit(4);
                return;
            }
            QTimer::singleShot(800, &host, [&] {
                auto ok = host.orb.isVisible() && host.panel && host.panel->isVisible();
                printf("Qt relaunch focus %d\n", ok);
                app.exit(ok ? 0 : 5);
            });
        });
    return app.exec();
}
