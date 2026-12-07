#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

// The one phone OmyPocket knows. Empty user and host mean "not set yet".
struct Phone {
    QString user;
    QString host;
    QString identity;
    int port = 8022;

    bool operator==(const Phone &other) const
    {
        return user == other.user && host == other.host && identity == other.identity && port == other.port;
    }
};

// usb.state is one of: checking, missing, none, unauthorized, offline, ready.
// wifi is one of: checking, empty, closed, open.
struct UsbProbe {
    QString state;
    QString serial;
    int count = 0;
};

struct Reach {
    UsbProbe usb;
    QString wifi;
};

// Why Space cannot connect. None means the route is worth trying.
enum class Block {
    None,
    NoUser,
    BadUser,
    NoHost,
    BadHost,
    BadPort,
    NoAdb,
    NoPhone,
    Unauthorized,
    Offline,
    Unreachable,
    MissingKey,
    NoSsh,
    NoTerminal,
    Forward,
    Save
};

QString chooseRoute(const Phone &phone, const Reach &reach);
Block blockReason(const Phone &phone, const QString &route, const Reach &reach, const QString &resolvedKey);

QStringList sshArguments(const Phone &phone, const QString &route, const QString &resolvedKey);
QStringList forwardArguments(const QString &serial, int port);
QString shellQuote(const QString &text);
QString quotedCommand(const QString &program, const QStringList &arguments);
QString displayPath(const QString &path);

// `adb devices` output, including the daemon's banner lines. An empty report
// is "none": adb ran and no phone is attached. "missing" is decided by the
// caller when the adb binary itself is absent.
UsbProbe parseAdbDevices(const QByteArray &output);

// The key field when it points at a real file, otherwise the first default
// key in sshDirectory. Empty when the chosen file is missing, or when no
// default key exists.
QString resolveIdentity(const Phone &phone, const QString &sshDirectory);

QString usbCaption(const UsbProbe &probe);
QString wifiCaption(const QString &wifi);

bool savePhone(const QString &path, const Phone &phone, QString *error);
Phone loadPhone(const QString &path);
bool validPort(int port);

// Moves oldDir onto newDir when oldDir exists and newDir does not.
// Leaves both alone when the new directory is already there.
bool migrateConfigDirectory(const QString &oldDir, const QString &newDir);

// ~/.config/omypocket/phone.json, after a one-time move from ~/.config/pocket.
QString phoneConfigPath();
