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

// One saved VNC connection. The server is a host or host:port (default 5900,
// VNC display 0). The password is obscured into a VNC password file at launch
// time, never passed on the command line.
struct VncConnection {
    QString name;
    QString server;
    QString password;
    QString geometry;   // WxH; empty leaves the viewer's default
    bool fullscreen = false;
    QString cert;       // file name under the cert directory, or empty

    bool operator==(const VncConnection &other) const
    {
        return name == other.name && server == other.server && password == other.password
            && geometry == other.geometry && fullscreen == other.fullscreen && cert == other.cert;
    }
};

QString findVncviewer();
bool validVncServer(const QString &server);
bool validVncGeometry(const QString &geometry);
VncConnection normalizeVncConnection(const VncConnection &raw);
QStringList vncArguments(const VncConnection &connection);

// The full vncviewer argument list: vncArguments() plus -PasswordFile <path>
// (when a password file is given) and the target host::port. Exposed so the
// flag/value ordering is testable and can't silently break.
QStringList vncLaunchArguments(const VncConnection &connection, const QString &passwdFile);

// Splits "host", "host:port" into host and port, defaulting to 5900.
bool splitVncServer(const QString &server, QString *host, int *port);

// The saved connections are one encrypted file shared by the app and the bar
// plugin, in the Omarchy shell's settings directory, beside rdp.json.
QString vncConfigPath();
bool saveVncConnections(const QString &path, const QVector<VncConnection> &list, QString *error);
QVector<VncConnection> loadVncConnections(const QString &path);
QByteArray vncConnectionsToJson(const QVector<VncConnection> &list);
QVector<VncConnection> vncConnectionsFromJson(const QByteArray &body);

// Opens vncviewer for one connection. A password is written to an obfuscated
// VNC password file and passed with -PasswordFile; an empty password lets the
// viewer prompt.
bool launchVncviewer(const VncConnection &connection, const QString &vncviewer, QString *error);

// The TLS certificates the VNC tab imports/exports, in ~/.config/omypocket/certs.
QString vncCertDir();
QStringList listCertificates();
bool importCertificate(const QString &sourcePath, QString *error);
bool exportCertificate(const QString &fileName, const QString &destPath, QString *error);

// Test stand-ins.
struct VncTools {
    QString vncviewer;  // empty = resolve from PATH (honouring OMYPOCKET_VNCVIEWER)
    std::function<bool(const VncConnection &, QString *)> launch;
    std::function<bool(const QString &host, int port)> tcp;
};

class Vnc : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList connections READ connections NOTIFY connectionsChanged)
    Q_PROPERTY(int index READ index NOTIFY selectionChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY draftChanged)
    Q_PROPERTY(QString server READ server WRITE setServer NOTIFY draftChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY draftChanged)
    Q_PROPERTY(QString geometry READ geometry WRITE setGeometry NOTIFY draftChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen WRITE setFullscreen NOTIFY draftChanged)
    Q_PROPERTY(QString cert READ cert WRITE setCert NOTIFY draftChanged)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY messageChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY messageChanged)
    Q_PROPERTY(bool installing READ installing NOTIFY busyChanged)
    Q_PROPERTY(bool canConnect READ canConnect NOTIFY draftChanged)
    Q_PROPERTY(QVariantList certificates READ certificates NOTIFY certificatesChanged)

public:
    explicit Vnc(const QString &configPath, VncTools tools = {}, bool probe = true, QObject *parent = nullptr);
    ~Vnc() override;

    QVariantList connections() const;
    int index() const { return m_index; }
    QString name() const { return m_draft.name; }
    QString server() const { return m_draft.server; }
    QString password() const { return m_draft.password; }
    QString geometry() const { return m_draft.geometry; }
    bool fullscreen() const { return m_draft.fullscreen; }
    QString cert() const { return m_draft.cert; }
    QString state() const { return m_state; }
    QString error() const { return m_error; }
    QString notice() const { return m_notice; }
    bool installing() const { return m_installing; }
    bool canConnect() const { return validVncServer(m_draft.server); }
    QVariantList certificates() const;

    void setName(const QString &name);
    void setServer(const QString &server);
    void setPassword(const QString &password);
    void setGeometry(const QString &geometry);
    void setFullscreen(bool fullscreen);
    void setCert(const QString &cert);

    Q_INVOKABLE void select(int index);
    Q_INVOKABLE void newConnection();
    Q_INVOKABLE void save();
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void connectNow();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void install();
    Q_INVOKABLE void importCertificate(const QString &sourcePath);
    Q_INVOKABLE void exportCertificate(const QString &fileName, const QString &destPath);
    void retranslate();

signals:
    void connectionsChanged();
    void selectionChanged();
    void draftChanged();
    void stateChanged();
    void messageChanged();
    void busyChanged();
    void certificatesChanged();

private:
    void persist();
    void setState(const QString &state);
    QString resolvedVncviewer() const;
    void launchConnection(const VncConnection &connection, const QString &vncviewer);
    void refreshCertificates();

    QString m_configPath;
    VncTools m_tools;
    bool m_probe = true;
    QVector<VncConnection> m_connections;
    int m_index = -1;
    VncConnection m_draft;
    QString m_state = QStringLiteral("checking");
    QString m_error;
    QString m_notice;
    bool m_installing = false;
    QProcess m_install;
    QTimer m_installTimeout;
    // Pre-flight port probe, like the RDP page's.
    QTcpSocket m_socket;
    QTimer m_tcpTimeout;
    VncConnection m_pendingLaunch;
    QString m_pendingVncviewer;
    QString m_pendingHost;
    int m_pendingPort = 5900;
    bool m_tcpSettled = false;
};
