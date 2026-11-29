#pragma once

#include "phone.h"

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTcpSocket>
#include <QTimer>
#include <QVector>

#include <functional>

struct Tools {
    QString adb;
    QString ssh = QStringLiteral("ssh");
    // When set, connect calls this instead of opening a terminal. Tests use it.
    std::function<bool(const QString &ssh, const QStringList &arguments, QString *error)> launch;
    // When set, the USB forward is this call instead of adb. Tests use it.
    std::function<bool(const QString &serial, int port, QString *error)> forward;
    // When set, the Wi-Fi probe is this call instead of a real TCP connect.
    std::function<bool(const QString &host, int port)> tcp;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString user READ user WRITE setUser NOTIFY phoneChanged)
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY phoneChanged)
    Q_PROPERTY(QString identity READ identity WRITE setIdentity NOTIFY phoneChanged)
    Q_PROPERTY(QString portText READ portText NOTIFY phoneChanged)
    Q_PROPERTY(QString resolvedKey READ resolvedKey NOTIFY phoneChanged)
    Q_PROPERTY(QString route READ route NOTIFY reachChanged)
    Q_PROPERTY(QString routeName READ routeName NOTIFY reachChanged)
    Q_PROPERTY(QString usbState READ usbState NOTIFY reachChanged)
    Q_PROPERTY(QString wifiState READ wifiState NOTIFY reachChanged)
    Q_PROPERTY(QString usbCaption READ usbCaptionText NOTIFY reachChanged)
    Q_PROPERTY(QString wifiCaption READ wifiCaptionText NOTIFY reachChanged)
    Q_PROPERTY(QString endpoint READ endpoint NOTIFY phoneChanged)
    Q_PROPERTY(QString command READ command NOTIFY phoneChanged)
    Q_PROPERTY(QString error READ error NOTIFY messageChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY messageChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)

public:
    explicit Backend(const QString &configPath, const QString &sshDirectory = {}, Tools tools = {},
                     bool probe = true, QObject *parent = nullptr);

    QString user() const { return m_phone.user; }
    QString host() const { return m_phone.host; }
    QString identity() const { return m_phone.identity; }
    QString portText() const { return QString::number(m_phone.port); }
    QString resolvedKey() const;
    QString route() const { return chooseRoute(m_phone, m_reach); }
    QString routeName() const;
    QString usbState() const { return m_reach.usb.state; }
    QString wifiState() const { return m_reach.wifi; }
    QString usbCaptionText() const { return usbCaption(m_reach.usb); }
    QString wifiCaptionText() const { return wifiCaption(m_reach.wifi); }
    QString endpoint() const;
    QString command() const;
    QString error() const;
    QString notice() const;
    bool busy() const { return m_busy; }
    bool canUndo() const { return m_history.size() >= 2; }
    bool canRedo() const { return !m_future.isEmpty(); }

    void setUser(const QString &user);
    void setHost(const QString &host);
    void setIdentity(const QString &identity);
    Q_INVOKABLE void setPortText(const QString &text);
    Q_INVOKABLE void connectAuto();
    Q_INVOKABLE void connectUsb();
    Q_INVOKABLE void connectWifi();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void copyCommand();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // The screenshot harness and tests park a known reach instead of probing.
    void setReach(const Reach &reach);
    void retranslate();
    ~Backend() override;

signals:
    void phoneChanged();
    void reachChanged();
    void messageChanged();
    void busyChanged();
    void historyChanged();

private:
    void touch(const Phone &next);
    void persist();
    void startConnect(const QString &forced);
    void beginForward(const QString &route);
    void finishConnect(const QString &route);
    void finishProbe();
    void setBlock(Block block, const QString &detail = {});
    QString resolvedAdb() const;
    QString absoluteKey() const;

    QString m_configPath;
    QString m_sshDirectory;
    Tools m_tools;
    bool m_probe = true;
    Phone m_phone;
    Reach m_reach;
    bool m_haveReach = false;
    Block m_error = Block::None;
    QString m_errorDetail;
    enum class Note { None, Copied, Opening } m_note = Note::None;
    bool m_busy = false;
    QVector<Phone> m_history;
    QVector<Phone> m_future;
    QElapsedTimer m_burst;
    bool m_bursting = false;

    QProcess m_adb;
    QProcess m_forward;
    QTcpSocket m_socket;
    QTimer m_poll;
    QTimer m_adbTimeout;
    QTimer m_tcpTimeout;
    QTimer m_forwardTimeout;
    bool m_checking = false;
    bool m_usbDone = false;
    bool m_wifiDone = false;
    bool m_tcpSettled = false;
    UsbProbe m_pendingUsb;
    QString m_pendingWifi;
    QString m_afterProbe;
};
