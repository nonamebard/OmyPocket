#include "cli.h"

#include "phone.h"
#include "rdp.h"
#include "system.h"
#include "vnc.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>

#include <cstdio>
#include <unistd.h>

namespace {
QString text(const char *source, int n = -1)
{
    return QCoreApplication::translate("OmyPocket", source, nullptr, n);
}

QString configPath()
{
    return phoneConfigPath();
}

void printOut(const QString &line)
{
    QTextStream(stdout) << line << Qt::endl;
}

void printErr(const QString &line)
{
    QTextStream(stderr) << line << Qt::endl;
}

int fail(const QString &message, bool json, const QJsonObject &extra = {})
{
    if (json) {
        QJsonObject object{{QStringLiteral("ok"), false}, {QStringLiteral("error"), message}};
        for (auto it = extra.begin(); it != extra.end(); ++it)
            object.insert(it.key(), it.value());
        QTextStream(stdout) << QJsonDocument(object).toJson(QJsonDocument::Compact) << Qt::endl;
    }
    printErr(message);
    return 1;
}

QString blockText(Block block, const QString &detail = {})
{
    switch (block) {
    case Block::None:
        return {};
    case Block::NoUser:
        return text("Set the Termux user. In Termux, whoami prints it.");
    case Block::BadUser:
        return text("The user cannot contain spaces.");
    case Block::NoHost:
        return text("Set the phone's address for Wi-Fi.");
    case Block::BadHost:
        return text("The address cannot contain spaces.");
    case Block::BadPort:
        return text("The port must be from 1 to 65535.");
    case Block::NoAdb:
        return text("adb is not installed");
    case Block::NoPhone:
        return text("No phone on USB");
    case Block::Unauthorized:
        return text("Authorize this computer on the phone");
    case Block::Offline:
        return text("The phone is offline");
    case Block::Unreachable:
        return text("Nothing is reachable.");
    case Block::MissingKey:
        return text("That key file is missing.");
    case Block::NoSsh:
        return text("ssh is not installed.");
    case Block::NoTerminal:
        return text("Could not open a terminal.");
    case Block::Forward:
        return detail.isEmpty() ? text("Could not forward the Termux port.")
                                : text("Could not forward the Termux port: %1").arg(detail);
    case Block::Save:
        return text("Could not save the phone: %1").arg(detail);
    }
    return {};
}

Reach probe(const Phone &phone, QString *error)
{
    Reach reach;
    reach.usb = readAdbDevices(error);
    const QString host = phone.host.trimmed();
    if (host.isEmpty() || !validPort(phone.port))
        reach.wifi = QStringLiteral("empty");
    else
        reach.wifi = tcpOpen(host, phone.port, 800) ? QStringLiteral("open") : QStringLiteral("closed");
    return reach;
}

QJsonArray commandArray(const QStringList &sshArgs)
{
    QJsonArray array{QStringLiteral("ssh")};
    for (const auto &argument : sshArgs)
        array << argument;
    return array;
}

struct Session {
    Phone phone;
    Reach reach;
    QString key;
    QString route;
    Block block = Block::None;
    QStringList sshArgs;
};

Session prepare(const QString &forced)
{
    Session session;
    session.phone = loadPhone(configPath());
    QString error;
    session.reach = probe(session.phone, &error);
    session.key = resolveIdentity(session.phone, QDir::homePath() + QStringLiteral("/.ssh"));
    session.route = forced.isEmpty() ? chooseRoute(session.phone, session.reach) : forced;
    session.block = blockReason(session.phone, session.route, session.reach, session.key);
    if (session.block == Block::None)
        session.sshArgs = sshArguments(session.phone, session.route, session.key);
    return session;
}

QJsonObject statusObject(const Session &session)
{
    return {{QStringLiteral("ok"), session.block == Block::None},
            {QStringLiteral("user"), session.phone.user},
            {QStringLiteral("host"), session.phone.host},
            {QStringLiteral("port"), session.phone.port},
            {QStringLiteral("usb"), session.reach.usb.state},
            {QStringLiteral("serial"), session.reach.usb.serial},
            {QStringLiteral("phones"), session.reach.usb.count},
            {QStringLiteral("wifi"), session.reach.wifi},
            {QStringLiteral("route"), session.route},
            {QStringLiteral("command"), session.sshArgs.isEmpty() ? QJsonValue() : QJsonValue(commandArray(session.sshArgs))},
            {QStringLiteral("error"), session.block == Block::None ? QJsonValue() : QJsonValue(blockText(session.block))}};
}

int status(const QStringList &arguments)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(text("SSH into your Android phone"));
    parser.addHelpOption();
    parser.addOption({QStringLiteral("json"), text("Print the result as JSON")});
    parser.process(arguments);
    const bool json = parser.isSet(QStringLiteral("json"));
    const Session session = prepare(QString());
    if (json) {
        QTextStream(stdout) << QJsonDocument(statusObject(session)).toJson(QJsonDocument::Compact) << Qt::endl;
        if (session.block != Block::None)
            printErr(blockText(session.block));
        return session.block == Block::None ? 0 : 1;
    }
    printOut(text("USB") + QLatin1Char('\t') + usbCaption(session.reach.usb));
    printOut(text("Wi-Fi") + QLatin1Char('\t') + wifiCaption(session.reach.wifi));
    printOut(text("Connect") + QLatin1Char('\t') + (session.route.isEmpty() ? QStringLiteral("none") : session.route));
    if (!session.sshArgs.isEmpty())
        printOut(quotedCommand(QStringLiteral("ssh"), session.sshArgs));
    if (session.block != Block::None) {
        printErr(blockText(session.block));
        return 1;
    }
    return 0;
}

