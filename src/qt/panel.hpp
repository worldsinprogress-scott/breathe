#pragma once
#include "desktop.hpp"
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QTimeEdit>
#include <QCheckBox>
class Panel : public QWidget {
  public:
    Desktop *host;
    QLabel *status, *interval, *volume, *size, *opacity, *info;
    QCheckBox *hours, *login, *cues;
    QTimeEdit *from, *to;
    QSlider *frequency, *loudness, *diameter, *alpha;
    QPushButton *go, *pause;
    QList<QPushButton *> tabs, intervals, soundsList, patternsList, durations;
    QStackedWidget *pages;
    QPixmap hill;
    explicit Panel(Desktop *);
    void paintEvent(QPaintEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void theme();
    void sync();
};
