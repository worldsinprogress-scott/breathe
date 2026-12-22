#include "panel.hpp"
#include <QCloseEvent>
#include <QShortcut>
#include <QMouseEvent>
#include <QStyle>
#include <QWindow>
#include <QPainterPath>
#include <QKeyEvent>
#include <QToolButton>

class Toggle : public QCheckBox {
  public:
    using QCheckBox::QCheckBox;
    bool hitButton(const QPoint &p) const override { return rect().contains(p); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        bool dark = palette().windowText().color().lightness() > 140;
        p.setPen(hasFocus() ? QPen(QColor("#c58946"), 2) : QPen(Qt::NoPen));
        p.setBrush(QColor(isChecked() ? (dark ? "#76bca8" : "#175d54") : (dark ? "#4a5659" : "#d8d9d2")));
        p.drawRoundedRect(QRectF(1, 2, 40, 22), 11, 11);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(isChecked() ? 20 : 3, 4, 19, 18);
    }
};
static QLabel *label(QWidget *w, int x, int y, int width, QString value, bool bold = false) {
    auto l = new QLabel(value, w);
    l->setGeometry(x, y, width, 22);
    if (bold)
        l->setObjectName("strong");
    return l;
}
static QLabel *indicator(QWidget *w, int y) {
    auto l = label(w, 274, y, 98, "", true);
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}
template <class F>
static QPushButton *button(QWidget *w, QRect area, QString text, F callback, QString type = "chip") {
    auto b = new QPushButton(text, w);
    b->setGeometry(area);
    b->setAccessibleName(text);
    b->setObjectName(type);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::StrongFocus);
    QObject::connect(b, &QPushButton::clicked, w, callback);
    return b;
}
template <class F> static QSlider *slider(QWidget *w, int y, int lo, int hi, QString name, F callback) {
    auto a = new QSlider(Qt::Horizontal, w);
    a->setGeometry(0, y, 372, 24);
    a->setAccessibleName(name);
    a->setRange(lo, hi);
    QObject::connect(a, &QSlider::valueChanged, w, callback);
    return a;
}
template <class F> static QCheckBox *toggle(QWidget *w, int y, QString name, F callback) {
    label(w, 0, y, 300, name, true);
    auto c = new Toggle(w);
    c->setGeometry(330, y - 1, 42, 26);
    c->setAccessibleName(name);
    QObject::connect(c, &QCheckBox::clicked, w, callback);
    return c;
}
static void selected(QList<QPushButton *> &list, int i) {
    for (int k = 0; k < list.size(); k++) {
        auto b = list[k];
        b->setCheckable(true);
        b->setChecked(i == k);
    }
}
Panel::Panel(Desktop *d)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), host(d) {
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle("Breathe Settings");
    setFixedSize(424, 564);
    auto close = button(this, {380, 15, 28, 28}, "×", [this] { this->close(); }, "close");
    close->setAccessibleName("Close settings");
    status = label(this, 42, 87, 238, "");
    pages = new QStackedWidget(this);
    pages->setGeometry(26, 181, 372, 302);
    QStringList headings = {"Rhythm", "Sound", "Orb", "Practice"};
    for (int k = 0; k < 4; k++) {
        auto b = button(
            this, {18 + 97 * k, 132, 97, 48}, headings[k],
            [this, k] {
                pages->setCurrentIndex(k);
                sync();
            },
            "tab");
        tabs << b;
        pages->addWidget(new QWidget);
    }
    auto rhythm = pages->widget(0), audio = pages->widget(1), orb = pages->widget(2),
         practice = pages->widget(3);
    label(rhythm, 0, 18, 250, "Remind me every", true);
    interval = indicator(rhythm, 18);
    frequency = slider(rhythm, 47, 2, 60, "Interval in minutes", [d](int n) {
        d->s.interval = n;
        d->schedule(true);
    });
    for (int n : presets) {
        auto b = button(rhythm, {int(63 * intervals.size()), 82, 56, 29}, QString::number(n), [d, n] {
            d->s.interval = n;
            d->schedule(true);
        });
        b->setAccessibleName(QString::number(n) + " minutes");
        intervals << b;
    }
    hours = toggle(rhythm, 150, "Active hours", [d](bool on) {
        d->s.scheduled = on;
        d->schedule(true);
    });
    info = label(rhythm, 0, 186, 370, "All day, whenever your computer is awake.");
    for (int k = 0; k < 2; k++) {
        auto t = new QTimeEdit(rhythm);
        t->setDisplayFormat(k ? "'To'    HH:mm" : "'From'    HH:mm");
        t->setGeometry(191 * k, 182, 178, 32);
        t->setAccessibleName(k ? "To" : "From");
        (k ? to : from) = t;
        connect(t, &QTimeEdit::timeChanged, this, [d, k](QTime v) {
            (k ? d->s.to : d->s.from) = v.hour() * 60 + v.minute();
            d->schedule(true);
        });
    }
    login = toggle(rhythm, 261, "Open at login", [d](bool on) { d->setLogin(on); });
    label(audio, 0, 19, 300, "Reminder sound", true);
    for (int i = 0; i < 4; i++)
        soundsList << button(audio, {191 * (i % 2), 53 + 43 * (i / 2), 181, 36}, sounds[i], [d, i] {
            d->s.sound = i;
            d->save();
            d->play(i);
            d->refresh();
        });
    label(audio, 0, 157, 220, "Volume", true);
    volume = indicator(audio, 157);
    loudness = slider(audio, 189, 0, 100, "Volume", [d](int n) {
        d->s.volume = n * .01;
        d->saveSoon.start(180);
        if (d->sound && d->sound->isPlaying())
            d->sound->setVolume(n * .01f);
        else
            d->play(d->s.sound);
        d->refresh();
    });
    cues = toggle(audio, 236, "Breath cues", [d](bool on) {
        d->s.cues = on;
        d->save();
        if (on)
            d->play(3);
        else
            d->silence();
    });
    label(audio, 0, 260, 370, "Soft notes at each guided phase.");
    label(orb, 0, 24, 220, "Diameter", true);
    size = indicator(orb, 24);
    diameter = slider(orb, 59, 52, 176, "Orb diameter", [d](int n) { d->resizeOrb(n); });
    label(orb, 0, 114, 220, "Opacity", true);
    opacity = indicator(orb, 114);
    alpha = slider(orb, 147, 25, 100, "Orb opacity", [d](int n) {
        d->s.opacity = n * .01;
        d->saveSoon.start(180);
        d->refresh();
    });
    label(orb, 0, 198, 372, "Drag the orb to move it. Scroll or pinch to resize.");
    button(orb, {0, 239, 178, 34}, "Reset appearance", [d] {
        d->s.opacity = .92;
        d->resizeOrb(92);
    });
    for (int i = 0; i < 5; i++) {
        auto b = button(
            practice, {0, 10 + 40 * i, 372, 39}, patterns[i],
            [d, i] {
                d->s.pattern = i;
                d->save();
                d->refresh();
            },
            "pattern");
        auto timing = label(b, 149, 8, 221, descriptions[i]);
        timing->setObjectName("timing");
        timing->setAttribute(Qt::WA_TransparentForMouseEvents);
        b->setAccessibleDescription(descriptions[i]);
        patternsList << b;
    }
    auto caption = label(practice, 0, 220, 370, "Session length in minutes", true);
    caption->setObjectName("caption");
    for (int n : lengths) {
        auto b = button(practice, {int(63 * durations.size()), 250, 56, 31}, QString::number(n), [d, n] {
            d->s.minutes = n;
            d->save();
            d->refresh();
        });
        b->setAccessibleName(QString::number(n) + " minutes");
        durations << b;
    }
    pause = button(this, {24, 503, 127, 40}, "Pause", [d] { d->command("pause"); }, "plain");
    go = button(
        this, {158, 502, 240, 42}, "Breathe now",
        [this, d] {
            bool was = d->playing;
            d->command("toggle");
            if (!was && !d->fallback)
                hide();
        },
        "primary");
    auto quit = button(this, {346, 15, 29, 28}, "⋯", [d] { d->popup(); }, "close");
    quit->setAccessibleName("Breathe menu including Quit");
    for (auto key : {"Ctrl+B", "Ctrl+P", "Ctrl+Q", "Escape", "Ctrl+W", "Ctrl+Left", "Ctrl+Right", "Ctrl+Up",
                     "Ctrl+Down"}) {
        QString k = key;
        auto shortcut = new QShortcut(QKeySequence(k), this);
        connect(shortcut, &QShortcut::activated, this, [this, d, k] {
            if (k == "Ctrl+B")
                d->command("toggle");
            else if (k == "Ctrl+P")
                d->command("pause");
            else if (k == "Ctrl+Q")
                d->command("quit");
            else if (k == "Escape" || k == "Ctrl+W")
                this->close();
            else if (!d->wayland)
                d->moveBy(k.endsWith("Left")    ? -10
                          : k.endsWith("Right") ? 10
                                                : 0,
                          k.endsWith("Up")     ? -10
                          : k.endsWith("Down") ? 10
                                               : 0);
        });
    }
    quit->setObjectName("more");
    theme();
    sync();
}
void Panel::theme() {
    bool dark = host->night;
    hill = QPixmap(media() + (dark ? "hill1.png" : "hill0.png"));
    QString fg = dark ? "#e7f0ea" : "#193f3d", muted = dark ? "#a7bcb9" : "#506963",
            accent = dark ? "#a1decd" : "#175d54", paper = dark ? "#19282d" : "#faf8f1",
            chip = dark ? "#2c3a3e" : "#eaeae2";
    setStyleSheet(QString(R"(
        QWidget{color:%1;font-size:13px;background:transparent}
        QLabel{color:%2}
        QLabel#strong, QLabel#caption{font-size:15px;font-weight:600;color:%1}
        QLabel#timing{font-size:12px}
        QPushButton{border:1px solid transparent;border-radius:14px;padding:0}
        QPushButton#chip,QPushButton#close,QTimeEdit{background:%5}
        QPushButton#close,QPushButton#more{font-size:20px;background:%5}
        QPushButton#tab{color:%2;border-radius:0}
        QPushButton#tab:checked{color:%3;font-weight:600;border-bottom:2px solid %3}
        QPushButton#pattern{text-align:left;padding-left:10px;border-radius:9px;font-weight:600}
        QPushButton#pattern:checked{background:%5;color:%3}
        QPushButton#primary,QPushButton#chip:checked{background:%3;color:%4;font-weight:600}
        QPushButton#primary{border-radius:21px;font-size:14px}
        QPushButton:hover{border:1px solid %3}
        QPushButton:focus,QCheckBox:focus,QTimeEdit:focus,QSlider:focus{border:2px solid #c58946}
        QSlider::groove:horizontal{background:%5;height:6px;border-radius:3px}
        QSlider::sub-page:horizontal{background:%3;border-radius:3px}
        QSlider::handle:horizontal{width:26px;margin:-5px 0;border-radius:8px;background:white;border:1px solid #adb6ae}
        QTimeEdit{border-radius:8px;padding-left:8px}
    )")
                      .arg(fg, muted, accent, paper, chip));
    update();
}
void Panel::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(rect(), 20, 20);
    p.setClipPath(clip);
    p.fillRect(rect(), QColor(host->night ? "#19282d" : "#faf8f1"));
    p.drawPixmap(QRect(0, 0, 424, 132), hill);
    p.setPen(QColor(host->night ? "#e7f0ea" : "#193f3d"));
    QFont f("Georgia");
    f.setStyleHint(QFont::Serif);
    f.setPixelSize(40);
    p.setFont(f);
    p.drawText(26, 74, "Breathe");
    p.setBrush(p.pen().color());
    p.setPen(Qt::NoPen);
    p.drawEllipse(29, 95, 7, 7);
    p.setPen(QColor(host->night ? "#39494b" : "#dcded5"));
    for (int y : {180, 484})
        p.drawLine(26, y, 398, y);
    if (pages->currentIndex() == 0)
        for (int y : {311, 423})
            p.drawLine(26, y, 398, y);
}
void Panel::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton)
        windowHandle()->startSystemMove();
}
void Panel::closeEvent(QCloseEvent *e) {
    if (host->fallback) {
        e->ignore();
        showMinimized();
    } else
        QWidget::closeEvent(e);
}
void Panel::sync() {
    auto &s = host->s;
    findChild<QPushButton *>("more")->setVisible(host->fallback);
    status->setText(host->status());
    selected(tabs, pages->currentIndex());
    selected(patternsList, s.pattern);
    selected(soundsList, s.sound);
    selected(intervals, int(std::find(presets, presets + 6, s.interval) - presets));
    selected(durations, int(std::find(lengths, lengths + 6, s.minutes) - lengths));
    auto track = [](QSlider *b, int n) {
        QSignalBlocker block(b);
        b->setValue(n);
    };
    track(frequency, s.interval);
    track(diameter, qRound(s.size));
    track(loudness, qRound(s.volume * 100));
    track(alpha, qRound(s.opacity * 100));
    interval->setText(QString::number(s.interval) + " min");
    size->setText(QString::number(qRound(s.size)) + " pt");
    opacity->setText(QString::number(qRound(s.opacity * 100)) + "%");
    volume->setText(QString::number(qRound(s.volume * 100)) + "%");
    hours->setChecked(s.scheduled);
    login->setChecked(host->login);
    cues->setChecked(s.cues);
    info->setVisible(!s.scheduled);
    for (auto t : {from, to}) {
        QSignalBlocker block(t);
        int n = t == from ? s.from : s.to;
        t->setTime(QTime(n / 60, n % 60));
        t->setVisible(s.scheduled);
    }
    for (auto b : durations)
        b->setVisible(s.pattern != Quick);
    findChild<QLabel *>("caption")->setText(s.pattern == Quick ? "Three easy breaths  ·  30 seconds"
                                                               : "Session length in minutes");
    pause->setText(s.paused ? "▶   Resume" : "Ⅱ   Pause");
    go->setText(host->playing ? "■   End breath" : "▶   Breathe now");
    pause->setAccessibleName(s.paused ? "Resume reminders" : "Pause reminders");
    go->setAccessibleName(host->playing ? "End breath" : "Breathe now");
    update();
}
