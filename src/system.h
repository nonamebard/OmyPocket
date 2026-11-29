#pragma once

#include "phone.h"

#include <QString>
#include <QStringList>

QString findAdb();
QString findSsh();
QString findTerminal();

UsbProbe readAdbDevices(QString *error);
bool tcpOpen(const QString &host, int port, int timeoutMs);
bool runForward(const QString &adb, const QString &serial, int port, QString *error);

// Opens the desktop's terminal on an ssh session. Foot is launched directly
// so a failed login stays on screen; other terminals go through
// xdg-terminal-exec.
bool openSshTerminal(const QString &sshProgram, const QStringList &sshArgs, QString *error);
