#include "system.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpSocket>

QString findAdb()
{
    // Lets tests and scripts point at a stand-in without touching the phone.
    const QByteArray override = qgetenv("OMYPOCKET_ADB");
    if (!override.isEmpty())
        return QString::fromLocal8Bit(override);
    return QStandardPaths::findExecutable(QStringLiteral("adb"));
}

QString findSsh()
{
    return QStandardPaths::findExecutable(QStringLiteral("ssh"));
}

QString findTerminal()
{
    return QStandardPaths::findExecutable(QStringLiteral("xdg-terminal-exec"));
}

UsbProbe readAdbDevices(QString *error)
{
    const QString adb = findAdb();
    if (adb.isEmpty()) {
        UsbProbe missing;
        missing.state = QStringLiteral("missing");
        return missing;
    }
    QProcess process;
    process.start(adb, {QStringLiteral("devices")});
    if (!process.waitForFinished(8000)) {
        process.kill();
        process.waitForFinished(1000);
        if (error)
            *error = QStringLiteral("adb");
        UsbProbe none;
        none.state = QStringLiteral("none");
        return none;
    }
    return parseAdbDevices(process.readAllStandardOutput());
}

bool tcpOpen(const QString &host, int port, int timeoutMs)
{
    QTcpSocket socket;
    socket.connectToHost(host, quint16(port));
    const bool open = socket.waitForConnected(timeoutMs);
    socket.abort();
    return open;
}

bool runForward(const QString &adb, const QString &serial, int port, QString *error)
{
    QProcess process;
    process.start(adb, forwardArguments(serial, port));
    if (!process.waitForFinished(8000) || process.exitCode() != 0) {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(1000);
        }
        if (error) {
            const QString detail = QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = detail.isEmpty() ? QString::fromUtf8(process.readAllStandardOutput()).trimmed() : detail;
        }
        return false;
    }
    return true;
}

bool openSshTerminal(const QString &sshProgram, const QStringList &sshArgs, QString *error)
{
    // On Hyprland, Omarchy's terminal list picks foot, whose desktop entry has
    // no hold argument. Launching it directly keeps a refused login on screen.
    // Anywhere else, the desktop's own terminal launcher decides.
    const QString foot = QStandardPaths::findExecutable(QStringLiteral("foot"));
    if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") && !foot.isEmpty()) {
        QStringList args{QStringLiteral("--hold"), QStringLiteral("--title=OmyPocket"), QStringLiteral("-e"), sshProgram};
        args += sshArgs;
        if (QProcess::startDetached(foot, args))
            return true;
    }

    const QString terminal = findTerminal();
    if (terminal.isEmpty()) {
        if (error)
            *error = QStringLiteral("xdg-terminal-exec");
        return false;
    }
    QStringList args{QStringLiteral("--title=OmyPocket"), QStringLiteral("--hold"), QStringLiteral("--"), sshProgram};
    args += sshArgs;
    if (!QProcess::startDetached(terminal, args)) {
        if (error)
            *error = terminal;
        return false;
    }
    return true;
}
