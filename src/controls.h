#pragma once
#include <QtWidgets>

class ModeButton : public QAbstractButton {
    bool movie;
public:
    explicit ModeButton(bool video) : movie(video) {
        setFixedSize(54,50);
        setCheckable(true);
        setAutoExclusive(true);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(video ? "Video mode" : "Photo mode");
        setToolTip(accessibleName());
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (isChecked() || underMouse())
            p.fillRect(rect(),QColor(255,255,255,isChecked()?62:28));
        p.setPen(QPen(Qt::white,1.9,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        if (movie) {
            p.drawRoundedRect(QRectF(14,17,18,16),3,3);
            p.drawPolygon(QPolygonF{{32,23},{40,18},{40,32},{32,27}});
        } else {
            p.drawRoundedRect(QRectF(14,17,26,18),3,3);
            p.drawEllipse(QPointF(27,26),5.5,5.5);
            p.drawPolyline(QPolygonF{{21,17},{23,14},{31,14},{33,17}});
        }
    }
};

class Shutter : public QAbstractButton {
public:
    bool video = false, active = false;
    Shutter() {
        setFixedSize(88,88);
        setCursor(Qt::PointingHandCursor);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Qt::white,4));
        p.setBrush(QColor(0,0,0,70));
        p.drawEllipse(QPoint(44,44),40,40);
        p.setPen(Qt::NoPen);
        p.setBrush(video ? QColor("#ef3230") : QColor("#fafafa"));
        if (active) p.drawRoundedRect(QRectF(26,26,36,36),7,7);
        else p.drawEllipse(QPoint(44,44),isDown()?29:33,isDown()?29:33);
    }
};

class Gallery : public QAbstractButton {
public:
    QImage still, movie;
    bool video = false;
    Gallery() {
        setFixedSize(60,60);
        setCursor(Qt::PointingHandCursor);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath circle;
        circle.addEllipse(QRectF(3,3,54,54));
        p.setClipPath(circle);
        p.fillPath(circle,QColor("#282c34"));
        auto &thumb = video ? movie : still;
        if (thumb.isNull()) {
            p.setPen(Qt::white);
            p.drawText(rect(),Qt::AlignCenter,"Open");
        } else {
            p.drawImage((width()-thumb.width())/2,(height()-thumb.height())/2,thumb);
        }
        p.setClipping(false);
        p.setPen(QPen(Qt::white,2.5));
        p.drawPath(circle);
    }
};
