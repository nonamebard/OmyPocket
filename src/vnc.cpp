#include "vnc.h"

#include "secret.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
QString trText(const char *source, int n = -1)
{
    return QCoreApplication::translate("OmyPocket", source, nullptr, n);
}
}

QString findVncviewer()
{
    // Lets tests and scripts point at a stand-in without touching the system.
    const QByteArray override = qgetenv("OMYPOCKET_VNCVIEWER");
    if (!override.isEmpty())
        return QString::fromLocal8Bit(override);
    return QStandardPaths::findExecutable(QStringLiteral("vncviewer"));
}

bool validVncServer(const QString &server)
{
    // A bare host (name, IPv4, bracketed IPv6) optionally with :port. No
    // whitespace, no shell metacharacters.
    const QString value = server.trimmed();
    if (value.isEmpty())
        return false;
    static const QRegularExpression shape(QStringLiteral("^[A-Za-z0-9._:\\[\\]-]+$"));
    return shape.match(value).hasMatch();
}

bool validVncGeometry(const QString &geometry)
{
    const QString value = geometry.trimmed();
    if (value.isEmpty())
        return true; // empty means the viewer's default
    static const QRegularExpression shape(QStringLiteral("^[0-9]{3,5}[xX][0-9]{3,5}$"));
    return shape.match(value).hasMatch();
}

VncConnection normalizeVncConnection(const VncConnection &raw)
{
    VncConnection connection = raw;
    connection.name = connection.name.trimmed();
    connection.server = connection.server.trimmed();
    connection.geometry = connection.geometry.trimmed();
    connection.cert = connection.cert.trimmed();
    if (!validVncGeometry(connection.geometry))
        connection.geometry.clear();
    return connection;
}

bool splitVncServer(const QString &server, QString *host, int *port)
{
    *port = 5900;
    if (!host)
        return false;
    const QString value = server.trimmed();
    if (value.isEmpty()) {
        *host = {};
        return false;
    }
    if (value.startsWith(QLatin1Char('['))) {
        const int close = value.indexOf(QLatin1Char(']'));
        if (close > 0) {
            *host = value.mid(1, close - 1);
            const QString rest = value.mid(close + 1);
            if (rest.startsWith(QLatin1Char(':'))) {
                const int candidate = rest.mid(1).toInt();
                if (candidate > 0 && candidate < 65536)
                    *port = candidate;
            }
        } else {
            *host = value;
        }
        return true;
    }
    const int colon = value.indexOf(QLatin1Char(':'));
    if (colon > 0 && colon == value.lastIndexOf(QLatin1Char(':'))) {
        const int candidate = value.mid(colon + 1).toInt();
        if (candidate > 0 && candidate < 65536) {
            *host = value.left(colon);
            *port = candidate;
            return true;
        }
    }
    *host = value;
    return true;
}

QStringList vncArguments(const VncConnection &connection)
{
    const VncConnection c = normalizeVncConnection(connection);
    QStringList arguments;
    // Keep the pointer visible: many servers send an invisible cursor (or none),
    // which makes TigerVNC hide the local pointer entirely, and its default
    // local cursor is a tiny dot. Force the system arrow to always render.
    arguments << QStringLiteral("-AlwaysCursor");
    arguments << QStringLiteral("-CursorType") << QStringLiteral("System");
    if (c.fullscreen)
        arguments << QStringLiteral("-FullScreen");
    else if (!c.geometry.isEmpty())
        arguments << QStringLiteral("-geometry") << c.geometry;
    if (!c.cert.isEmpty()) {
        const QString path = vncCertDir() + QLatin1Char('/') + c.cert;
        if (QFile::exists(path))
            arguments << QStringLiteral("-X509CA") << path;
    }
    return arguments;
}

QStringList vncLaunchArguments(const VncConnection &connection, const QString &passwdFile)
{
    const VncConnection c = normalizeVncConnection(connection);
    QStringList arguments = vncArguments(c);
    if (!passwdFile.isEmpty()) {
        // prepend() pushes to the front, so value first then flag yields
        // "-PasswordFile <path>" at the head of the final list.
        arguments.prepend(passwdFile);
        arguments.prepend(QStringLiteral("-PasswordFile"));
    }
    QString host;
    int port = 5900;
    splitVncServer(c.server, &host, &port);
    arguments << host + QStringLiteral("::") + QString::number(port);
    return arguments;
}

QString vncConfigPath()
{
    return stateHome() + QStringLiteral("/omarchy/settings/vnc.json");
}

static QJsonObject connectionToJson(const VncConnection &connection)
{
    return {{QStringLiteral("name"), connection.name},
            {QStringLiteral("server"), connection.server},
            {QStringLiteral("password"), connection.password},
            {QStringLiteral("geometry"), connection.geometry},
            {QStringLiteral("fullscreen"), connection.fullscreen},
            {QStringLiteral("cert"), connection.cert}};
}

