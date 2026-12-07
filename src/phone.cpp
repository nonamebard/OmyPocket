#include "phone.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace {
QString trText(const char *source, int n = -1)
{
    return QCoreApplication::translate("OmyPocket", source, nullptr, n);
}
}

bool validPort(int port)
{
    return port >= 1 && port <= 65535;
}

bool migrateConfigDirectory(const QString &oldDir, const QString &newDir)
{
    if (oldDir.isEmpty() || newDir.isEmpty() || QFileInfo(oldDir).absoluteFilePath() == QFileInfo(newDir).absoluteFilePath())
        return false;
    const QFileInfo oldInfo(oldDir);
    if (!oldInfo.exists() || QFileInfo::exists(newDir))
        return false;
    const QString parent = QFileInfo(newDir).absolutePath();
    if (!QDir().mkpath(parent))
        return false;
    return QDir().rename(oldInfo.absoluteFilePath(), QFileInfo(newDir).absoluteFilePath());
}

QString phoneConfigPath()
{
    const QString home = QDir::homePath();
    const QString directory = home + QStringLiteral("/.config/omypocket");
    migrateConfigDirectory(home + QStringLiteral("/.config/pocket"), directory);
    return directory + QStringLiteral("/phone.json");
}

QString chooseRoute(const Phone &phone, const Reach &reach)
{
    // The cable needs no address and keeps working when the phone leaves the
    // Wi-Fi, so a ready phone wins over an open port on the network.
    if (reach.usb.state == QLatin1String("ready"))
        return QStringLiteral("usb");
    if (!phone.host.trimmed().isEmpty())
        return QStringLiteral("wifi");
    return QStringLiteral("none");
}

Block blockReason(const Phone &phone, const QString &route, const Reach &reach, const QString &resolvedKey)
{
    if (!validPort(phone.port))
        return Block::BadPort;
    const QString user = phone.user.trimmed();
    if (user.isEmpty())
        return Block::NoUser;
    if (user.contains(QRegularExpression(QStringLiteral("\\s"))))
        return Block::BadUser;
    if (!phone.identity.trimmed().isEmpty() && resolvedKey.isEmpty())
        return Block::MissingKey;

    if (route == QLatin1String("usb")) {
        if (reach.usb.state == QLatin1String("missing"))
            return Block::NoAdb;
        if (reach.usb.state == QLatin1String("unauthorized"))
            return Block::Unauthorized;
        if (reach.usb.state == QLatin1String("offline"))
            return Block::Offline;
        if (reach.usb.state != QLatin1String("ready"))
            return Block::NoPhone;
        return Block::None;
    }
    if (route == QLatin1String("wifi")) {
        const QString host = phone.host.trimmed();
        if (host.isEmpty())
            return Block::NoHost;
        if (host.contains(QRegularExpression(QStringLiteral("\\s"))))
            return Block::BadHost;
        return Block::None;
    }
    // Nothing is selected. Prefer the thing the person can fix on the phone
    // over a generic "unreachable" when the cable is plugged in but locked.
    if (reach.usb.state == QLatin1String("unauthorized"))
        return Block::Unauthorized;
    if (reach.usb.state == QLatin1String("offline"))
        return Block::Offline;
    return Block::Unreachable;
}

QStringList sshArguments(const Phone &phone, const QString &route, const QString &resolvedKey)
{
    QStringList args{QStringLiteral("-p"), QString::number(phone.port)};
    // Termux drops the connection after a handful of offered keys. Pinning one
    // identity keeps an agent full of keys from burning those attempts.
    if (!resolvedKey.isEmpty())
        args << QStringLiteral("-i") << resolvedKey << QStringLiteral("-o") << QStringLiteral("IdentitiesOnly=yes");
    args << QStringLiteral("-o") << QStringLiteral("ConnectTimeout=8")
         << QStringLiteral("-o") << QStringLiteral("StrictHostKeyChecking=accept-new");
    const QString host = route == QLatin1String("usb") ? QStringLiteral("127.0.0.1") : phone.host.trimmed();
    args << phone.user.trimmed() + QLatin1Char('@') + host;
    return args;
}

QStringList forwardArguments(const QString &serial, int port)
{
    const QString spec = QStringLiteral("tcp:") + QString::number(port);
    return {QStringLiteral("-s"), serial, QStringLiteral("forward"), spec, spec};
}