int connectPhone(const QStringList &arguments)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(text("SSH into your Android phone"));
    parser.addHelpOption();
    parser.addOption({QStringLiteral("json"), text("Print the result as JSON")});
    parser.addOption({QStringLiteral("print"), text("Print the ssh command instead of running it")});
    parser.addOption({QStringLiteral("usb"), text("Connect over USB")});
    parser.addOption({QStringLiteral("wifi"), text("Connect over Wi-Fi")});
    parser.process(arguments);
    const bool json = parser.isSet(QStringLiteral("json"));
    if (parser.isSet(QStringLiteral("usb")) && parser.isSet(QStringLiteral("wifi")))
        return fail(text("Pick USB or Wi-Fi, not both."), json);

    const QString forced = parser.isSet(QStringLiteral("usb"))    ? QStringLiteral("usb")
                           : parser.isSet(QStringLiteral("wifi")) ? QStringLiteral("wifi")
                                                                  : QString();
    const Session session = prepare(forced);
    if (session.block != Block::None)
        return fail(blockText(session.block), json, statusObject(session));

    bool forwarded = false;
    if (session.route == QLatin1String("usb")) {
        const QString adb = findAdb();
        QString detail;
        if (adb.isEmpty() || !runForward(adb, session.reach.usb.serial, session.phone.port, &detail))
            return fail(blockText(Block::Forward, detail), json);
        forwarded = true;
    }

    const QString line = quotedCommand(QStringLiteral("ssh"), session.sshArgs);
    if (parser.isSet(QStringLiteral("print"))) {
        if (json) {
            QJsonObject object = statusObject(session);
            object.insert(QStringLiteral("ok"), true);
            object.insert(QStringLiteral("forwarded"), forwarded);
            object.insert(QStringLiteral("error"), QJsonValue());
            QTextStream(stdout) << QJsonDocument(object).toJson(QJsonDocument::Compact) << Qt::endl;
        } else {
            printOut(line);
        }
        return 0;
    }

    // In a terminal, replace this process with ssh. From a launcher there is
    // no terminal, so open one and keep it up if the login fails.
    if (isatty(STDIN_FILENO)) {
        const QString ssh = findSsh();
        if (ssh.isEmpty())
            return fail(blockText(Block::NoSsh), json);
        QVector<QByteArray> owned;
        owned.append(QFileInfo(ssh).fileName().toLocal8Bit());
        for (const auto &argument : session.sshArgs)
            owned.append(argument.toLocal8Bit());
        QVector<char *> argv;
        argv.reserve(owned.size() + 1);
        for (auto &item : owned)
            argv.append(item.data());
        argv.append(nullptr);
        execvp(ssh.toLocal8Bit().constData(), argv.data());
        return fail(blockText(Block::NoSsh), json);
    }

    QString detail;
    const QString ssh = findSsh();
    if (ssh.isEmpty())
        return fail(blockText(Block::NoSsh), json);
    if (!openSshTerminal(ssh, session.sshArgs, &detail))
        return fail(blockText(Block::NoTerminal), json);
    if (json) {
        QJsonObject object = statusObject(session);
        object.insert(QStringLiteral("ok"), true);
        object.insert(QStringLiteral("forwarded"), forwarded);
        object.insert(QStringLiteral("error"), QJsonValue());
        QTextStream(stdout) << QJsonDocument(object).toJson(QJsonDocument::Compact) << Qt::endl;
    } else {
        printOut(text("Opening a terminal."));
    }
    return 0;
}

