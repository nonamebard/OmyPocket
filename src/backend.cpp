#include "backend.h"

#include "system.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>

namespace {
QString homeSsh()
{
    return QDir::homePath() + QStringLiteral("/.ssh");
}
}

Backend::Backend(const QString &configPath, const QString &sshDirectory, Tools tools, bool probe, QObject *parent)
    : QObject(parent),
      m_configPath(configPath),
      m_sshDirectory(sshDirectory.isEmpty() ? homeSsh() : sshDirectory),
      m_tools(std::move(tools)),
      m_probe(probe)
{
    m_phone = loadPhone(configPath);
    m_history.append(m_phone);
    m_reach.usb.state = QStringLiteral("checking");
    m_reach.wifi = QStringLiteral("checking");

    m_adbTimeout.setSingleShot(true);
    m_adbTimeout.setInterval(8000);
    m_tcpTimeout.setSingleShot(true);
    m_tcpTimeout.setInterval(1200);
    m_forwardTimeout.setSingleShot(true);
    m_forwardTimeout.setInterval(8000);
    connect(&m_adbTimeout, &QTimer::timeout, &m_adb, &QProcess::kill);
    connect(&m_tcpTimeout, &QTimer::timeout, this, [this] {
        m_socket.abort();
        if (m_tcpSettled)
            return;
        m_tcpSettled = true;
        m_pendingWifi = QStringLiteral("closed");
        m_wifiDone = true;
        finishProbe();
    });
    connect(&m_forwardTimeout, &QTimer::timeout, &m_forward, &QProcess::kill);

    connect(&m_adb, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        m_adbTimeout.stop();
        m_pendingUsb = parseAdbDevices(m_adb.readAllStandardOutput());
        m_usbDone = true;
        finishProbe();
    });
    // abort() after a successful connect also emits errorOccurred. The flag
    // keeps that second signal from marking an open port as closed.
    connect(&m_socket, &QTcpSocket::connected, this, [this] {
        if (m_tcpSettled)
            return;
        m_tcpSettled = true;
        m_tcpTimeout.stop();
        m_socket.abort();
        m_pendingWifi = QStringLiteral("open");
        m_wifiDone = true;
        finishProbe();
    });
    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this] {
        if (m_tcpSettled)
            return;
        m_tcpSettled = true;
        m_tcpTimeout.stop();
        m_pendingWifi = QStringLiteral("closed");
        m_wifiDone = true;
        finishProbe();
    });
    connect(&m_forward, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_forwardTimeout.stop();
        m_busy = false;
        emit busyChanged();
        if (code != 0 || status != QProcess::NormalExit) {
            const QString detail = QString::fromUtf8(m_forward.readAllStandardError()).trimmed();
            setBlock(Block::Forward, detail.isEmpty() ? QString::fromUtf8(m_forward.readAllStandardOutput()).trimmed()
                                                       : detail);
            return;
        }
        finishConnect(QStringLiteral("usb"));
    });

    m_poll.setInterval(3000);
    connect(&m_poll, &QTimer::timeout, this, &Backend::refresh);
    if (m_probe) {
        m_poll.start();
        QTimer::singleShot(0, this, &Backend::refresh);
    }
}

