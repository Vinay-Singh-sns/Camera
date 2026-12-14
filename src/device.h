#pragma once
#include <QtWidgets>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>

struct Mode {
    int width, height, rate, divisor;
    bool jpeg;
    double fps() const { return double(rate) / divisor; }
    QString label() const {
        return QString("%1 × %2  ·  %3 fps  ·  %4").arg(width).arg(height)
            .arg(fps(), 0, 'g', 5).arg(jpeg ? "MJPG" : "YUYV");
    }
};

class Device {
public:
    int fd = -1;
    QString path;
    QList<Mode> modes;
    ~Device() { clear(); }

    void clear() {
        if (fd >= 0) ::close(fd);
        fd = -1;
        modes.clear();
    }

    void select(QString device) {
        clear();
        path = device;
        fd = ::open(QFile::encodeName(path).constData(), O_RDWR | O_CLOEXEC);
        if (fd < 0) return;
        for (auto format : {V4L2_PIX_FMT_MJPEG, V4L2_PIX_FMT_YUYV}) {
            v4l2_frmsizeenum size{};
            size.pixel_format = format;
            for (; ioctl(fd, VIDIOC_ENUM_FRAMESIZES, &size) == 0; ++size.index) {
                if (size.type != V4L2_FRMSIZE_TYPE_DISCRETE) continue;
                v4l2_frmivalenum interval{};
                interval.pixel_format = format;
                interval.width = size.discrete.width;
                interval.height = size.discrete.height;
                for (; ioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &interval) == 0; ++interval.index) {
                    auto fraction = interval.discrete;
                    if (interval.type != V4L2_FRMIVAL_TYPE_DISCRETE ||
                        !fraction.numerator || !fraction.denominator) continue;
                    modes.append(Mode{int(interval.width), int(interval.height),
                        int(fraction.denominator), int(fraction.numerator), format == V4L2_PIX_FMT_MJPEG});
                }
            }
        }
        auto score = [](Mode m) {
            return std::make_tuple(m.fps() >= 24, m.width*m.height,
                                   std::min(30., m.fps()), !m.jpeg, -m.fps());
        };
        std::sort(modes.begin(), modes.end(), [&](Mode a, Mode b){ return score(a) > score(b); });
    }

    void controls(QFormLayout *form) {
        while (form->rowCount()) form->removeRow(0);
        v4l2_queryctrl query{};
        query.id = V4L2_CTRL_FLAG_NEXT_CTRL;
        while (ioctl(fd, VIDIOC_QUERYCTRL, &query) == 0) {
            auto id = query.id;
            query.id |= V4L2_CTRL_FLAG_NEXT_CTRL;
            if (query.flags & (V4L2_CTRL_FLAG_DISABLED | V4L2_CTRL_FLAG_READ_ONLY)) continue;
            v4l2_control current{id, 0};
            if (ioctl(fd, VIDIOC_G_CTRL, &current)) continue;
            auto label = QString::fromUtf8(reinterpret_cast<char*>(query.name));
            auto writeValue = [this, id](int value) {
                v4l2_control control{id, value};
                if (ioctl(fd, VIDIOC_S_CTRL, &control))
                    QToolTip::showText(QCursor::pos(), "Camera rejected setting. Check automatic controls.");
            };
            if (query.type == V4L2_CTRL_TYPE_MENU || query.type == V4L2_CTRL_TYPE_INTEGER_MENU) {
                auto box = new QComboBox;
                for (int i = query.minimum; i <= query.maximum && i < 256; ++i) {
                    v4l2_querymenu item{};
                    item.id = id;
                    item.index = i;
                    if (!ioctl(fd, VIDIOC_QUERYMENU, &item))
                        box->addItem(query.type == V4L2_CTRL_TYPE_MENU ?
                            QString::fromUtf8(reinterpret_cast<char*>(item.name)) : QString::number(qint64(item.value)), i);
                }
                box->setCurrentIndex(box->findData(current.value));
                QObject::connect(box, &QComboBox::activated, box, [box, writeValue](int i){
                    writeValue(box->itemData(i).toInt());
                });
                form->addRow(label, box);
            } else if (query.type == V4L2_CTRL_TYPE_BOOLEAN) {
                auto box = new QCheckBox;
                box->setChecked(current.value);
                QObject::connect(box, &QCheckBox::toggled, box, writeValue);
                form->addRow(label, box);
            } else if (query.type == V4L2_CTRL_TYPE_INTEGER) {
                auto spin = new QSpinBox;
                spin->setRange(query.minimum, query.maximum);
                spin->setSingleStep(qMax(1, int(query.step)));
                spin->setKeyboardTracking(false);
                spin->setValue(current.value);
                QObject::connect(spin, &QSpinBox::valueChanged, spin, writeValue);
                form->addRow(label, spin);
            }
        }
        if (!form->rowCount()) form->addRow(new QLabel("No hardware controls reported"));
    }
};
