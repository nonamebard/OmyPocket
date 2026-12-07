#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariant>
#include <QVector>

#include <functional>

// One wired or wireless interface on this computer. `kind` is "wired" or
// "wireless". Address, mask, and gateway are IPv4 and may be empty.
struct Nic {
    QString name;
    QString kind;
    QString address;
    QString mask;
    QString gateway;
};

// A row the platform reported, before virtual interfaces are dropped.
struct RawNic {
    QString name;
    int type = 0;
    QString address;
    QString mask;
};

// Why a static address was refused before any command ran.
enum class AddressFault {
    Ok,
    Empty,
    BadAddress,
    BadMask,
    BadGateway,
    NotHost,
    OffSubnet,
    Same
};

struct NetStep {
    QString program;
    QStringList arguments;
    bool elevated = false;
};

// `privilege` means the plan needs an administrator and no prompt tool exists,
// so the steps are empty and nothing should be run.
struct ApplyPlan {
    QVector<NetStep> steps;
    bool privilege = false;
};

struct PingReport {
    bool reached = false;
    QString milliseconds;
};

struct NetBins {
    QString nmcli;
    QString ip;
    QString pkexec;
    QString shell;
    QString ping;
    // True only when this process is already root. Tests leave it false so the
    // administrator path does not depend on who runs them.
    bool root = false;
};

// Test stand-in for a command. The real app leaves this empty and uses QProcess.
using NetRunner = std::function<void(const QString &program, const QStringList &arguments, int *code, QString *output, QString *error)>;
using NicSource = std::function<QVector<Nic>()>;

QString nicKind(const QString &name, int type);
bool validInterfaceName(const QString &name);
int prefixLength(const QString &mask);
AddressFault checkAddress(const QString &address, const QString &mask, const QString &gateway);
QString defaultGateway(const QString &routeTable, const QString &iface);
QVector<Nic> describeNics(const QVector<RawNic> &raw, const QString &routeTable);
QVector<Nic> readSystemNics();
PingReport parsePing(int exitCode, const QString &output);
bool permissionDenied(int code, const QString &output, bool pkexec);

ApplyPlan planNmcliModify(const QString &nmcli, const QString &connection, const QString &address, int prefix,
                          const QString &gateway);
ApplyPlan planNmcliAdd(const QString &nmcli, const QString &iface, const QString &address, int prefix,
                       const QString &gateway);
ApplyPlan planIp(const QString &ip, const QString &pkexec, const QString &shell, bool root, const QString &iface,
                 const QString &address, int prefix, const QString &gateway);

// Static IPv4 for this computer. Kept apart from the phone so an address
// change cannot disturb adb.
class Link : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList interfaces READ interfaces NOTIFY interfacesChanged)
    Q_PROPERTY(int index READ index WRITE setIndex NOTIFY selectionChanged)
    Q_PROPERTY(QString address READ address WRITE setAddress NOTIFY selectionChanged)
    Q_PROPERTY(QString mask READ mask WRITE setMask NOTIFY selectionChanged)
    Q_PROPERTY(QString gateway READ gateway WRITE setGateway NOTIFY selectionChanged)
    Q_PROPERTY(QString pingAddress READ pingAddress WRITE setPingAddress NOTIFY pingAddressChanged)
    Q_PROPERTY(QString addressError READ addressError NOTIFY messageChanged)
    Q_PROPERTY(QString addressNotice READ addressNotice NOTIFY messageChanged)
    Q_PROPERTY(QString pingError READ pingError NOTIFY messageChanged)
    Q_PROPERTY(QString pingNotice READ pingNotice NOTIFY messageChanged)
    Q_PROPERTY(bool applying READ applying NOTIFY busyChanged)
    Q_PROPERTY(bool pinging READ pinging NOTIFY busyChanged)

public:
    explicit Link(QObject *parent = nullptr);
    Link(NetBins bins, NetRunner runner, NicSource source, QObject *parent = nullptr);
    ~Link() override;

    QVariantList interfaces() const;
    int index() const { return m_index; }
    QString address() const { return m_address; }
    QString mask() const { return m_mask; }
    QString gateway() const { return m_gateway; }
    QString pingAddress() const { return m_pingAddress; }
    QString addressError() const;
    QString addressNotice() const;
    QString pingError() const;
    QString pingNotice() const;
    bool applying() const { return m_applying; }
    bool pinging() const { return m_pinging; }

    void setIndex(int index);
    void setAddress(const QString &address);
    void setMask(const QString &mask);
    void setGateway(const QString &gateway);
    void setPingAddress(const QString &address);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void apply();
    Q_INVOKABLE void ping();
    void retranslate();

signals:
    void interfacesChanged();
    void selectionChanged();
    void pingAddressChanged();
    void messageChanged();
    void busyChanged();

private:
    enum class Fault {
        None,
        Empty,
        BadAddress,
        BadMask,
        BadGateway,
        NotHost,
        OffSubnet,
        Same,
        NoInterface,
        NoTool,
        NeedPermission,
        ApplyFailed,
        JoinFirst,
        TimedOut
    };
    enum class PingFault { None, Empty, BadAddress, NoPing, NoReply };
    enum class Phase { Query, Plan };

    struct Pending {
        QString name;
        QString kind;
        QString address;
        QString gateway;
        int prefix = -1;
    };

    void copyFromSelection();
    void clearAddressOutcome();
    void clearPingOutcome();
    QString currentName() const;
    void startApply(const QString &program, const QStringList &arguments);
    void startPing(const QString &program, const QStringList &arguments);
    void handleApply(int code, QProcess::ExitStatus status, const QString &output, const QString &error);
    void handleQuery(int code, const QString &output, const QString &error);
    void handlePing(int code, const QString &output, const QString &error);
    void beginIp();
    void runStep();
    void succeedAddress();
    void failAddress(Fault fault, const QString &detail = {});
    void failPing(PingFault fault);
    static Fault faultFor(AddressFault fault);

    NetBins m_bins;
    NetRunner m_runner;
    NicSource m_source;
    QVector<Nic> m_nics;
    int m_index = -1;
    QString m_address;
    QString m_mask;
    QString m_gateway;
    QString m_pingAddress;
    Fault m_addressFault = Fault::None;
    QString m_addressDetail;
    bool m_addressSet = false;
    bool m_applying = false;
    PingFault m_pingFault = PingFault::None;
    bool m_pingReached = false;
    QString m_pingLatency;
    bool m_pinging = false;
    Pending m_pending;
    Phase m_phase = Phase::Query;
    QVector<NetStep> m_queue;
    int m_step = 0;
    bool m_stepElevated = false;
    bool m_applyTimedOut = false;
    bool m_pingTimedOut = false;
    QProcess m_applyProc;
    QProcess m_pingProc;
    QTimer m_applyTimeout;
    QTimer m_pingTimeout;
};
