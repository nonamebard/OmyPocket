#include "rdp.h"

#include <QCryptographicHash>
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
#include <QSysInfo>

#include <openssl/evp.h>
#include <openssl/rand.h>

namespace {
QString trText(const char *source, int n = -1)
{
    return QCoreApplication::translate("OmyPocket", source, nullptr, n);
}
}

QString findFreerdp()
{
    // Lets tests and scripts point at a stand-in without touching the system.
    const QByteArray override = qgetenv("OMYPOCKET_FREERDP");
    if (!override.isEmpty())
        return QString::fromLocal8Bit(override);
    // FreeRDP 3 names its clients xfreerdp3/wlfreerdp3; pre-3.0 used xfreerdp.
    // The X11 client is the most widely compatible (it runs under XWayland).
    for (const char *name : {"xfreerdp3", "wlfreerdp3", "xfreerdp"}) {
        const QString path = QStandardPaths::findExecutable(QString::fromLatin1(name));
        if (!path.isEmpty())
            return path;
    }
    return {};
}

bool validRdpServer(const QString &server)
{
    // A bare host (name, IPv4, bracketed IPv6) optionally with :port. No
    // whitespace, no shell metacharacters, so the value can be handed straight
    // to FreeRDP without the shell re-tokenizing it.
    const QString value = server.trimmed();
    if (value.isEmpty())
        return false;
    static const QRegularExpression shape(QStringLiteral("^[A-Za-z0-9._:\\[\\]-]+$"));
    return shape.match(value).hasMatch();
}

bool validRdpGeometry(const QString &geometry)
{
    const QString value = geometry.trimmed();
    if (value.isEmpty())
        return true; // empty means FreeRDP's default
    static const QRegularExpression shape(QStringLiteral("^[0-9]{3,5}[xX][0-9]{3,5}$"));
    return shape.match(value).hasMatch();
}

RdpConnection normalizeConnection(const RdpConnection &raw)
{
    RdpConnection connection = raw;
    connection.name = connection.name.trimmed();
    connection.server = connection.server.trimmed();
    connection.username = connection.username.trimmed();
    connection.domain = connection.domain.trimmed();
    connection.geometry = connection.geometry.trimmed();
    connection.keyboard = connection.keyboard.trimmed();
    if (!validRdpGeometry(connection.geometry))
        connection.geometry.clear();
    return connection;
}

QStringList freerdpArguments(const RdpConnection &connection)
{
    const RdpConnection c = normalizeConnection(connection);
    QStringList arguments;
    arguments << QStringLiteral("/v:") + c.server;
    if (!c.username.isEmpty())
        arguments << QStringLiteral("/u:") + c.username;
    if (!c.domain.isEmpty())
        arguments << QStringLiteral("/d:") + c.domain;
    // The password is passed on the command line; without one, the client
    // prompts on the terminal it is opened in.
    if (!c.password.isEmpty())
        arguments << QStringLiteral("/p:") + c.password;
    // The server's certificate is self-signed. Accept it so the connect stays
    // non-interactive.
    arguments << QStringLiteral("/cert:ignore");
    if (c.fullscreen)
        arguments << QStringLiteral("/f");
    else if (!c.geometry.isEmpty())
        arguments << QStringLiteral("/size:") + c.geometry;
    // Keyboard layout is auto-detected from the local XKB map, so the field
    // is kept on the form but not forwarded.
    return arguments;
}