int skill(const QStringList &arguments)
{
    if (arguments.contains(QStringLiteral("--help")) || arguments.contains(QStringLiteral("-h"))) {
        printOut(QStringLiteral("omypocket skill [install]"));
        return 0;
    }
    QFile bundled(QStringLiteral(":/skill.md"));
    if (!bundled.open(QIODevice::ReadOnly))
        return 1;
    const QByteArray body = bundled.readAll();
    const QString action = arguments.value(2);
    if (action.isEmpty()) {
        QTextStream(stdout) << body;
        return 0;
    }
    if (action != QLatin1String("install"))
        return fail(text("Use omypocket skill to print the skill, or omypocket skill install."), false);

    const QDir home = QDir::home();
    const QString directory = home.filePath(QStringLiteral(".agents/skills/omypocket"));
    QSaveFile file(directory + QStringLiteral("/SKILL.md"));
    if (!QDir().mkpath(directory) || !file.open(QIODevice::WriteOnly) || file.write(body) != body.size() || !file.commit())
        return fail(text("Could not write %1").arg(file.fileName()), false);
    printOut(text("Installed %1").arg(file.fileName()));
    if (!home.exists(QStringLiteral(".claude")))
        return 0;
    const QString link = home.filePath(QStringLiteral(".claude/skills/omypocket"));
    const QFileInfo existing(link);
    if (existing.isSymLink())
        QFile::remove(link);
    else if (existing.exists())
        return fail(text("%1 exists and is not a link; leaving it alone.").arg(link), false);
    if (!home.mkpath(QStringLiteral(".claude/skills")) || !QFile::link(QStringLiteral("../../.agents/skills/omypocket"), link))
        return fail(text("Could not link %1").arg(link), false);
    printOut(text("Linked %1").arg(link));
    return 0;
}

int rdpCommand(const QStringList &arguments)
{
    const QString action = arguments.value(2);
    if (action == QLatin1String("export")) {
        migrateLegacyRdpConfig();
        QTextStream(stdout) << connectionsToJson(loadConnections(rdpConfigPath()));
        return 0;
    }
    if (action == QLatin1String("import")) {
        migrateLegacyRdpConfig();
        QFile in;
        if (!in.open(stdin, QIODevice::ReadOnly))
            return fail(text("Could not read the connections."), false);
        const QByteArray body = in.readAll();
        QString error;
        if (!saveConnections(rdpConfigPath(), connectionsFromJson(body), &error))
            return fail(text("Could not save the connections: %1").arg(error), false);
        return 0;
    }
    if (action == QLatin1String("reachable")) {
        const QString server = arguments.value(3);
        QString host;
        int port = 3389;
        if (!splitRdpServer(server, &host, &port))
            return 1;
        return tcpOpen(host, port, 1500) ? 0 : 1;
    }
    printErr(text("Use omypocket rdp export, import, or reachable <server>."));
    return 1;
}

