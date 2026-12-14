#include "device.h"
#include "view.h"
#include "controls.h"
#include <atomic>
#include "update.h"
#include <QtConcurrent>
#include <gst/app/gstappsink.h>
#include <gst/video/video.h>

class Camera : public View {
    Device device;
    QSettings prefs;
    Updater updater;
    GstElement *pipeline = nullptr, *sink = nullptr;
    GstBus *bus = nullptr;
    QTimer refresh, delay, burst, rebuild;
    QElapsedTimer elapsed, frameClock;
    int frames = 0, remaining = 0, seconds = 0;
    bool recording = false, stopping = false, closing = false, updating = false;
    bool test;
    QString photos, videos, recordingPath;
    std::atomic<int> encoded{0};
    QElapsedTimer rateClock;
    QString videoRate;
    QImage pendingThumb;
    QWidget header{this}, dock{this}, drawer{this};
    QTabWidget tabs;
    QLabel message, meter;
    Shutter shutter;
    Gallery gallery;
    ModeButton photo{false}, video{true};
    QPushButton updateButton{"Update"};
    QComboBox cameras, modes, rotation, photoType, videoType, speed, gridBox;
    QCheckBox mic, flip, mirror, stamp;
    QSpinBox timer, count, interval, quality, bitrate, limit;
    QSlider brightness, contrast, saturation, hue, zoom, opacity;
    QFormLayout *hardware;
    QFutureWatcher<bool> writer;
    QString lastPhoto;