bool splitRdpServer(const QString &server, QString *host, int *port)
{
    *port = 3389;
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

static QString stateHome()
{
    const QByteArray xdg = qgetenv("XDG_STATE_HOME");
    if (!xdg.isEmpty())
        return QString::fromLocal8Bit(xdg);
    return QDir::homePath() + QStringLiteral("/.local/state");
}

// ---- Encryption ---------------------------------------------------------
//
// The connections file holds RDP passwords, so it is encrypted at rest with
// AES-256-GCM. The key is derived from the machine id, so the file only opens
// on the machine that wrote it (copying it elsewhere yields nothing). This is
// not a substitute for a passphrase-backed secret store — it protects against
// casual reading and off-machine copying, not an attacker on the box.

static const QByteArray kCryptoMagic = QByteArrayLiteral("OMPRDP01");
static const QByteArray kCryptoAad = QByteArrayLiteral("omypocket-rdp-v1");

static QByteArray deriveKey()
{
    QByteArray machine;
    QFile idFile(QStringLiteral("/etc/machine-id"));
    if (idFile.open(QIODevice::ReadOnly))
        machine = idFile.readAll().trimmed();
    if (machine.isEmpty())
        machine = QSysInfo::machineUniqueId();
    const QByteArray material = kCryptoAad + QByteArrayLiteral(":") + machine;
    return QCryptographicHash::hash(material, QCryptographicHash::Sha256);
}

static QByteArray encryptBody(const QByteArray &plain, QString *error)
{
    unsigned char nonce[12];
    if (RAND_bytes(nonce, sizeof nonce) != 1) {
        if (error)
            *error = QStringLiteral("the system has no random source");
        return {};
    }
    const QByteArray key = deriveKey();
    EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
    if (!context) {
        if (error)
            *error = QStringLiteral("could not initialize encryption");
        return {};
    }
    QByteArray out(plain.size() + 16, Qt::Uninitialized);
    int written = 0;
    int total = 0;
    bool ok = true;
    if (EVP_EncryptInit_ex(context, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) != 1
        || EVP_EncryptInit_ex(context, nullptr, nullptr,
                              reinterpret_cast<const unsigned char *>(key.constData()), nonce) != 1
        || EVP_EncryptUpdate(context, nullptr, &written,
                             reinterpret_cast<const unsigned char *>(kCryptoAad.constData()), int(kCryptoAad.size())) != 1
        || EVP_EncryptUpdate(context, reinterpret_cast<unsigned char *>(out.data()), &written,
                             reinterpret_cast<const unsigned char *>(plain.constData()), int(plain.size())) != 1)
        ok = false;
    total = written;
    if (ok && EVP_EncryptFinal_ex(context, reinterpret_cast<unsigned char *>(out.data()) + total, &written) != 1)
        ok = false;
    total += written;
    if (ok && EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_GET_TAG, 16,
                                  reinterpret_cast<unsigned char *>(out.data()) + total) != 1)
        ok = false;
    EVP_CIPHER_CTX_free(context);
    if (!ok) {
        if (error)
            *error = QStringLiteral("could not encrypt the connections");
        return {};
    }
    out.resize(total + 16);
    QByteArray result;
    result.reserve(kCryptoMagic.size() + 12 + out.size());
    result.append(kCryptoMagic);
    result.append(reinterpret_cast<const char *>(nonce), 12);
    result.append(out);
    return result;
}

static QByteArray decryptBody(const QByteArray &blob, QString *error)
{
    if (blob.size() < kCryptoMagic.size() + 12 + 16) {
        if (error)
            *error = QStringLiteral("the saved connections are too short");
        return {};
    }
    const QByteArray key = deriveKey();
    const unsigned char *nonce = reinterpret_cast<const unsigned char *>(blob.constData()) + kCryptoMagic.size();
    const unsigned char *cipher = nonce + 12;
    const int cipherLength = blob.size() - kCryptoMagic.size() - 12 - 16;
    const unsigned char *tag = cipher + cipherLength;

    EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
    if (!context) {
        if (error)
            *error = QStringLiteral("could not initialize decryption");
        return {};
    }
    QByteArray out(cipherLength, Qt::Uninitialized);
    int written = 0;
    int total = 0;
    bool ok = true;
    if (EVP_DecryptInit_ex(context, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) != 1
        || EVP_DecryptInit_ex(context, nullptr, nullptr,
                              reinterpret_cast<const unsigned char *>(key.constData()), nonce) != 1
        || EVP_DecryptUpdate(context, nullptr, &written,
                             reinterpret_cast<const unsigned char *>(kCryptoAad.constData()), int(kCryptoAad.size())) != 1
        || EVP_DecryptUpdate(context, reinterpret_cast<unsigned char *>(out.data()), &written, cipher, cipherLength) != 1)
        ok = false;
    total = written;
    if (ok && EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_TAG, 16, const_cast<unsigned char *>(tag)) != 1)
        ok = false;
    if (ok && EVP_DecryptFinal_ex(context, reinterpret_cast<unsigned char *>(out.data()) + total, &written) != 1)
        ok = false;
    total += written;
    EVP_CIPHER_CTX_free(context);
    if (!ok) {
        if (error)
            *error = QStringLiteral("the saved connections cannot be decrypted");
        return {};
    }
    out.resize(total);
    return out;
}

QString rdpConfigPath()
{
    return stateHome() + QStringLiteral("/omarchy/settings/rdp.json");
}

static const char *const kPluginFiles[] = {
    "manifest.json",
    "BarWidget.qml",
    "Rdp.js",
    "i18n/en.json",
};