Backend::~Backend()
{
    m_adb.disconnect(this);
    m_forward.disconnect(this);
    for (QProcess *process : {&m_adb, &m_forward}) {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
}

QString Backend::resolvedKey() const
{
    return displayPath(absoluteKey());
}

QString Backend::absoluteKey() const
{
    return resolveIdentity(m_phone, m_sshDirectory);
}

QString Backend::routeName() const
{
    const QString chosen = route();
    if (chosen == QLatin1String("usb"))
        return tr("USB");
    if (chosen == QLatin1String("wifi"))
        return tr("Wi-Fi");
    return {};
}

QString Backend::endpoint() const
{
    const QString host = m_phone.host.trimmed();
    if (host.isEmpty())
        return {};
    return host + QLatin1Char(':') + QString::number(m_phone.port);
}

QString Backend::command() const
{
    const QString chosen = chooseRoute(m_phone, m_reach);
    if (chosen != QLatin1String("usb") && chosen != QLatin1String("wifi"))
        return {};
    if (m_phone.user.trimmed().isEmpty())
        return {};
    QStringList args = sshArguments(m_phone, chosen, absoluteKey());
    const int identity = args.indexOf(QStringLiteral("-i"));
    if (identity >= 0 && identity + 1 < args.size())
        args[identity + 1] = displayPath(args.at(identity + 1));
    return quotedCommand(QStringLiteral("ssh"), args);
}

QString Backend::error() const
{
    switch (m_error) {
    case Block::None:
        return {};
    case Block::NoUser:
        return tr("Set the Termux user. In Termux, whoami prints it.");
    case Block::BadUser:
        return tr("The user cannot contain spaces.");
    case Block::NoHost:
        return tr("Set the phone's address for Wi-Fi.");
    case Block::BadHost:
        return tr("The address cannot contain spaces.");
    case Block::BadPort:
        return tr("The port must be from 1 to 65535.");
    case Block::NoAdb:
        return tr("adb is not installed");
    case Block::NoPhone:
        return tr("No phone on USB");
    case Block::Unauthorized:
        return tr("Authorize this computer on the phone");
    case Block::Offline:
        return tr("The phone is offline");
    case Block::Unreachable:
        return tr("Nothing is reachable.");
    case Block::MissingKey:
        return tr("That key file is missing.");
    case Block::NoSsh:
        return tr("ssh is not installed.");
    case Block::NoTerminal:
        return tr("Could not open a terminal.");
    case Block::Forward:
        return m_errorDetail.isEmpty() ? tr("Could not forward the Termux port.")
                                       : tr("Could not forward the Termux port: %1").arg(m_errorDetail);
    case Block::Save:
        return tr("Could not save the phone: %1").arg(m_errorDetail);
    }
    return {};
}

QString Backend::notice() const
{
    if (m_note == Note::Copied)
        return tr("Copied.");
    if (m_note == Note::Opening)
        return tr("Opening a terminal.");
    return {};
}

void Backend::setUser(const QString &user)
{
    Phone next = m_phone;
    next.user = user;
    touch(next);
}

void Backend::setHost(const QString &host)
{
    Phone next = m_phone;
    next.host = host;
    touch(next);
}

void Backend::setIdentity(const QString &identity)
{
    Phone next = m_phone;
    next.identity = identity;
    touch(next);
}

void Backend::setPortText(const QString &text)
{
    bool ok = false;
    const int port = text.trimmed().toInt(&ok);
    if (!ok || !validPort(port)) {
        setBlock(Block::BadPort);
        return;
    }
    Phone next = m_phone;
    next.port = port;
    touch(next);
}

void Backend::touch(const Phone &next)
{
    if (next == m_phone)
        return;
    const bool burst = m_bursting && m_burst.isValid() && m_burst.elapsed() < 700 && !m_history.isEmpty()
        && m_history.last() == m_phone;
    m_phone = next;
    if (burst)
        m_history.last() = m_phone;
    else {
        m_history.append(m_phone);
        if (m_history.size() > 40)
            m_history.removeFirst();
    }
    m_burst.start();
    m_bursting = true;
    m_future.clear();
    if (m_error != Block::None || m_note != Note::None) {
        m_error = Block::None;
        m_errorDetail.clear();
        m_note = Note::None;
        emit messageChanged();
    }
    persist();
    emit phoneChanged();
    emit reachChanged();
    emit historyChanged();
}

void Backend::persist()
{
    QString detail;
    if (!savePhone(m_configPath, m_phone, &detail))
        setBlock(Block::Save, detail);
}

void Backend::setReach(const Reach &reach)
{
    m_reach = reach;
    m_haveReach = true;
    emit reachChanged();
    emit phoneChanged();
}

void Backend::retranslate()
{
    emit reachChanged();
    emit phoneChanged();
    emit messageChanged();
}

void Backend::setBlock(Block block, const QString &detail)
{
    m_error = block;
    m_errorDetail = detail;
    m_note = Note::None;
    emit messageChanged();
}

QString Backend::resolvedAdb() const
{
    if (!m_tools.adb.isEmpty())
        return m_tools.adb;
    return findAdb();
}

void Backend::connectAuto()
{
    startConnect(QString());
}

void Backend::connectUsb()
{
    startConnect(QStringLiteral("usb"));
}

void Backend::connectWifi()
{
    startConnect(QStringLiteral("wifi"));
}

void Backend::startConnect(const QString &forced)
{
    if (m_busy)
        return;
    if (m_probe && !m_haveReach) {
        m_afterProbe = forced.isEmpty() ? QStringLiteral("auto") : forced;
        if (!m_checking)
            refresh();
        return;
    }
    const QString chosen = forced.isEmpty() ? chooseRoute(m_phone, m_reach) : forced;
    const Block block = blockReason(m_phone, chosen, m_reach, absoluteKey());
    if (block != Block::None) {
        setBlock(block);
        return;
    }
    // A test-supplied launcher names its own ssh. The real app resolves it so a
    // missing openssh is reported here instead of as a flash of a terminal.
    if (!m_tools.launch) {
        const QString ssh = findSsh();
        if (ssh.isEmpty()) {
            setBlock(Block::NoSsh);
            return;
        }
        m_tools.ssh = ssh;
    }
    m_error = Block::None;
    m_errorDetail.clear();
    emit messageChanged();
    if (chosen == QLatin1String("usb"))
        beginForward(chosen);
    else
        finishConnect(chosen);
}

void Backend::beginForward(const QString &route)
{
    if (m_tools.forward) {
        QString detail;
        if (!m_tools.forward(m_reach.usb.serial, m_phone.port, &detail)) {
            setBlock(Block::Forward, detail);
            return;
        }
        finishConnect(route);
        return;
    }
    const QString adb = resolvedAdb();
    if (adb.isEmpty()) {
        setBlock(Block::NoAdb);
        return;
    }
    m_busy = true;
    emit busyChanged();
    m_forward.start(adb, forwardArguments(m_reach.usb.serial, m_phone.port));
    m_forwardTimeout.start();
}

void Backend::finishConnect(const QString &route)
{
    const QStringList args = sshArguments(m_phone, route, absoluteKey());
    QString detail;
    const bool ok = m_tools.launch ? m_tools.launch(m_tools.ssh, args, &detail)
                                   : openSshTerminal(m_tools.ssh, args, &detail);
    if (!ok) {
        setBlock(Block::NoTerminal, detail);
        return;
    }
    m_note = Note::Opening;
    m_error = Block::None;
    emit messageChanged();
}

void Backend::refresh()
{
    if (!m_probe || m_checking || m_busy)
        return;
    m_checking = true;
    m_usbDone = false;
    m_wifiDone = false;

    const QString adb = resolvedAdb();
    if (adb.isEmpty()) {
        m_pendingUsb = {};
        m_pendingUsb.state = QStringLiteral("missing");
        m_usbDone = true;
    } else {
        m_adb.start(adb, {QStringLiteral("devices")});
        m_adbTimeout.start();
    }

    const QString host = m_phone.host.trimmed();
    if (host.isEmpty() || !validPort(m_phone.port)) {
        m_pendingWifi = QStringLiteral("empty");
        m_wifiDone = true;
    } else if (m_tools.tcp) {
        m_pendingWifi = m_tools.tcp(host, m_phone.port) ? QStringLiteral("open") : QStringLiteral("closed");
        m_wifiDone = true;
    } else {
        // Ignore the error abort() emits while a previous probe is dropped.
        m_tcpSettled = true;
        m_socket.abort();
        m_tcpSettled = false;
        m_socket.connectToHost(host, quint16(m_phone.port));
        m_tcpTimeout.start();
    }
    finishProbe();
}

void Backend::finishProbe()
{
    if (!m_usbDone || !m_wifiDone)
        return;
    m_checking = false;
    m_reach.usb = m_pendingUsb;
    m_reach.wifi = m_pendingWifi;
    m_haveReach = true;
    emit reachChanged();
    emit phoneChanged();
    if (!m_afterProbe.isEmpty()) {
        const QString pending = m_afterProbe;
        m_afterProbe.clear();
        startConnect(pending == QLatin1String("auto") ? QString() : pending);
    }
}

void Backend::copyCommand()
{
    const QString line = command();
    if (line.isEmpty()) {
        setBlock(blockReason(m_phone, chooseRoute(m_phone, m_reach), m_reach, absoluteKey()));
        return;
    }
    if (QGuiApplication::clipboard())
        QGuiApplication::clipboard()->setText(line);
    m_note = Note::Copied;
    m_error = Block::None;
    emit messageChanged();
}

void Backend::undo()
{
    if (m_history.size() < 2)
        return;
    m_future.append(m_history.takeLast());
    m_phone = m_history.last();
    m_bursting = false;
    persist();
    emit phoneChanged();
    emit reachChanged();
    emit historyChanged();
}

void Backend::redo()
{
    if (m_future.isEmpty())
        return;
    m_history.append(m_future.takeLast());
    m_phone = m_history.last();
    m_bursting = false;
    persist();
    emit phoneChanged();
    emit reachChanged();
    emit historyChanged();
}
