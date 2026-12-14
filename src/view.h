#pragma once
#include <QtWidgets>

class View : public QWidget {
public:
    QImage image;
    int grid = 0;
    bool mirrored = false;
    int shade = 150;
    QList<QWidget*> panels;
    QString countdown;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#0c0e12"));
        QSize size = image.size().scaled(this->size(), Qt::KeepAspectRatio);
        QRect target(QPoint(), size);
        target.moveCenter(rect().center());
        if (!image.isNull()) {
            p.save();
            if (mirrored) {
                p.translate(width(), 0);
                p.scale(-1, 1);
            }
            p.drawImage(target, image);
            p.restore();
            p.setPen(QColor(255,255,255,110));
            for (int i = 1; i < grid; ++i) {
                int x = target.x() + i * target.width() / grid;
                int y = target.y() + i * target.height() / grid;
                p.drawLine(x,target.top(),x,target.bottom());
                p.drawLine(target.left(),y,target.right(),y);
            }
        }
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        // Downsample only the backdrop beneath each floating panel.
        for (auto panel : panels) {
            if (!panel->isVisible()) continue;
            QRect box = panel->geometry();
            QPainterPath path;
            path.addRoundedRect(box, 20, 20);
            p.save();
            p.setClipPath(path);
            QImage blur(box.size()/14, QImage::Format_RGB32);
            blur.fill(QColor("#11141a"));
            if (!image.isNull()) {
                QPainter small(&blur);
                small.scale(1./14, 1./14);
                small.translate(-box.topLeft());
                if (mirrored) {
                    small.translate(width(),0);
                    small.scale(-1,1);
                }
                small.drawImage(target, image);
            }
            p.drawImage(box, blur);
            p.fillPath(path, QColor(29,33,40,shade));
            p.setPen(QColor(255,255,255,65));
            p.drawPath(path);
            p.restore();
        }
        if (!countdown.isEmpty()) {
            p.setPen(Qt::white);
            p.setFont(QFont("Sans", 64, QFont::Bold));
            p.drawText(rect(),Qt::AlignCenter,countdown);
        }
    }
};