static QString manifestVersion(const QString &dir)
{
    QFile file(dir + QStringLiteral("/manifest.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    return object.value(QStringLiteral("version")).toString();
}

QString rdpBarPluginTargetDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/omarchy/plugins/imine.rdp");
}

bool installRdpBarPlugin(const QString &source, const QString &targetDir, QString *error)
{
    const QString bundledVersion = manifestVersion(source);
    if (bundledVersion.isEmpty()) {
        if (error)
            *error = QStringLiteral("bundled plugin manifest is missing");
        return false;
    }

    // Already at the bundled version -> nothing to copy.
    if (manifestVersion(targetDir) == bundledVersion)
        return true;

    for (const char *name : kPluginFiles) {
        const QString to = targetDir + QStringLiteral("/") + QString::fromLatin1(name);
        QFile in(source + QStringLiteral("/") + QString::fromLatin1(name));
        if (!in.open(QIODevice::ReadOnly)) {
            if (error)
                *error = in.fileName();
            return false;
        }
        if (!QDir().mkpath(QFileInfo(to).absolutePath())) {
            if (error)
                *error = QFileInfo(to).absolutePath();
            return false;
        }
        QSaveFile out(to);
        if (!out.open(QIODevice::WriteOnly) || out.write(in.readAll()) < 0 || !out.commit()) {
            if (error)
                *error = to;
            return false;
        }
    }
    return true;
}

static QJsonObject connectionToJson(const RdpConnection &connection)
{
    return {{QStringLiteral("name"), connection.name},
            {QStringLiteral("server"), connection.server},
            {QStringLiteral("username"), connection.username},
            {QStringLiteral("domain"), connection.domain},
            {QStringLiteral("password"), connection.password},
            {QStringLiteral("geometry"), connection.geometry},
            {QStringLiteral("fullscreen"), connection.fullscreen},
            {QStringLiteral("keyboard"), connection.keyboard}};
}

static RdpConnection connectionFromJson(const QJsonObject &object)
{
    RdpConnection connection;
    connection.name = object.value(QStringLiteral("name")).toString();
    connection.server = object.value(QStringLiteral("server")).toString();
    connection.username = object.value(QStringLiteral("username")).toString();
    connection.domain = object.value(QStringLiteral("domain")).toString();
    connection.password = object.value(QStringLiteral("password")).toString();
    connection.geometry = object.value(QStringLiteral("geometry")).toString();
    connection.fullscreen = object.value(QStringLiteral("fullscreen")).toBool();
    connection.keyboard = object.value(QStringLiteral("keyboard")).toString();
    return normalizeConnection(connection);
}

QByteArray connectionsToJson(const QVector<RdpConnection> &list)
{
    QJsonArray array;
    for (const RdpConnection &connection : list) {
        const RdpConnection clean = normalizeConnection(connection);
        if (clean.server.isEmpty())
            continue;
        array.append(connectionToJson(clean));
    }
    return QJsonDocument(array).toJson(QJsonDocument::Indented);
}

QVector<RdpConnection> connectionsFromJson(const QByteArray &body)
{
    QVector<RdpConnection> list;
    const QJsonArray array = QJsonDocument::fromJson(body).array();
    for (const QJsonValue &value : array) {
        if (!value.isObject())
            continue;
        const RdpConnection connection = connectionFromJson(value.toObject());
        if (!connection.server.isEmpty())
            list.append(connection);
    }
    return list;
}

bool saveConnections(const QString &path, const QVector<RdpConnection> &list, QString *error)
{
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = info.absolutePath();
        return false;
    }
    const QByteArray body = encryptBody(connectionsToJson(list), error);
    if (body.isEmpty())
        return false;
    // Write beside the target and rename, so a crash cannot leave a half file.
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

QVector<RdpConnection> loadConnections(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray raw = file.readAll();
    if (raw.startsWith(kCryptoMagic))
        return connectionsFromJson(decryptBody(raw, nullptr));
    // Pre-encryption files were plain JSON; read them once so the next save
    // re-encrypts them.
    return connectionsFromJson(raw);
}

void migrateLegacyRdpConfig()
{
    const QString shared = rdpConfigPath();
    if (QFile::exists(shared))
        return;
    const QString legacy = QDir::homePath() + QStringLiteral("/.config/omypocket/rdp.json");
    if (!QFile::exists(legacy))
        return;
    QFile in(legacy);
    if (!in.open(QIODevice::ReadOnly))
        return;
    // Save (encrypted) to the shared location; the legacy file stays behind.
    saveConnections(shared, connectionsFromJson(in.readAll()), nullptr);
}

bool launchFreerdp(const RdpConnection &connection, const QString &freerdp, QString *error)
{
    const RdpConnection c = normalizeConnection(connection);
    const QStringList arguments = freerdpArguments(c);

    // With a password FreeRDP needs no terminal; open it straight away.
    if (!c.password.isEmpty()) {
        if (QProcess::startDetached(freerdp, arguments))
            return true;
        if (error)
            *error = freerdp;
        return false;
    }

    // Empty password: FreeRDP prompts on the terminal. Mirror the ssh page:
    // on Hyprland, foot has no hold argument in its desktop entry, so launch
    // it directly to keep a refused login on screen.
    const QString foot = QStandardPaths::findExecutable(QStringLiteral("foot"));
    if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") && !foot.isEmpty()) {
        QStringList args{QStringLiteral("--hold"), QStringLiteral("--title=OmyPocket"), QStringLiteral("-e"), freerdp};
        args += arguments;
        if (QProcess::startDetached(foot, args))
            return true;
    }

    const QString terminal = QStandardPaths::findExecutable(QStringLiteral("xdg-terminal-exec"));
    if (terminal.isEmpty()) {
        if (error)
            *error = QStringLiteral("xdg-terminal-exec");
        return false;
    }
    QStringList args{QStringLiteral("--title=OmyPocket"), QStringLiteral("--hold"), QStringLiteral("--"), freerdp};
    args += arguments;
    if (!QProcess::startDetached(terminal, args)) {
        if (error)
            *error = terminal;
        return false;
    }
    return true;
}