    void resizeEvent(QResizeEvent*) override {
        header.setGeometry(14, 12, width()-28, 54);
        dock.setGeometry(width()-85,90,54,100);
        shutter.move(width()-102,height()-112);
        gallery.move(width()-88,height()-196);
        meter.setGeometry(16,height()-60,182,44);
        drawer.setGeometry(width()-510, 76, 396, height()-170);
    }
    QFormLayout *page(QString title) {
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        auto body = new QWidget;
        auto form = new QFormLayout(body);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setVerticalSpacing(12);
        scroll->setWidget(body);
        tabs.addTab(scroll, title);
        return form;
    }
    void configure(QFormLayout *form, QString name, QWidget &widget, int lo=0, int hi=1, int value=0) {
        form->addRow(name, &widget);
        int initial = prefs.value(name, value).toInt();
        auto save = [this,name](int v){ prefs.setValue(name,v); };
        if (auto slider = qobject_cast<QSlider*>(&widget)) {
            slider->setOrientation(Qt::Horizontal);
            slider->setRange(lo,hi);
            slider->setValue(initial);
            connect(slider,&QSlider::valueChanged,this,save);
        } else if (auto spin = qobject_cast<QSpinBox*>(&widget)) {
            spin->setRange(lo,hi);
            spin->setValue(initial);
            connect(spin,&QSpinBox::valueChanged,this,save);
        } else if (auto box = qobject_cast<QComboBox*>(&widget)) {
            box->setCurrentIndex(qBound(0,initial,int(box->count())-1));
            connect(box,&QComboBox::currentIndexChanged,this,save);
        } else if (auto check = qobject_cast<QCheckBox*>(&widget)) {
            check->setChecked(initial);
            connect(check,&QCheckBox::toggled,this,save);
        }
    }
    void layoutControls() {
        auto top = new QHBoxLayout(&header);
        auto bottom = new QVBoxLayout(&dock);
        auto button = [this](QBoxLayout *row, QString text, auto action){
            auto b = new QPushButton(text);
            row->addWidget(b);
            connect(b,&QPushButton::clicked,this,action);
        };
        top->setContentsMargins(18,6,10,6);
        top->addWidget(new QLabel("<b>SNS Camera</b>  " APP_VERSION));
        top->addWidget(&message,1);
        message.setAlignment(Qt::AlignCenter);
        message.setMinimumWidth(1);
        top->addWidget(&updateButton);
        button(top,"Fullscreen",[this]{ toggleFull(); });
        button(top,"Settings",[this]{ drawer.setVisible(!drawer.isVisible()); update(); });
        bottom->setSpacing(0);
        bottom->setContentsMargins(0,0,0,0);
        bottom->addWidget(&photo);
        bottom->addWidget(&video);
        photo.setChecked(true);
        shutter.setParent(this);
        gallery.setParent(this);
        meter.setParent(this);
        meter.setAlignment(Qt::AlignCenter);
        meter.setStyleSheet("background:rgba(12,15,20,155);border-radius:16px;font-weight:bold");
        auto side = new QVBoxLayout(&drawer);
        side->addWidget(&tabs);
        auto source = page("Camera");
        source->addRow("Device",&cameras);
        source->addRow("Mode",&modes);
        auto scan = new QPushButton("Refresh cameras");
        source->addRow(scan);
        connect(scan,&QPushButton::clicked,this,[this]{ discover(); });
        rotation.addItems({"0°","90°","180°","270°"});
        gridBox.addItems({"Off","Thirds","4 × 4","Square halves"});
        configure(source,"Rotation",rotation);
        configure(source,"Mirror preview",mirror,0,1,1);
        configure(source,"Flip output",flip);
        configure(source,"Grid",gridBox);
        configure(source,"Glass opacity",opacity,90,240,155);
        configure(source,"Zoom",zoom,100,400,100);
        auto color = page("Color");
        configure(color,"Brightness",brightness,-100,100);
        configure(color,"Contrast",contrast,0,200,100);
        configure(color,"Saturation",saturation,0,200,100);
        configure(color,"Hue",hue,-100,100);
        auto reset = new QPushButton("Reset color and zoom");
        color->addRow(reset);
        connect(reset,&QPushButton::clicked,this,[this]{
            brightness.setValue(0); contrast.setValue(100);
            hue.setValue(0); saturation.setValue(100); zoom.setValue(100);
        });
        auto capture = page("Capture");
        photoType.addItems({"PNG","JPEG"});
        videoType.addItems({"MP4","MKV"});
        speed.addItems({"ultrafast","veryfast","fast","medium"});
        configure(capture,"Photo format",photoType);
        configure(capture,"JPEG quality",quality,1,100,96);
        configure(capture,"Photo timestamp",stamp);
        configure(capture,"Timer (s)",timer,0,60);
        configure(capture,"Burst shots",count,1,100,1);
        configure(capture,"Interval (ms)",interval,150,60000,500);
        configure(capture,"Video format",videoType);
        configure(capture,"Microphone",mic);
        configure(capture,"H.264 preset",speed,0,3,1);
        configure(capture,"Video bitrate (kbps)",bitrate,0,150000,0);
        bitrate.setSpecialValueText("High quality · CRF 16");
        bitrate.setSingleStep(500);
        configure(capture,"Stop after (s, 0 off)",limit,0,86400);
        QString root = prefs.value("folder",QDir::homePath()+"/SNS Captures").toString();
        photos = prefs.value("photos",QDir(root).filePath("Photos")).toString();
        videos = prefs.value("videos",QDir(root).filePath("Videos")).toString();
        for (bool movie : {false,true}) {
            auto location = new QPushButton(movie ? videos : photos);
            location->setToolTip(location->text());
            location->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            capture->addRow(movie ? "Video folder" : "Photo folder",location);
            connect(location,&QPushButton::clicked,this,[this,location,movie]{
                QString &folder = movie ? videos : photos;
                auto dir = QFileDialog::getExistingDirectory(this,"Save captures",folder);
                if (dir.isEmpty()) return;
                folder = dir;
                prefs.setValue(movie?"videos":"photos",dir);
                location->setText(dir);
                location->setToolTip(dir);
                (movie ? gallery.movie : gallery.still) = {};
                gallery.update();
            });
        }
        hardware = page("Device");
        panels = {&header,&dock,&drawer};
        drawer.hide();
        connect(&tabs,&QTabWidget::currentChanged,this,[this](int i){
            if (i == 3) device.controls(hardware);
        });
    }