QString shellQuote(const QString &text)
{
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_./:@~+-]+$"));
    if (safe.match(text).hasMatch())
        return text;
    if (text.isEmpty())
        return QStringLiteral("''");
    QString quoted = text;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

QString quotedCommand(const QString &program, const QStringList &arguments)
{
    QStringList parts{shellQuote(program)};
    for (const auto &argument : arguments)
        parts << shellQuote(argument);
    return parts.join(QLatin1Char(' '));
}

QString displayPath(const QString &path)
{
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    const QString prefix = home + QLatin1Char('/');
    if (path.startsWith(prefix))
        return QStringLiteral("~/") + path.mid(prefix.size());
    return path;
}

UsbProbe parseAdbDevices(const QByteArray &output)
{
    UsbProbe probe;
    probe.state = QStringLiteral("none");
    const QString text = QString::fromUtf8(output);
    for (QString line : text.split(QLatin1Char('\n'))) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('*')) || line.startsWith(QLatin1String("List of")))
            continue;
        const QStringList fields = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (fields.size() < 2)
            continue;
        const QString state = fields.at(1);
        if (state == QLatin1String("device")) {
            if (probe.count == 0)
                probe.serial = fields.at(0);
            ++probe.count;
            probe.state = QStringLiteral("ready");
            continue;
        }
        if (probe.state == QLatin1String("ready"))
            continue;
        if (state == QLatin1String("unauthorized")) {
            probe.state = QStringLiteral("unauthorized");
            probe.serial = fields.at(0);
        } else if (state == QLatin1String("offline") && probe.state != QLatin1String("unauthorized")) {
            probe.state = QStringLiteral("offline");
            probe.serial = fields.at(0);
        }
    }
    return probe;
}

QString resolveIdentity(const Phone &phone, const QString &sshDirectory)
{
    const QString chosen = phone.identity.trimmed();
    if (!chosen.isEmpty())
        return QFileInfo::exists(chosen) ? QFileInfo(chosen).absoluteFilePath() : QString();
    for (const char *name : {"id_ed25519", "id_ecdsa", "id_rsa"}) {
        const QFileInfo file(sshDirectory + QLatin1Char('/') + QLatin1String(name));
        if (file.exists())
            return file.absoluteFilePath();
    }
    return {};
}

QString usbCaption(const UsbProbe &probe)
{
    if (probe.count > 1)
        return trText("%n phones on USB", probe.count);
    if (probe.state == QLatin1String("ready"))
        return probe.serial;
    if (probe.state == QLatin1String("missing"))
        return trText("adb is not installed");
    if (probe.state == QLatin1String("unauthorized"))
        return trText("Authorize this computer on the phone");
    if (probe.state == QLatin1String("offline"))
        return trText("The phone is offline");
    if (probe.state == QLatin1String("checking"))
        return trText("Checking…");
    return trText("No phone on USB");
}

QString wifiCaption(const QString &wifi)
{
    if (wifi == QLatin1String("open"))
        return trText("Ready");
    if (wifi == QLatin1String("closed"))
        return trText("Not answering");
    if (wifi == QLatin1String("checking"))
        return trText("Checking…");
    return trText("No address yet");
}

static QJsonObject phoneToJson(const Phone &phone)
{
    return {{QStringLiteral("user"), phone.user},
            {QStringLiteral("host"), phone.host},
            {QStringLiteral("port"), phone.port},
            {QStringLiteral("identity"), phone.identity}};
}

bool savePhone(const QString &path, const Phone &phone, QString *error)
{
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = info.absolutePath();
        return false;
    }
    // Write beside the target and rename, so a crash cannot leave a half file.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray body = QJsonDocument(phoneToJson(phone)).toJson(QJsonDocument::Indented);
    if (file.write(body) != body.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

Phone loadPhone(const QString &path)
{
    Phone phone;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return phone;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    phone.user = object.value(QStringLiteral("user")).toString();
    phone.host = object.value(QStringLiteral("host")).toString();
    phone.identity = object.value(QStringLiteral("identity")).toString();
    const int port = object.value(QStringLiteral("port")).toInt(8022);
    phone.port = validPort(port) ? port : 8022;
    return phone;
}