static VncConnection connectionFromJson(const QJsonObject &object)
{
    VncConnection connection;
    connection.name = object.value(QStringLiteral("name")).toString();
    connection.server = object.value(QStringLiteral("server")).toString();
    connection.password = object.value(QStringLiteral("password")).toString();
    connection.geometry = object.value(QStringLiteral("geometry")).toString();
    connection.fullscreen = object.value(QStringLiteral("fullscreen")).toBool();
    connection.cert = object.value(QStringLiteral("cert")).toString();
    return normalizeVncConnection(connection);
}

QByteArray vncConnectionsToJson(const QVector<VncConnection> &list)
{
    QJsonArray array;
    for (const VncConnection &connection : list) {
        const VncConnection clean = normalizeVncConnection(connection);
        if (clean.server.isEmpty())
            continue;
        array.append(connectionToJson(clean));
    }
    return QJsonDocument(array).toJson(QJsonDocument::Indented);
}

QVector<VncConnection> vncConnectionsFromJson(const QByteArray &body)
{
    QVector<VncConnection> list;
    const QJsonArray array = QJsonDocument::fromJson(body).array();
    for (const QJsonValue &value : array) {
        if (!value.isObject())
            continue;
        const VncConnection connection = connectionFromJson(value.toObject());
        if (!connection.server.isEmpty())
            list.append(connection);
    }
    return list;
}

bool saveVncConnections(const QString &path, const QVector<VncConnection> &list, QString *error)
{
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = info.absolutePath();
        return false;
    }
    const QByteArray body = encryptSecret(vncConnectionsToJson(list), error);
    if (body.isEmpty())
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (file.write(body) != body.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    // The file holds passwords, so keep it owner-only.
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

QVector<VncConnection> loadVncConnections(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray raw = file.readAll();
    if (raw.startsWith(secretMagic()))
        return vncConnectionsFromJson(decryptSecret(raw, nullptr));
    // Pre-encryption files were plain JSON; read them once so the next save
    // re-encrypts them.
    return vncConnectionsFromJson(raw);
}

bool launchVncviewer(const VncConnection &connection, const QString &vncviewer, QString *error)
{
    const VncConnection c = normalizeVncConnection(connection);
    QString host;
    int port = 5900;
    if (!splitVncServer(c.server, &host, &port)) {
        if (error)
            *error = QStringLiteral("invalid server");
        return false;
    }
    // vncviewer takes host::port for a raw TCP port (host:N is a display);
    // vncLaunchArguments appends that target.
    QString passwdFile;
    if (!c.password.isEmpty()) {
        const QString vncpasswd = QStandardPaths::findExecutable(QStringLiteral("vncpasswd"));
        if (vncpasswd.isEmpty()) {
            if (error)
                *error = QStringLiteral("vncpasswd");
            return false;
        }
        QProcess obscure;
        obscure.start(vncpasswd, {QStringLiteral("-f")});
        if (!obscure.waitForStarted(2000)) {
            if (error)
                *error = QStringLiteral("vncpasswd");
            return false;
        }
        obscure.write(c.password.toUtf8());
        obscure.write("\n");
        obscure.closeWriteChannel();
        if (!obscure.waitForFinished(3000) || obscure.exitCode() != 0) {
            if (error)
                *error = QStringLiteral("vncpasswd");
            return false;
        }
        const QByteArray obfuscated = obscure.readAllStandardOutput();
        if (obfuscated.size() != 8) {
            if (error)
                *error = QStringLiteral("vncpasswd");
            return false;
        }
        passwdFile = QDir::tempPath() + QStringLiteral("/omypocket-vnc-passwd");
        QFile out(passwdFile);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(obfuscated) != 8) {
            if (error)
                *error = passwdFile;
            return false;
        }
        out.close();
        QFile::setPermissions(passwdFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    const QStringList arguments = vncLaunchArguments(c, passwdFile);

    if (QProcess::startDetached(vncviewer, arguments))
        return true;
    if (error)
        *error = vncviewer;
    return false;
}

QString vncCertDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/omypocket/certs");
}

QStringList listCertificates()
{
    const QDir dir(vncCertDir());
    QStringList names = dir.entryList(QDir::Files, QDir::Name);
    return names;
}

bool importCertificate(const QString &sourcePath, QString *error)
{
    const QFileInfo source(sourcePath);
    if (!source.exists() || !source.isFile()) {
        if (error)
            *error = sourcePath;
        return false;
    }
    if (!QDir().mkpath(vncCertDir())) {
        if (error)
            *error = vncCertDir();
        return false;
    }
    const QString target = vncCertDir() + QLatin1Char('/') + source.fileName();
    if (QFile::exists(target))
        QFile::remove(target);
    if (!QFile::copy(sourcePath, target)) {
        if (error)
            *error = target;
        return false;
    }
    QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

bool exportCertificate(const QString &fileName, const QString &destPath, QString *error)
{
    const QString source = vncCertDir() + QLatin1Char('/') + fileName;
    if (!QFile::exists(source)) {
        if (error)
            *error = source;
        return false;
    }
    if (!QFile::copy(source, destPath)) {
        if (error)
            *error = destPath;
        return false;
    }
    return true;
}

Vnc::Vnc(const QString &configPath, VncTools tools, bool probe, QObject *parent)
    : QObject(parent), m_configPath(configPath), m_tools(std::move(tools)), m_probe(probe)
{
    m_connections = loadVncConnections(configPath);

    m_tcpTimeout.setSingleShot(true);
    m_tcpTimeout.setInterval(1500);
    connect(&m_socket, &QTcpSocket::connected, this, [this] {
        if (m_tcpSettled)
            return;
        m_tcpSettled = true;
        m_tcpTimeout.stop();
        m_socket.abort();
        launchConnection(m_pendingLaunch, m_pendingVncviewer);
    });
    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this] {
        if (m_tcpSettled)
            return;
        m_tcpSettled = true;
        m_tcpTimeout.stop();
        m_error = trText("Cannot connect: port %1 on %2 is closed.").arg(m_pendingPort).arg(m_pendingHost);
        m_notice.clear();
        emit messageChanged();
    });
    connect(&m_tcpTimeout, &QTimer::timeout, this, [this] {
        if (m_tcpSettled)
            return;
        m_tcpSettled = true;
        m_socket.abort();
        m_error = trText("Cannot connect: port %1 on %2 is closed.").arg(m_pendingPort).arg(m_pendingHost);
        m_notice.clear();
        emit messageChanged();
    });

    m_installTimeout.setSingleShot(true);
    m_installTimeout.setInterval(300000);
    connect(&m_installTimeout, &QTimer::timeout, &m_install, &QProcess::kill);
    connect(&m_install, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_installTimeout.stop();
        m_installing = false;
        emit busyChanged();
        const QString state = findVncviewer().isEmpty() ? QStringLiteral("missing") : QStringLiteral("ready");
        setState(state);
        if (code == 0 && status == QProcess::NormalExit) {
            m_error.clear();
            m_notice = trText("TigerVNC is installed");
        } else {
            const QString detail = QString::fromUtf8(m_install.readAllStandardError()).trimmed();
            m_error = detail.isEmpty() ? trText("Could not install TigerVNC.")
                                       : trText("Could not install TigerVNC: %1").arg(detail);
            m_notice.clear();
        }
        emit messageChanged();
    });

    refreshCertificates();

    if (m_probe)
        QTimer::singleShot(0, this, &Vnc::refresh);
}