    void discover() {
        shutdown();
        QSignalBlocker block(cameras);
        cameras.clear();
        if (test) cameras.addItem("Test","test");
        else for (auto name : QDir("/dev").entryList({"video[0-9]*"},QDir::System)) {
            QString path = "/dev/"+name;
            device.select(path);
            if (!device.modes.isEmpty()) cameras.addItem(path,path);
        }
        cameras.setCurrentIndex(qMax(0,cameras.findData(prefs.value("camera"))));
        selectCamera();
    }
    void selectCamera() {
        shutdown();
        QSignalBlocker block(modes);
        modes.clear();
        device.select(cameras.currentData().toString());
        if (test) device.modes = {{640,480,30,1,false}};
        device.controls(hardware);
        for (auto m : device.modes) modes.addItem(m.label());
        if (!modes.count()) {
            message.setText("No compatible camera. Open Settings to refresh.");
            return;
        }
        prefs.setValue("camera",device.path);
        modes.setCurrentIndex(qMax(0,modes.findText(prefs.value("mode/"+device.path).toString())));
        start(false);
    }

    void shutdown() {
        rebuild.stop();
        if (pipeline) gst_element_set_state(pipeline,GST_STATE_NULL);
        if (sink) gst_object_unref(sink);
        if (bus) gst_object_unref(bus);
        if (pipeline) gst_object_unref(pipeline);
        pipeline = sink = nullptr;
        bus = nullptr;
        image = {};
        recording = stopping = false;
        cancelPhotos();
        tabs.setEnabled(true);
        meter.clear();
        update();
    }
    void adjust() {
        shade = opacity.value();
        mirrored = mirror.isChecked();
        grid = QList<int>{0,3,4,2}.at(gridBox.currentIndex());
        if (!pipeline) return;
        auto balance = gst_bin_get_by_name(GST_BIN(pipeline),"color");
        g_object_set(balance,"brightness",brightness.value()/100.0,"contrast",contrast.value()/100.0,
                     "saturation",saturation.value()/100.0,"hue",hue.value()/100.0,nullptr);
        gst_object_unref(balance);
    }
    void start(bool record) {
        shutdown();
        if (modes.currentIndex()<0) return;
        Mode m = device.modes.at(modes.currentIndex());
        prefs.setValue("mode/"+device.path,m.label());
        QString spec = test ? "videotestsrc is-live=true" : "v4l2src device="+device.path;
        spec += m.jpeg ? " ! image/jpeg" : " ! video/x-raw,format=YUY2";
        spec += QString(",width=%1,height=%2,framerate=%3/%4").arg(m.width).arg(m.height).arg(m.rate).arg(m.divisor);
        if (m.jpeg) spec += " ! jpegdec";
        if (zoom.value()>100) {
            int x = (m.width-m.width*100/zoom.value())/4*2;
            int y = (m.height-m.height*100/zoom.value())/4*2;
            spec += QString(" ! videocrop left=%1 right=%1 top=%2 bottom=%2 ! videoscale ! video/x-raw,width=%3,height=%4")
                .arg(x).arg(y).arg(m.width).arg(m.height);
        }
        if (rotation.currentIndex()) spec += " ! videoflip method=" +
            QStringList{"none","clockwise","rotate-180","counterclockwise"}.at(rotation.currentIndex());
        if (flip.isChecked()) spec += " ! videoflip method=horizontal-flip";
        spec += " ! videoconvert ! videobalance name=color ! tee name=t "
                "t. ! queue leaky=downstream max-size-buffers=1 ! videoconvert ! video/x-raw,format=BGRA "
                "! appsink name=preview max-buffers=1 drop=true sync=false wait-on-eos=false ";
        if (record) {
            bool mp4 = videoType.currentIndex()==0;
            recordingPath = pathFor(videos,mp4 ? "mp4" : "mkv");
            QString rate = bitrate.value() ? QString("bitrate=%1").arg(bitrate.value()) :
                                             QString("pass=qual quantizer=16");
            spec += QString("t. ! queue ! videoconvert ! video/x-raw,format=I420 ! x264enc tune=zerolatency "
                            "speed-preset=%1 %2 ! h264parse name=frames ! video/x-h264,alignment=au ! %3 name=mux ! filesink name=output ")
                .arg(speed.currentText()).arg(rate).arg(mp4?"mp4mux":"matroskamux");
            if (mic.isChecked()) {
                spec += test ? "audiotestsrc is-live=true" : "pulsesrc";
                spec += " ! queue ! audioconvert ! audioresample ! ";
                spec += mp4 ? "avenc_aac ! aacparse" : "opusenc";
                spec += " ! queue ! mux. ";
            }
        }
        GError *error = nullptr;
        pipeline = gst_parse_launch(spec.toUtf8(),&error);
        if (error || !pipeline) {
            message.setText(error ? error->message : "Stream failed");
            qWarning() << message.text();
            g_clear_error(&error);
            shutdown();
            return;
        }
        if (record) {
            encoded = 0;
            videoRate = "— FPS";
            auto parser = gst_bin_get_by_name(GST_BIN(pipeline),"frames");
            auto pad = gst_element_get_static_pad(parser,"src");
            gst_pad_add_probe(pad,GST_PAD_PROBE_TYPE_BUFFER,
                [](GstPad*,GstPadProbeInfo*,gpointer data){
                    static_cast<Camera*>(data)->encoded.fetch_add(1,std::memory_order_relaxed);
                    return GST_PAD_PROBE_OK;
                },this,nullptr);
            gst_object_unref(pad);
            gst_object_unref(parser);
            auto file = gst_bin_get_by_name(GST_BIN(pipeline),"output");
            g_object_set(file,"location",QFile::encodeName(recordingPath).constData(),nullptr);
            gst_object_unref(file);
        }
        sink = gst_bin_get_by_name(GST_BIN(pipeline),"preview");
        bus = gst_element_get_bus(pipeline);
        adjust();
        if (gst_element_set_state(pipeline,GST_STATE_PLAYING)==GST_STATE_CHANGE_FAILURE) {
            shutdown();
            message.setText("Camera unavailable. Try another mode.");
            return;
        }
        recording = record;
        tabs.setEnabled(!record);
        syncButtons();
        rateClock.start();
        message.setText(record ? "● Recording" : modes.currentText());
        frames = 0;
        frameClock.start();
        elapsed.start();
    }