Rdp::Rdp(const QString &configPath, RdpTools tools, bool probe, QObject *parent)
    : QObject(parent), m_configPath(configPath), m_tools(std::move(tools)), m_probe(probe)
{
    m_connections = loadConnections(configPath);

    // Pre-flight port probe: report a closed port in the GUI instead of
    // launching FreeRDP into a silent failure.
    m_tcpTimeout.setSingleShot(true);
    m_tcpTimeout.setInterval(1500);
    connect(&m_socket, &QTcpSocket::connected, this, [this] {
        if (m_tcpSettled)
            return;
        m_tcpSettled = true;
        m_tcpTimeout.stop();
        m_socket.abort();
        launchConnection(m_pendingLaunch, m_pendingFreerdp);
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
    m_installTimeout.setInterval(300000); // five minutes; pacman can be slow
    connect(&m_installTimeout, &QTimer::timeout, &m_install, &QProcess::kill);
    connect(&m_install, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_installTimeout.stop();
        m_installing = false;
        emit busyChanged();
        const QString state = findFreerdp().isEmpty() ? QStringLiteral("missing") : QStringLiteral("ready");
        setState(state);
        if (code == 0 && status == QProcess::NormalExit) {
            m_error.clear();
            m_notice = trText("FreeRDP is installed");
        } else {
            const QString detail = QString::fromUtf8(m_install.readAllStandardError()).trimmed();
            m_error = detail.isEmpty() ? trText("Could not install FreeRDP.")
                                       : trText("Could not install FreeRDP: %1").arg(detail);
            m_notice.clear();
        }
        emit messageChanged();
    });

    if (m_probe)
        QTimer::singleShot(0, this, &Rdp::refresh);
}

Rdp::~Rdp()
{
    m_install.disconnect(this);
    if (m_install.state() != QProcess::NotRunning) {
        m_install.kill();
        m_install.waitForFinished(1000);
    }
}

QVariantList Rdp::connections() const
{
    QVariantList list;
    for (const RdpConnection &connection : m_connections) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), connection.name);
        map.insert(QStringLiteral("server"), connection.server);
        map.insert(QStringLiteral("username"), connection.username);
        list.append(map);
    }
    return list;
}

QString Rdp::resolvedFreerdp() const
{
    if (!m_tools.freerdp.isEmpty())
        return m_tools.freerdp;
    return findFreerdp();
}

