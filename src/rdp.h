#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTcpSocket>
#include <QTimer>
#include <QVariantList>
#include <QVector>

#include <functional>

// One saved RDP connection. Empty name means "not named yet"; the
// server is the only field that must be set before connecting.
struct RdpConnection {
    QString name;
    QString server;     // host, or host:port
    QString username;
    QString domain;
    QString password;
    QString geometry;   // WxH; empty leaves FreeRDP's default
    bool fullscreen = false;
    QString keyboard;

    bool operator==(const RdpConnection &other) const
    {
        return name == other.name && server == other.server && username == other.username
            && domain == other.domain && password == other.password && geometry == other.geometry
            && fullscreen == other.fullscreen && keyboard == other.keyboard;
    }
};

// FreeRDP's presence: checking, ready, missing. The client is FreeRDP
// (xfreerdp3/wlfreerdp3), which speaks the NLA/CredSSP authentication that
// modern servers require.
QString findFreerdp();
bool validRdpServer(const QString &server);
bool validRdpGeometry(const QString &geometry);
RdpConnection normalizeConnection(const RdpConnection &raw);
QStringList freerdpArguments(const RdpConnection &connection);

// Splits "host", "host:port", or "[addr]:port" into the host (brackets
// stripped) and the port, defaulting to 3389. Returns false for an empty host.
bool splitRdpServer(const QString &server, QString *host, int *port);

// The saved connections are one encrypted file shared by the app and the bar
// plugin, in the Omarchy shell's settings directory. The app owns the key
// (derived from the machine id) and encrypts with AES-256-GCM.
QString rdpConfigPath();
bool saveConnections(const QString &path, const QVector<RdpConnection> &list, QString *error);
QVector<RdpConnection> loadConnections(const QString &path);
QByteArray connectionsToJson(const QVector<RdpConnection> &list);
QVector<RdpConnection> connectionsFromJson(const QByteArray &body);
void migrateLegacyRdpConfig();

// Opens FreeRDP for one connection. A password is passed on the command line
// and the client opens straight away; an empty password makes it prompt,
// which needs a terminal, so it is opened through one.
bool launchFreerdp(const RdpConnection &connection, const QString &freerdp, QString *error);

// Installs the bundled imine.rdp bar plugin into the user's Omarchy plugin
// directory so the bar shows an RDP launcher. No-op when the installed copy is
// already at the bundled version. `source` is a directory (a qrc prefix or a
// filesystem path) holding the plugin's files.
bool installRdpBarPlugin(const QString &source, const QString &targetDir, QString *error);
QString rdpBarPluginTargetDir();

// Test stand-ins. The real app leaves these empty and uses the system.
struct RdpTools {
    QString freerdp;    // empty = resolve from PATH (honouring OMYPOCKET_FREERDP)
    std::function<bool(const RdpConnection &, QString *)> launch;
    std::function<bool(const QString &host, int port)> tcp; // port probe stand-in
};

class Rdp : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList connections READ connections NOTIFY connectionsChanged)
    Q_PROPERTY(int index READ index NOTIFY selectionChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY draftChanged)
    Q_PROPERTY(QString server READ server WRITE setServer NOTIFY draftChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY draftChanged)
    Q_PROPERTY(QString domain READ domain WRITE setDomain NOTIFY draftChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY draftChanged)
    Q_PROPERTY(QString geometry READ geometry WRITE setGeometry NOTIFY draftChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen WRITE setFullscreen NOTIFY draftChanged)
    Q_PROPERTY(QString keyboard READ keyboard WRITE setKeyboard NOTIFY draftChanged)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY messageChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY messageChanged)
    Q_PROPERTY(bool installing READ installing NOTIFY busyChanged)
    Q_PROPERTY(bool canConnect READ canConnect NOTIFY draftChanged)

public:
    explicit Rdp(const QString &configPath, RdpTools tools = {}, bool probe = true, QObject *parent = nullptr);
    ~Rdp() override;

    QVariantList connections() const;
    int index() const { return m_index; }
    QString name() const { return m_draft.name; }
    QString server() const { return m_draft.server; }
    QString username() const { return m_draft.username; }
    QString domain() const { return m_draft.domain; }
    QString password() const { return m_draft.password; }
    QString geometry() const { return m_draft.geometry; }
    bool fullscreen() const { return m_draft.fullscreen; }
    QString keyboard() const { return m_draft.keyboard; }
    QString state() const { return m_state; }
    QString error() const { return m_error; }
    QString notice() const { return m_notice; }
    bool installing() const { return m_installing; }
    bool canConnect() const { return validRdpServer(m_draft.server); }

    void setName(const QString &name);
    void setServer(const QString &server);
    void setUsername(const QString &username);
    void setDomain(const QString &domain);
    void setPassword(const QString &password);
    void setGeometry(const QString &geometry);
    void setFullscreen(bool fullscreen);
    void setKeyboard(const QString &keyboard);

    Q_INVOKABLE void select(int index);
    Q_INVOKABLE void newConnection();
    Q_INVOKABLE void save();
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void connectNow();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void install();
    void retranslate();

signals:
    void connectionsChanged();
    void selectionChanged();
    void draftChanged();
    void stateChanged();
    void messageChanged();
    void busyChanged();

private:
    void persist();
    void setState(const QString &state);
    QString resolvedFreerdp() const;
    void launchConnection(const RdpConnection &connection, const QString &freerdp);

    QString m_configPath;
    RdpTools m_tools;
    bool m_probe = true;
    QVector<RdpConnection> m_connections;
    int m_index = -1;
    RdpConnection m_draft;
    QString m_state = QStringLiteral("checking");
    QString m_error;
    QString m_notice;
    bool m_installing = false;
    QProcess m_install;
    QTimer m_installTimeout;
    // Pre-flight port probe so a closed port is reported in the GUI instead of
    // launching FreeRDP into a silent failure.
    QTcpSocket m_socket;
    QTimer m_tcpTimeout;
    RdpConnection m_pendingLaunch;
    QString m_pendingFreerdp;
    QString m_pendingHost;
    int m_pendingPort = 3389;
    bool m_tcpSettled = false;
};
