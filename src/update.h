#pragma once
#include <QtNetwork>
#include <QtWidgets>

class Updater : public QObject {
    QNetworkAccessManager network;
    QTemporaryDir temp;
    QProcess installer;
    const QString repo = "Vinay-Singh-sns/Camera";
    QString package, base;
    QByteArray expected;

    void download(QString url, int limit, std::function<void(QByteArray)> next) {
        QNetworkRequest request{QUrl(url)};
        request.setTransferTimeout(60000);
        auto reply = network.get(request);
        connect(reply, &QNetworkReply::readyRead, this, [reply, limit] {
            if (reply->bytesAvailable() > limit) reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [=] {
            reply->deleteLater();
            if (reply->error() || reply->bytesAvailable() > limit) {
                finish("Download failed: " + reply->errorString());
                return;
            }
            next(reply->readAll());
        });
    }

    void install(QByteArray bytes) {
        if (QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() != expected) {
            finish("Checksum mismatch. Update stopped.");
            return;
        }
        QSaveFile file(temp.filePath(package));
        if (!temp.isValid() || !file.open(QIODevice::WriteOnly) ||
            file.write(bytes) != bytes.size() || !file.commit()) {
            finish("Could not save installer");
            return;
        }
        status("Installing update…");
        installer.start("/usr/bin/pkexec", {"/usr/bin/apt-get", "install", "-y", temp.filePath(package)});
    }

public:
    std::function<void(QString)> status, finish;
    std::function<void()> restart;
    Updater() {
        connect(&installer, &QProcess::finished, this, [this](int code, QProcess::ExitStatus state){
            if (code == 0 && state == QProcess::NormalExit) restart();
            else finish("Installation cancelled or failed");
        });
        connect(&installer, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error){
            if (error == QProcess::FailedToStart) finish("Could not start Ubuntu authorization");
        });
    }
    void check() {
        status("Checking for updates…");
        download("https://api.github.com/repos/" + repo + "/releases/latest", 2000000, [this](QByteArray json){
            QString tag = QJsonDocument::fromJson(json).object()["tag_name"].toString();
            if (!QRegularExpression(R"(^v[0-9]+\.[0-9]+\.[0-9]+$)").match(tag).hasMatch()) {
                finish("Invalid release version");
                return;
            }
            if (QVersionNumber::fromString(tag.mid(1)) <= QVersionNumber::fromString(APP_VERSION)) {
                finish("SNS Camera is up to date");
                return;
            }
            QString arch = QSysInfo::buildCpuArchitecture() == "arm64" ? "arm64" : "amd64";
            package = "sns-camera_" + tag.mid(1) + "_" + arch + ".deb";
            base = "https://github.com/" + repo + "/releases/download/" + tag + "/";
            status("Downloading " + tag + "…");
            download(base + "SHA256SUMS", 8192, [this](QByteArray data) {
                for (auto line : data.split('\n')) {
                    if (line.mid(64) == "  " + package.toUtf8()) {
                        expected = line.left(64);
                        download(base + package, 32000000, [this](QByteArray bytes){ install(bytes); });
                        return;
                    }
                }
                finish("Installer checksum unavailable");
            });
        });
    }
};