    QString pathFor(const QString &folder,QString extension) {
        QDir().mkpath(folder);
        return QDir(folder).filePath(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz")+"."+extension);
    }
    void stopVideo() {
        if (!recording || stopping) return;
        stopping = true;
        message.setText("Finishing video…");
        gst_element_send_event(pipeline,gst_event_new_eos());
    }
    void poll() {
        if (!pipeline) return;
        auto msg = gst_bus_pop_filtered(bus,GstMessageType(GST_MESSAGE_ERROR|GST_MESSAGE_EOS));
        if (msg) {
            bool success = msg->type == GST_MESSAGE_EOS && recording;
            QString result = success ? "Saved "+QFileInfo(recordingPath).fileName() : "Stream stopped";
            if (msg->type == GST_MESSAGE_ERROR) {
                GError *error = nullptr;
                gst_message_parse_error(msg,&error,nullptr);
                result = QString::fromUtf8(error->message);
                qWarning() << result;
                g_error_free(error);
            }
            gst_message_unref(msg);
            if (success && !image.isNull()) gallery.movie = thumbnail();
            bool retry = recording;
            shutdown();
            if (closing) { close(); return; }
            if (retry) start(false);
            message.setText(result);
            message.setToolTip(result);
            return;
        }
        if (recording && !stopping) {
            if (rateClock.elapsed()>=1000) {
                videoRate = QString::number(qRound(encoded.exchange(0)*1000./rateClock.elapsed()))+" FPS";
                rateClock.restart();
            }
            meter.setText(QTime(0,0).addSecs(elapsed.elapsed()/1000).toString("hh:mm:ss")+"   "+videoRate);
            if (limit.value() && elapsed.elapsed()>=limit.value()*1000LL) stopVideo();
        }
        auto sample = gst_app_sink_try_pull_sample(GST_APP_SINK(sink),0);
        if (!sample) return;
        GstVideoInfo info;
        GstVideoFrame frame;
        if (gst_video_info_from_caps(&info,gst_sample_get_caps(sample)) &&
            gst_video_frame_map(&frame,&info,gst_sample_get_buffer(sample),GST_MAP_READ)) {
            image = QImage(static_cast<uchar*>(GST_VIDEO_FRAME_PLANE_DATA(&frame,0)),
                info.width,info.height,GST_VIDEO_FRAME_PLANE_STRIDE(&frame,0),QImage::Format_RGB32).copy();
            gst_video_frame_unmap(&frame);
            ++frames;
            if (frameClock.elapsed()>=1000) {
                if (!recording) meter.setText(QString::number(qRound(frames*1000./frameClock.elapsed()))+" fps");
                frames = 0;
                frameClock.restart();
            }
            update();
        }
        gst_sample_unref(sample);
    }
    void shoot() {
        if (remaining<=0 || writer.isRunning()) return;
        if (image.isNull()) { cancelPhotos(); return; }
        lastPhoto = pathFor(photos,photoType.currentIndex()?"jpg":"png");
        pendingThumb = thumbnail();
        auto file = lastPhoto;
        auto mark = stamp.isChecked();
        int level = photoType.currentIndex()?quality.value():-1;
        writer.setFuture(QtConcurrent::run([pic=image,file,mark,level]() mutable {
            if (mark) {
                QPainter p(&pic);
                p.setFont(QFont("Sans",qMax(12,pic.width()/60)));
                p.setPen(Qt::white);
                p.drawText(pic.rect().adjusted(12,12,-12,-12),Qt::AlignRight|Qt::AlignBottom,
                           QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss"));
            }
            QSaveFile out(file);
            return out.open(QIODevice::WriteOnly) && pic.save(&out,file.endsWith("jpg")?"JPEG":"PNG",level) && out.commit();
        }));
        if (--remaining==0) cancelPhotos();
        else burst.start(interval.value());
    }
    void cancelPhotos() {
        remaining = 0;
        delay.stop();
        burst.stop();
        countdown.clear();
        syncButtons();
        update();
    }
    QImage thumbnail() const {
        return image.scaled(60,60,Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation);
    }
    void syncButtons() {
        bool active = recording || remaining || delay.isActive();
        video.setEnabled(!active);
        photo.setEnabled(!active);
        tabs.setEnabled(!active);
        shutter.video = gallery.video = video.isChecked();
        shutter.active = active;
        shutter.setAccessibleName(recording ? "Stop video" : active ? "Cancel timer or burst" :
                                   shutter.video ? "Start video" : "Take photo");
        shutter.setToolTip(shutter.accessibleName());
        gallery.setToolTip(gallery.video ? videos : photos);
        gallery.setAccessibleName(gallery.video ? "Open videos" : "Open photos");
        gallery.update();
        shutter.update();
    }
    void fire() {
        delay.stop();
        countdown.clear();
        if (image.isNull()) { cancelPhotos(); return; }
        if (video.isChecked()) start(true);
        else shoot();
    }
    void capture() {
        if (updating || stopping) return;
        if (recording) { stopVideo(); return; }
        if (remaining || delay.isActive()) { cancelPhotos(); return; }
        if (image.isNull() || writer.isRunning()) return;
        if (rebuild.isActive()) return;
        remaining = video.isChecked() ? 0 : count.value();
        seconds = timer.value();
        if (seconds) {
            countdown = QString::number(seconds);
            delay.start(1000);
        }
        syncButtons();
        if (!seconds) fire();
    }
    void toggleFull() { isFullScreen()?showNormal():showFullScreen(); }
    void closeEvent(QCloseEvent *event) override {
        if (updating) { event->ignore(); return; }
        if (recording) {
            closing = true;
            stopVideo();
            event->ignore();
            return;
        }
        shutdown();
        writer.waitForFinished();
        event->accept();
    }
public:
    explicit Camera(bool simulate) : test(simulate) {
        setWindowTitle("SNS Camera");
        setMinimumSize(640,480);
        resize(1100,720);
        setStyleSheet(R"(
            QWidget {color:#f4f6fa; font:14px 'Ubuntu','Sans Serif';}
            QScrollArea,QScrollArea QWidget,QTabWidget::pane {background:transparent;border:0;}
            QPushButton,QComboBox,QSpinBox,QTabBar::tab,QScrollArea QComboBox,QScrollArea QSpinBox,QScrollArea QPushButton {
                background:rgba(240,245,255,32);border:1px solid rgba(255,255,255,35);
                border-radius:10px;padding:8px;}
            QComboBox QAbstractItemView {background:#222933;selection-background-color:#40628a;}
            QPushButton:hover,QTabBar::tab:selected {background:rgba(200,227,255,80);}
            QSlider::groove:horizontal {height:5px;background:#687381;border-radius:2px;}
            QSlider::handle:horizontal {width:16px;margin:-6px 0;background:#e2f3ff;border-radius:8px;}
        )");
        layoutControls();
        connect(&cameras,&QComboBox::activated,this,[this]{ selectCamera(); });
        connect(&modes,&QComboBox::activated,this,[this]{ start(false); });
        connect(&video,&QAbstractButton::toggled,this,[this]{ syncButtons(); });
        connect(&photo,&QAbstractButton::toggled,this,[this]{ syncButtons(); });
        connect(&shutter,&QAbstractButton::clicked,this,&Camera::capture);
        connect(&gallery,&QAbstractButton::clicked,this,[this]{
            auto folder = video.isChecked() ? videos : photos;
            if (!QDir().mkpath(folder) || !QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
                message.setText("Cannot open folder");
        });
        syncButtons();
        for (auto slider : {&brightness,&contrast,&saturation,&hue,&opacity})
            connect(slider,&QSlider::valueChanged,this,&Camera::adjust);
        connect(&gridBox,&QComboBox::currentIndexChanged,this,&Camera::adjust);
        connect(&mirror,&QCheckBox::toggled,this,&Camera::adjust);
        rebuild.setSingleShot(true);
        connect(&zoom,&QSlider::valueChanged,this,[this]{ rebuild.start(250); });
        connect(&rebuild,&QTimer::timeout,this,[this]{ start(false); });
        connect(&rotation,&QComboBox::activated,this,[this]{ start(false); });
        connect(&flip,&QCheckBox::toggled,this,[this]{ start(false); });
        delay.setTimerType(Qt::PreciseTimer);
        connect(&delay,&QTimer::timeout,this,[this]{
            if (--seconds>0) countdown = QString::number(seconds);
            else fire();
        });
        connect(&burst,&QTimer::timeout,this,&Camera::shoot);
        connect(&writer,&QFutureWatcher<bool>::finished,this,[this]{
            if (!writer.result()) { cancelPhotos(); message.setText("Photo save failed"); }
            else {
                gallery.still = pendingThumb;
                gallery.update();
                message.setText("Saved "+QFileInfo(lastPhoto).fileName());
            }
        });
        updater.status = [this](QString text){ message.setText(text); };
        updater.finish = [this](QString text){
            updating = false;
            updateButton.setEnabled(true);
            message.setText(text);
        };
        updater.restart = [this]{
            prefs.sync();
            shutdown();
            updating = false;
            if (QProcess::startDetached("/usr/bin/sns-camera",QStringList{})) close();
            else { start(false); updater.finish("Restart SNS Camera manually"); }
        };
        connect(&updateButton,&QPushButton::clicked,this,[this]{
            if (recording || remaining || delay.isActive() || writer.isRunning()) {
                message.setText("Finish capturing before updating");
                return;
            }
            updating = true;
            updateButton.setEnabled(false);
            updater.check();
        });
        new QShortcut(QKeySequence("F11"),this,[this]{ toggleFull(); });
        new QShortcut(QKeySequence("Space"),this,[this]{ capture(); });
        new QShortcut(QKeySequence("Ctrl+R"),this,[this]{
            if (!remaining && !delay.isActive()) { video.setChecked(true); capture(); }
        });
        new QShortcut(QKeySequence("Escape"),this,[this]{ drawer.hide(); showNormal(); });
        connect(&refresh,&QTimer::timeout,this,&Camera::poll);
        refresh.start(10);
        discover();
    }
    ~Camera() override { shutdown(); }
    void smoke() {
        QString root = QDir::tempPath()+"/sns-test-"+QString::number(QCoreApplication::applicationPid());
        photos = root+"/Photos";
        videos = root+"/Videos";
        drawer.show();
        mic.setChecked(true);
        bool defaults = mirrored && videoType.currentText()=="MP4" && !bitrate.value();
        auto sequence = new QTimer(this);
        QTimer::singleShot(60000,this,[this]{
            qWarning() << "Capture timeout" << message.text() << videoRate << recording << remaining;
            QCoreApplication::exit(1);
        });
        connect(sequence,&QTimer::timeout,this,[this,defaults,stage=0]() mutable {
            if (image.isNull() || rebuild.isActive() || delay.isActive() ||
                remaining || writer.isRunning() || stopping) return;
            switch (stage) {
            case 0:
                shutter.click();
                break;
            case 1:
                if (gallery.still.isNull()) return;
                video.click();
                timer.setValue(1);
                shutter.click();
                break;
            case 2:
            case 6:
                if (!recording || elapsed.elapsed()<2000 || videoRate=="— FPS" || videoRate=="0 FPS") return;
                shutter.click();
                break;
            case 3:
                photo.click();
                videoType.setCurrentIndex(1);
                photoType.setCurrentIndex(1);
                rotation.setCurrentIndex(1);
                zoom.setValue(120);
                break;
            case 4:
                shutter.click();
                break;
            case 5:
                timer.setValue(0);
                video.click();
                shutter.click();
                break;
            case 7:
                break;
            }
            if (stage++ < 7) return;
            qInfo() << photos << videos << message.text() << videoRate;
            bool ok = defaults && !recording && !image.isNull() &&
                      !gallery.still.isNull() && !gallery.movie.isNull();
            for (QString ext : {"png","jpg","mkv","mp4"}) {
                bool movie = ext=="mkv" || ext=="mp4";
                auto list = QDir(movie?videos:photos).entryInfoList({"*."+ext});
                if (list.size()!=1 || list.first().size()<200) ok=false;
            }
            QCoreApplication::exit(ok?0:1);
        });
        sequence->start(100);
    }
};

int main(int argc,char **argv) {
    gst_init(&argc,&argv);
    QApplication app(argc,argv);
    app.setOrganizationName("SNS");
    app.setApplicationName("Camera");
    bool test = app.arguments().contains("--smoke-test");
    if (test) app.setApplicationName("CameraTest-"+QString::number(app.applicationPid()));
    Camera camera(test);
    camera.show();
    if (test) camera.smoke();
    return app.exec();
}