void Rdp::setState(const QString &state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void Rdp::refresh()
{
    setState(resolvedFreerdp().isEmpty() ? QStringLiteral("missing") : QStringLiteral("ready"));
}

void Rdp::retranslate()
{
    emit stateChanged();
    emit messageChanged();
}

void Rdp::setName(const QString &name)
{
    if (m_draft.name == name)
        return;
    m_draft.name = name;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::setServer(const QString &server)
{
    if (m_draft.server == server)
        return;
    m_draft.server = server;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::setUsername(const QString &username)
{
    if (m_draft.username == username)
        return;
    m_draft.username = username;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::setDomain(const QString &domain)
{
    if (m_draft.domain == domain)
        return;
    m_draft.domain = domain;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::setPassword(const QString &password)
{
    if (m_draft.password == password)
        return;
    m_draft.password = password;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::setGeometry(const QString &geometry)
{
    if (m_draft.geometry == geometry)
        return;
    m_draft.geometry = geometry;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::setFullscreen(bool fullscreen)
{
    if (m_draft.fullscreen == fullscreen)
        return;
    m_draft.fullscreen = fullscreen;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::setKeyboard(const QString &keyboard)
{
    if (m_draft.keyboard == keyboard)
        return;
    m_draft.keyboard = keyboard;
    m_error.clear();
    m_notice.clear();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::select(int index)
{
    if (index < 0 || index >= m_connections.size())
        return;
    m_index = index;
    m_draft = m_connections.at(index);
    m_error.clear();
    m_notice.clear();
    emit selectionChanged();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::newConnection()
{
    m_index = -1;
    m_draft = RdpConnection{};
    m_error.clear();
    m_notice.clear();
    emit selectionChanged();
    emit draftChanged();
    emit messageChanged();
}

void Rdp::persist()
{
    QString detail;
    if (!saveConnections(m_configPath, m_connections, &detail)) {
        m_error = trText("Could not save the connections: %1").arg(detail);
        emit messageChanged();
    }
}

void Rdp::save()
{
    const RdpConnection clean = normalizeConnection(m_draft);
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

void Rdp::remove(int index)
{
    if (index < 0 || index >= m_connections.size())
        return;
    m_connections.removeAt(index);
    if (m_index == index) {
        m_index = -1;
        m_draft = RdpConnection{};
        emit selectionChanged();
        emit draftChanged();
    } else if (m_index > index) {
        --m_index;
        emit selectionChanged();
    }
    persist();
    emit connectionsChanged();
}

void Rdp::connectNow()
{
    if (m_installing)
        return;
    const RdpConnection clean = normalizeConnection(m_draft);
    if (!validRdpServer(clean.server)) {
        m_error = clean.server.isEmpty() ? trText("Set the server address.")
                                         : trText("The server cannot contain spaces.");
        m_notice.clear();
        emit messageChanged();
        return;
    }
    if (!validRdpGeometry(clean.geometry)) {
        m_error = trText("The resolution must look like 1920x1080.");
        m_notice.clear();
        emit messageChanged();
        return;
    }
    const QString freerdp = resolvedFreerdp();
    if (freerdp.isEmpty()) {
        setState(QStringLiteral("missing"));
        m_error = trText("FreeRDP is not installed");
        m_notice.clear();
        emit messageChanged();
        return;
    }

    QString host;
    int port = 3389;
    if (!splitRdpServer(clean.server, &host, &port)) {
        m_error = trText("Set the server address.");
        m_notice.clear();
        emit messageChanged();
        return;
    }

    // Test stand-in: the port probe is this synchronous call.
    if (m_tools.tcp) {
        if (!m_tools.tcp(host, port)) {
            m_error = trText("Cannot connect: port %1 on %2 is closed.").arg(port).arg(host);
            m_notice.clear();
            emit messageChanged();
            return;
        }
        launchConnection(clean, freerdp);
        return;
    }

    // Real path: probe the port without blocking the GUI, then launch.
    m_pendingLaunch = clean;
    m_pendingFreerdp = freerdp;
    m_pendingHost = host;
    m_pendingPort = port;
    m_tcpSettled = false;
    m_socket.abort();
    m_socket.connectToHost(host, quint16(port));
    m_tcpTimeout.start();
}

void Rdp::launchConnection(const RdpConnection &connection, const QString &freerdp)
{
    QString detail;
    const bool ok = m_tools.launch ? m_tools.launch(connection, &detail)
                                   : launchFreerdp(connection, freerdp, &detail);
    if (!ok) {
        m_error = detail.isEmpty() ? trText("Could not open FreeRDP.")
                                   : trText("Could not open FreeRDP: %1").arg(detail);
        m_notice.clear();
    } else {
        m_error.clear();
        m_notice = trText("Opening FreeRDP.");
    }
    emit messageChanged();
}

void Rdp::install()
{
    if (m_installing)
        return;
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        m_error = trText("pkexec is not installed.");
        m_notice.clear();
        emit messageChanged();
        return;
    }
    m_installing = true;
    m_error.clear();
    m_notice.clear();
    emit busyChanged();
    emit messageChanged();
    // One elevated pacman; the desktop asks for an administrator once.
    m_install.start(pkexec, {QStringLiteral("--"), QStringLiteral("pacman"), QStringLiteral("-Sy"),
                             QStringLiteral("--noconfirm"), QStringLiteral("freerdp")});
    m_installTimeout.start();
}