Vnc::~Vnc()
{
    m_install.disconnect(this);
    if (m_install.state() != QProcess::NotRunning) {
        m_install.kill();
        m_install.waitForFinished(1000);
    }
}

QVariantList Vnc::connections() const
{
    QVariantList list;
    for (const VncConnection &connection : m_connections) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), connection.name);
        map.insert(QStringLiteral("server"), connection.server);
        list.append(map);
    }
    return list;
}

QVariantList Vnc::certificates() const
{
    QVariantList list;
    for (const QString &name : listCertificates())
        list << name;
    return list;
}

void Vnc::refreshCertificates()
{
    emit certificatesChanged();
}

QString Vnc::resolvedVncviewer() const
{
    if (!m_tools.vncviewer.isEmpty())
        return m_tools.vncviewer;
    return findVncviewer();
}

void Vnc::setState(const QString &state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void Vnc::refresh()
{
    setState(resolvedVncviewer().isEmpty() ? QStringLiteral("missing") : QStringLiteral("ready"));
}

void Vnc::retranslate()
{
    emit stateChanged();
    emit messageChanged();
}

void Vnc::setName(const QString &name)
{
    if (m_draft.name == name)
        return;
    m_draft.name = name;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Vnc::setServer(const QString &server)
{
    if (m_draft.server == server)
        return;
    m_draft.server = server;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Vnc::setPassword(const QString &password)
{
    if (m_draft.password == password)
        return;
    m_draft.password = password;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Vnc::setGeometry(const QString &geometry)
{
    if (m_draft.geometry == geometry)
        return;
    m_draft.geometry = geometry;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Vnc::setFullscreen(bool fullscreen)
{
    if (m_draft.fullscreen == fullscreen)
        return;
    m_draft.fullscreen = fullscreen;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Vnc::setCert(const QString &cert)
{
    if (m_draft.cert == cert)
        return;
    m_draft.cert = cert;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Vnc::select(int index)
{
    if (index < 0 || index >= m_connections.size())
        return;
    m_index = index;
    m_draft = m_connections.at(index);
    emit selectionChanged();
    emit draftChanged();
}

void Vnc::newConnection()
{
    m_index = -1;
    m_draft = VncConnection{};
    emit selectionChanged();
    emit draftChanged();
}

void Vnc::persist()
{
    QString detail;
    if (!saveVncConnections(m_configPath, m_connections, &detail)) {
        m_error = trText("Could not save the connections: %1").arg(detail);
        emit messageChanged();
    }
}

void Vnc::save()
{
    const VncConnection clean = normalizeVncConnection(m_draft);
    if (clean.server.isEmpty()) {
        m_error = trText("Set the server address.");
        m_notice.clear();
        emit messageChanged();
        return;
    }
    if (m_index >= 0 && m_index < m_connections.size())
        m_connections[m_index] = clean;
    else {
        m_connections.append(clean);
        m_index = m_connections.size() - 1;
    }
    m_draft = clean;
    persist();
    emit connectionsChanged();
    emit selectionChanged();
}

void Vnc::remove(int index)
{
    if (index < 0 || index >= m_connections.size())
        return;
    m_connections.removeAt(index);
    if (m_index == index) {
        m_index = -1;
        m_draft = VncConnection{};
        emit selectionChanged();
        emit draftChanged();
    }
    persist();
    emit connectionsChanged();
}

void Vnc::connectNow()
{
    if (m_installing)
        return;
    const VncConnection clean = normalizeVncConnection(m_draft);
    if (!validVncServer(clean.server)) {
        m_error = clean.server.isEmpty() ? trText("Set the server address.")
                                         : trText("The server cannot contain spaces.");
        m_notice.clear();
        emit messageChanged();
        return;
    }
    if (!validVncGeometry(clean.geometry)) {
        m_error = trText("The resolution must look like 1920x1080.");
        m_notice.clear();
        emit messageChanged();
        return;
    }
    const QString vncviewer = resolvedVncviewer();
    if (vncviewer.isEmpty()) {
        setState(QStringLiteral("missing"));
        m_error = trText("TigerVNC is not installed");
        m_notice.clear();
        emit messageChanged();
        return;
    }

    QString host;
    int port = 5900;
    if (!splitVncServer(clean.server, &host, &port)) {
        m_error = trText("Set the server address.");
        m_notice.clear();
        emit messageChanged();
        return;
    }

    if (m_tools.tcp) {
        if (!m_tools.tcp(host, port)) {
            m_error = trText("Cannot connect: port %1 on %2 is closed.").arg(port).arg(host);
            m_notice.clear();
            emit messageChanged();
            return;
        }
        launchConnection(clean, vncviewer);
        return;
    }

    m_pendingLaunch = clean;
    m_pendingVncviewer = vncviewer;
    m_pendingHost = host;
    m_pendingPort = port;
    m_tcpSettled = false;
    m_socket.abort();
    m_socket.connectToHost(host, quint16(port));
    m_tcpTimeout.start();
}

void Vnc::launchConnection(const VncConnection &connection, const QString &vncviewer)
{
    QString detail;
    const bool ok = m_tools.launch ? m_tools.launch(connection, &detail)
                                   : launchVncviewer(connection, vncviewer, &detail);
    if (!ok) {
        m_error = detail.isEmpty() ? trText("Could not open TigerVNC.")
                                   : trText("Could not open TigerVNC: %1").arg(detail);
        m_notice.clear();
    } else {
        m_error.clear();
        m_notice = trText("Opening TigerVNC.");
    }
    emit messageChanged();
}

void Vnc::install()
{
    if (m_installing)
        return;
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        m_error = trText("pkexec is not installed.");
        emit messageChanged();
        return;
    }
    m_installing = true;
    m_error.clear();
    m_notice.clear();
    emit busyChanged();
    emit messageChanged();
    m_install.start(pkexec, {QStringLiteral("--"), QStringLiteral("pacman"), QStringLiteral("-Sy"),
                             QStringLiteral("--noconfirm"), QStringLiteral("tigervnc")});
    m_installTimeout.start();
}

void Vnc::importCertificate(const QString &sourcePath)
{
    QString detail;
    if (!::importCertificate(sourcePath, &detail))
        m_error = trText("Could not import the certificate: %1").arg(detail);
    else
        m_notice = trText("Certificate imported.");
    emit messageChanged();
    refreshCertificates();
}

void Vnc::exportCertificate(const QString &fileName, const QString &destPath)
{
    QString detail;
    if (!::exportCertificate(fileName, destPath, &detail))
        m_error = trText("Could not export the certificate: %1").arg(detail);
    else
        m_notice = trText("Certificate exported.");
    emit messageChanged();
}