int vncCommand(const QStringList &arguments)
{
    const QString action = arguments.value(2);
    if (action == QLatin1String("export")) {
        QTextStream(stdout) << vncConnectionsToJson(loadVncConnections(vncConfigPath()));
        return 0;
    }
    if (action == QLatin1String("import")) {
        QFile in;
        if (!in.open(stdin, QIODevice::ReadOnly))
            return fail(text("Could not read the connections."), false);
        const QByteArray body = in.readAll();
        QString error;
        if (!saveVncConnections(vncConfigPath(), vncConnectionsFromJson(body), &error))
            return fail(text("Could not save the connections: %1").arg(error), false);
        return 0;
    }
    if (action == QLatin1String("reachable")) {
        const QString server = arguments.value(3);
        QString host;
        int port = 5900;
        if (!splitVncServer(server, &host, &port))
            return 1;
        return tcpOpen(host, port, 1500) ? 0 : 1;
    }
    if (action == QLatin1String("connect")) {
        bool ok = false;
        const int index = arguments.value(3).toInt(&ok);
        if (!ok)
            return 1;
        const QVector<VncConnection> list = loadVncConnections(vncConfigPath());
        if (index < 0 || index >= list.size())
            return 1;
        const QString vncviewer = findVncviewer();
        if (vncviewer.isEmpty())
            return 1;
        QString error;
        if (!launchVncviewer(list.at(index), vncviewer, &error))
            return 1;
        return 0;
    }
    printErr(text("Use omypocket vnc export, import, reachable <server>, or connect <index>."));
    return 1;
}

int help(const QStringList &arguments)
{
    const QString topic = arguments.value(2);
    if (isCliCommand(topic) && topic != QLatin1String("help"))
        return runCli({arguments.value(0), topic, QStringLiteral("--help")});
    printOut(text("Usage: omypocket <command>") + QLatin1String("\n\n") + cliSummary());
    return 0;
}
}

QString cliSummary()
{
    return QStringLiteral(
        "Window:\n"
        "  open                            Open the window\n"
        "\n"
        "Commands that need no display:\n"
        "  status [--json]                 Show USB, Wi-Fi, and the ssh command\n"
        "  connect [--usb|--wifi] [--print] [--json]\n"
        "                                  Forward and connect, or print the command\n"
        "  skill [install]                 Print the agent skill, or install it\n"
        "  rdp export                      Print the saved RDP connections\n"
        "  rdp import                      Replace them from JSON on stdin\n"
        "  rdp reachable <server>          Exit 0 when the RDP port is open\n"
        "  vnc export                      Print the saved VNC connections\n"
        "  vnc import                      Replace them from JSON on stdin\n"
        "  vnc reachable <server>          Exit 0 when the VNC port is open\n"
        "  vnc connect <index>             Launch a saved VNC connection\n"
        "  help [command]                  List commands");
}

bool isCliCommand(const QString &word)
{
    return QStringList{QStringLiteral("status"), QStringLiteral("connect"), QStringLiteral("skill"), QStringLiteral("rdp"), QStringLiteral("vnc"), QStringLiteral("help")}
        .contains(word);
}

int runCli(const QStringList &arguments)
{
    const QString command = arguments.value(1);
    if (command == QLatin1String("status"))
        return status(arguments);
    if (command == QLatin1String("connect"))
        return connectPhone(arguments);
    if (command == QLatin1String("skill"))
        return skill(arguments);
    if (command == QLatin1String("rdp"))
        return rdpCommand(arguments);
    if (command == QLatin1String("vnc"))
        return vncCommand(arguments);
    return help(arguments);
}
