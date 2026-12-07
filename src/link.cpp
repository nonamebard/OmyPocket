#include "link.h"

#include "phone.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QStandardPaths>

#include <unistd.h>

#include <algorithm>

namespace {
bool isVirtualName(const QString &name)
{
    // Tunnels, bridges, and container links are not the wired or wireless
    // port the address form is about.
    static const char *prefixes[] = {"docker", "veth", "br-", "virbr", "vnet", "tun", "tap", "wg", "dummy", "bond",
                                     "sit", "gre", "ifb", "teql", "tailscale", "zt", "vboxnet", "vmnet", "cni",
                                     "flannel", "cali", "lxc", "lxd", "podman", "ip6", "team", "nm-"};
    for (const char *prefix : prefixes)
        if (name.startsWith(QLatin1String(prefix)))
            return true;
    return false;
}

bool parseIpv4(const QString &text, quint32 *out)
{
    const QStringList parts = text.trimmed().split(QLatin1Char('.'));
    if (parts.size() != 4)
        return false;
    quint32 value = 0;
    for (const QString &part : parts) {
        if (part.isEmpty() || part.size() > 3)
            return false;
        if (part.size() > 1 && part.at(0) == QLatin1Char('0'))
            return false;
        bool ok = false;
        const int octet = part.toInt(&ok);
        if (!ok || octet < 0 || octet > 255)
            return false;
        value = (value << 8) | quint32(octet);
    }
    if (out)
        *out = value;
    return true;
}

int prefixOf(quint32 mask)
{
    int ones = 0;
    bool zero = false;
    for (int bit = 31; bit >= 0; --bit) {
        const bool on = (mask & (quint32(1) << bit)) != 0;
        if (on) {
            if (zero)
                return -1;
            ++ones;
        } else {
            zero = true;
        }
    }
    if (ones < 1 || ones > 30)
        return -1;
    return ones;
}

bool usableHost(quint32 ip, quint32 mask)
{
    const quint32 first = ip >> 24;
    if (first == 0 || first == 127 || first >= 224)
        return false;
    const quint32 network = ip & mask;
    const quint32 broadcast = network | ~mask;
    return ip != network && ip != broadcast;
}

QString hexLeIpv4(const QString &hex)
{
    if (hex.size() != 8)
        return {};
    bool ok = false;
    const quint32 value = hex.toUInt(&ok, 16);
    if (!ok)
        return {};
    return QString::number(value & 0xff) + QLatin1Char('.') + QString::number((value >> 8) & 0xff) + QLatin1Char('.')
        + QString::number((value >> 16) & 0xff) + QLatin1Char('.') + QString::number((value >> 24) & 0xff);
}

QString cidr(const QString &address, int prefix)
{
    return address + QLatin1Char('/') + QString::number(prefix);
}

QString detailFrom(const QString &output, const QString &error)
{
    QString detail = error.trimmed().isEmpty() ? output.trimmed() : error.trimmed();
    detail = detail.simplified();
    if (detail.size() > 400)
        detail.resize(400);
    return detail;
}

bool nmUnavailable(const QString &text)
{
    const QString lower = text.toLower();
    return lower.contains(QLatin1String("not running")) || lower.contains(QLatin1String("not managed"))
        || lower.contains(QLatin1String("could not create nmclient"))
        || lower.contains(QLatin1String("failed to connect"));
}

QString firstLine(const QString &output)
{
    const QString line = output.trimmed().section(QLatin1Char('\n'), 0, 0).trimmed();
    if (line.isEmpty() || line == QLatin1String("--"))
        return {};
    return line;
}

NetBins discoverBins()
{
    NetBins bins;
    bins.nmcli = QStandardPaths::findExecutable(QStringLiteral("nmcli"));
    bins.ip = QStandardPaths::findExecutable(QStringLiteral("ip"));
    if (bins.ip.isEmpty()) {
        for (const char *path : {"/usr/sbin/ip", "/sbin/ip", "/usr/bin/ip"}) {
            if (QFileInfo::exists(QString::fromLatin1(path))) {
                bins.ip = QString::fromLatin1(path);
                break;
            }
        }
    }
    bins.pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    bins.ping = QStandardPaths::findExecutable(QStringLiteral("ping"));
    bins.shell = QFileInfo::exists(QStringLiteral("/bin/sh")) ? QStringLiteral("/bin/sh")
                                                              : QStandardPaths::findExecutable(QStringLiteral("sh"));
    bins.root = ::geteuid() == 0;
    return bins;
}
}

QString nicKind(const QString &name, int type)
{
    if (name.isEmpty() || name == QLatin1String("lo") || isVirtualName(name))
        return {};
    if (type == int(QNetworkInterface::Virtual) || type == int(QNetworkInterface::Loopback))
        return {};
    const bool wireless = type == int(QNetworkInterface::Wifi) || name.startsWith(QLatin1String("wl"));
    if (wireless)
        return QStringLiteral("wireless");
    const bool wired = type == int(QNetworkInterface::Ethernet) || name.startsWith(QLatin1String("eth"))
        || name.startsWith(QLatin1String("en")) || name.startsWith(QLatin1String("em"));
    if (wired)
        return QStringLiteral("wired");
    return {};
}

bool validInterfaceName(const QString &name)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z][A-Za-z0-9_.:-]{0,14}$"));
    return pattern.match(name).hasMatch();
}

int prefixLength(const QString &mask)
{
    quint32 bits = 0;
    if (!parseIpv4(mask, &bits))
        return -1;
    return prefixOf(bits);
}

AddressFault checkAddress(const QString &address, const QString &mask, const QString &gateway)
{
    if (address.trimmed().isEmpty() || mask.trimmed().isEmpty() || gateway.trimmed().isEmpty())
        return AddressFault::Empty;
    quint32 ip = 0;
    quint32 bits = 0;
    quint32 gw = 0;
    if (!parseIpv4(address, &ip))
        return AddressFault::BadAddress;
    if (!parseIpv4(mask, &bits) || prefixOf(bits) < 0)
        return AddressFault::BadMask;
    if (!usableHost(ip, bits))
        return AddressFault::NotHost;
    if (!parseIpv4(gateway, &gw) || !usableHost(gw, bits))
        return AddressFault::BadGateway;
    if (gw == ip)
        return AddressFault::Same;
    if ((ip & bits) != (gw & bits))
        return AddressFault::OffSubnet;
    return AddressFault::Ok;
}

QString defaultGateway(const QString &routeTable, const QString &iface)
{
    QString best;
    int bestMetric = 0;
    bool have = false;
    for (const QString &line : routeTable.split(QLatin1Char('\n'))) {
        const QStringList fields = line.trimmed().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (fields.size() < 7)
            continue;
        if (fields.at(0) != iface || fields.at(1) != QLatin1String("00000000"))
            continue;
        if (fields.at(2) == QLatin1String("00000000"))
            continue;
        const QString gateway = hexLeIpv4(fields.at(2));
        if (gateway.isEmpty())
            continue;
        bool ok = false;
        const int metric = fields.at(6).toInt(&ok);
        if (!ok)
            continue;
        if (!have || metric < bestMetric) {
            have = true;
            bestMetric = metric;
            best = gateway;
        }
    }
    return best;
}

QVector<Nic> describeNics(const QVector<RawNic> &raw, const QString &routeTable)
{
    QVector<Nic> nics;
    for (const RawNic &item : raw) {
        const QString kind = nicKind(item.name, item.type);
        if (kind.isEmpty())
            continue;
        Nic nic;
        nic.name = item.name;
        nic.kind = kind;
        nic.address = item.address;
        nic.mask = item.mask;
        nic.gateway = defaultGateway(routeTable, item.name);
        nics.append(nic);
    }
    std::sort(nics.begin(), nics.end(), [](const Nic &a, const Nic &b) {
        if (a.kind != b.kind)
            return a.kind == QLatin1String("wired");
        return a.name < b.name;
    });
    return nics;
}

QVector<Nic> readSystemNics()
{
    QVector<RawNic> raw;
    const auto all = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : all) {
        RawNic item;
        item.name = iface.name();
        item.type = int(iface.type());
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            const QString ip = entry.ip().toString();
            // Prefer a real address over a link-local one when both are present.
            const bool linkLocal = item.address.startsWith(QLatin1String("169.254."));
            if (item.address.isEmpty() || (linkLocal && !ip.startsWith(QLatin1String("169.254.")))) {
                item.address = ip;
                item.mask = entry.netmask().toString();
            }
        }
        raw.append(item);
    }
    QFile routes(QStringLiteral("/proc/net/route"));
    QString table;
    if (routes.open(QIODevice::ReadOnly))
        table = QString::fromUtf8(routes.readAll());
    return describeNics(raw, table);
}

PingReport parsePing(int exitCode, const QString &output)
{
    PingReport report;
    static const QRegularExpression time(QStringLiteral("time[=<]\\s*([0-9]+(?:[.,][0-9]+)?)\\s*ms"),
                                         QRegularExpression::CaseInsensitiveOption);
    const auto match = time.match(output);
    if (match.hasMatch()) {
        report.reached = true;
        const QString number = match.captured(1).replace(QLatin1Char(','), QLatin1Char('.'));
        report.milliseconds = match.captured(0).contains(QLatin1Char('<')) ? QStringLiteral("<") + number : number;
        return report;
    }
    const bool lost = output.contains(QStringLiteral("0 received")) || output.contains(QStringLiteral("100% packet loss"));
    report.reached = exitCode == 0 && !lost && output.contains(QStringLiteral("received"));
    return report;
}

bool permissionDenied(int code, const QString &output, bool pkexec)
{
    const QString lower = output.toLower();
    if (lower.contains(QLatin1String("no such file")) || lower.contains(QLatin1String("not found")))
        return false;
    if (pkexec && (code == 126 || code == 127))
        return true;
    return lower.contains(QLatin1String("not authorized")) || lower.contains(QLatin1String("insufficient privileg"))
        || lower.contains(QLatin1String("permission denied")) || lower.contains(QLatin1String("not permitted"))
        || lower.contains(QLatin1String("interactive authentication"))
        || lower.contains(QLatin1String("authorization required"))
        || lower.contains(QLatin1String("authentication required")) || lower.contains(QLatin1String("polkit"));
}

ApplyPlan planNmcliModify(const QString &nmcli, const QString &connection, const QString &address, int prefix,
                          const QString &gateway)
{
    // modify stores the profile. up applies it now. NetworkManager asks
    // PolicyKit itself when the session is not allowed to change links.
    ApplyPlan plan;
    const QString spec = cidr(address, prefix);
    plan.steps.append({nmcli,
                       {QStringLiteral("connection"), QStringLiteral("modify"), connection, QStringLiteral("ipv4.method"),
                        QStringLiteral("manual"), QStringLiteral("ipv4.addresses"), spec, QStringLiteral("ipv4.gateway"),
                        gateway},
                       false});
    plan.steps.append({nmcli, {QStringLiteral("connection"), QStringLiteral("up"), connection}, false});
    return plan;
}

ApplyPlan planNmcliAdd(const QString &nmcli, const QString &iface, const QString &address, int prefix,
                       const QString &gateway)
{
    ApplyPlan plan;
    const QString profile = QStringLiteral("pocket-") + iface;
    const QString spec = cidr(address, prefix);
    plan.steps.append({nmcli,
                       {QStringLiteral("connection"), QStringLiteral("add"), QStringLiteral("type"),
                        QStringLiteral("ethernet"), QStringLiteral("ifname"), iface, QStringLiteral("con-name"), profile,
                        QStringLiteral("ipv4.method"), QStringLiteral("manual"), QStringLiteral("ipv4.addresses"), spec,
                        QStringLiteral("ipv4.gateway"), gateway},
                       false});
    plan.steps.append({nmcli, {QStringLiteral("connection"), QStringLiteral("up"), profile}, false});
    return plan;
}

ApplyPlan planIp(const QString &ip, const QString &pkexec, const QString &shell, bool root, const QString &iface,
                 const QString &address, int prefix, const QString &gateway)
{
    ApplyPlan plan;
    if (!validInterfaceName(iface))
        return plan;
    const QString spec = cidr(address, prefix);
    if (root) {
        plan.steps.append({ip, {QStringLiteral("-4"), QStringLiteral("addr"), QStringLiteral("flush"), QStringLiteral("dev"), iface}, false});
        plan.steps.append({ip, {QStringLiteral("addr"), QStringLiteral("add"), spec, QStringLiteral("dev"), iface}, false});
        plan.steps.append({ip, {QStringLiteral("link"), QStringLiteral("set"), QStringLiteral("dev"), iface, QStringLiteral("up")}, false});
        plan.steps.append({ip,
                           {QStringLiteral("route"), QStringLiteral("replace"), QStringLiteral("default"), QStringLiteral("via"),
                            gateway, QStringLiteral("dev"), iface},
                           false});
        return plan;
    }
    // One pkexec, so the desktop asks for an administrator once. The pieces
    // are validated and quoted; this is the only shell in the path.
    if (pkexec.isEmpty() || shell.isEmpty()) {
        plan.privilege = true;
        return plan;
    }
    const QString script = shellQuote(ip) + QStringLiteral(" -4 addr flush dev ") + shellQuote(iface)
        + QStringLiteral(" && ") + shellQuote(ip) + QStringLiteral(" addr add ") + shellQuote(spec)
        + QStringLiteral(" dev ") + shellQuote(iface) + QStringLiteral(" && ") + shellQuote(ip)
        + QStringLiteral(" link set dev ") + shellQuote(iface) + QStringLiteral(" up && ") + shellQuote(ip)
        + QStringLiteral(" route replace default via ") + shellQuote(gateway) + QStringLiteral(" dev ")
        + shellQuote(iface);
    plan.steps.append({pkexec, {QStringLiteral("--"), shell, QStringLiteral("-c"), script}, true});
    return plan;
}

Link::Link(QObject *parent)
    : Link(discoverBins(), {}, {}, parent)
{
}

Link::Link(NetBins bins, NetRunner runner, NicSource source, QObject *parent)
    : QObject(parent),
      m_bins(std::move(bins)),
      m_runner(std::move(runner)),
      m_source(std::move(source))
{
    m_applyTimeout.setSingleShot(true);
    m_applyTimeout.setInterval(180000);
    m_pingTimeout.setSingleShot(true);
    m_pingTimeout.setInterval(5000);
    connect(&m_applyTimeout, &QTimer::timeout, this, [this] {
        m_applyTimedOut = true;
        if (m_applyProc.state() != QProcess::NotRunning)
            m_applyProc.kill();
        else
            failAddress(Fault::TimedOut);
    });
    connect(&m_pingTimeout, &QTimer::timeout, this, [this] {
        m_pingTimedOut = true;
        if (m_pingProc.state() != QProcess::NotRunning)
            m_pingProc.kill();
        else
            failPing(PingFault::NoReply);
    });
    connect(&m_applyProc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_applying)
            return;
        m_applyTimeout.stop();
        failAddress(Fault::ApplyFailed, m_applyProc.errorString());
    });
    connect(&m_pingProc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_pinging)
            return;
        m_pingTimeout.stop();
        failPing(PingFault::NoPing);
    });
    connect(&m_applyProc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_applyTimeout.stop();
        if (m_applyTimedOut) {
            m_applyTimedOut = false;
            failAddress(Fault::TimedOut);
            return;
        }
        handleApply(code, status, QString::fromUtf8(m_applyProc.readAllStandardOutput()),
                    QString::fromUtf8(m_applyProc.readAllStandardError()));
    });
    connect(&m_pingProc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        m_pingTimeout.stop();
        handlePing(code, QString::fromUtf8(m_pingProc.readAllStandardOutput()),
                   QString::fromUtf8(m_pingProc.readAllStandardError()));
    });
    refresh();
}

Link::~Link()
{
    m_applyProc.disconnect(this);
    m_pingProc.disconnect(this);
    for (QProcess *process : {&m_applyProc, &m_pingProc}) {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
}

QVariantList Link::interfaces() const
{
    QVariantList list;
    for (const Nic &nic : m_nics) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), nic.name);
        map.insert(QStringLiteral("kind"), nic.kind);
        map.insert(QStringLiteral("address"), nic.address);
        map.insert(QStringLiteral("mask"), nic.mask);
        map.insert(QStringLiteral("gateway"), nic.gateway);
        list.append(map);
    }
    return list;
}

QString Link::addressError() const
{
    switch (m_addressFault) {
    case Fault::None:
        return {};
    case Fault::Empty:
        return tr("Set the address, mask, and gateway.");
    case Fault::BadAddress:
        return tr("The address is not a valid IP.");
    case Fault::BadMask:
        return tr("The mask is not a valid subnet mask.");
    case Fault::BadGateway:
        return tr("The gateway is not a valid IP.");
    case Fault::NotHost:
        return tr("The address is not a host on that subnet.");
    case Fault::OffSubnet:
        return tr("The gateway is not on that subnet.");
    case Fault::Same:
        return tr("The gateway has to be a different address.");
    case Fault::NoInterface:
        return tr("No network interface");
    case Fault::NoTool:
        return tr("No network tool is installed.");
    case Fault::NeedPermission:
        return tr("This needs administrator permission.");
    case Fault::ApplyFailed:
        return m_addressDetail.isEmpty() ? tr("Could not set the address.")
                                         : tr("Could not set the address: %1").arg(m_addressDetail);
    case Fault::JoinFirst:
        return tr("Join the network once, then set the address.");
    case Fault::TimedOut:
        return tr("The network tool did not finish.");
    }
    return {};
}

QString Link::addressNotice() const
{
    if (m_applying)
        return tr("Setting the address…");
    if (m_addressSet)
        return tr("Address set.");
    return {};
}

QString Link::pingError() const
{
    switch (m_pingFault) {
    case PingFault::None:
        return {};
    case PingFault::Empty:
        return tr("Set an address to ping.");
    case PingFault::BadAddress:
        return tr("The address is not a valid IP.");
    case PingFault::NoPing:
        return tr("ping is not installed.");
    case PingFault::NoReply:
        return tr("No reply.");
    }
    return {};
}

QString Link::pingNotice() const
{
    if (m_pinging)
        return tr("Checking…");
    if (!m_pingReached)
        return {};
    if (m_pingLatency.isEmpty())
        return tr("Replied.");
    return tr("Replied in %1 ms.").arg(m_pingLatency);
}

void Link::setIndex(int index)
{
    if (m_applying || index < 0 || index >= m_nics.size())
        return;
    m_index = index;
    copyFromSelection();
    clearAddressOutcome();
    emit selectionChanged();
}

void Link::setAddress(const QString &address)
{
    if (address == m_address)
        return;
    m_address = address;
    if (!m_applying)
        clearAddressOutcome();
    emit selectionChanged();
}

void Link::setMask(const QString &mask)
{
    if (mask == m_mask)
        return;
    m_mask = mask;
    if (!m_applying)
        clearAddressOutcome();
    emit selectionChanged();
}

void Link::setGateway(const QString &gateway)
{
    if (gateway == m_gateway)
        return;
    m_gateway = gateway;
    if (!m_applying)
        clearAddressOutcome();
    emit selectionChanged();
}

void Link::setPingAddress(const QString &address)
{
    if (address == m_pingAddress)
        return;
    m_pingAddress = address;
    if (!m_pinging)
        clearPingOutcome();
    emit pingAddressChanged();
}

void Link::copyFromSelection()
{
    if (m_index < 0 || m_index >= m_nics.size()) {
        m_address.clear();
        m_mask.clear();
        m_gateway.clear();
        return;
    }
    const Nic &nic = m_nics.at(m_index);
    m_address = nic.address;
    m_mask = nic.mask;
    m_gateway = nic.gateway;
}

void Link::clearAddressOutcome()
{
    if (m_addressFault == Fault::None && !m_addressSet && m_addressDetail.isEmpty())
        return;
    m_addressFault = Fault::None;
    m_addressDetail.clear();
    m_addressSet = false;
    emit messageChanged();
}

void Link::clearPingOutcome()
{
    if (m_pingFault == PingFault::None && !m_pingReached && m_pingLatency.isEmpty())
        return;
    m_pingFault = PingFault::None;
    m_pingReached = false;
    m_pingLatency.clear();
    emit messageChanged();
}

QString Link::currentName() const
{
    if (m_index < 0 || m_index >= m_nics.size())
        return {};
    return m_nics.at(m_index).name;
}

void Link::refresh()
{
    if (m_applying)
        return;
    const QString previous = currentName();
    m_nics = m_source ? m_source() : readSystemNics();
    int next = -1;
    for (int i = 0; i < m_nics.size(); ++i) {
        if (m_nics.at(i).name == previous) {
            next = i;
            break;
        }
    }
    if (next < 0)
        next = m_nics.isEmpty() ? -1 : 0;
    const QString now = next < 0 ? QString() : m_nics.at(next).name;
    const bool switched = now != previous;
    m_index = next;
    if (switched) {
        copyFromSelection();
        clearAddressOutcome();
    }
    emit interfacesChanged();
    emit selectionChanged();
}

void Link::retranslate()
{
    emit messageChanged();
}

Link::Fault Link::faultFor(AddressFault fault)
{
    switch (fault) {
    case AddressFault::Ok:
        return Fault::None;
    case AddressFault::Empty:
        return Fault::Empty;
    case AddressFault::BadAddress:
        return Fault::BadAddress;
    case AddressFault::BadMask:
        return Fault::BadMask;
    case AddressFault::BadGateway:
        return Fault::BadGateway;
    case AddressFault::NotHost:
        return Fault::NotHost;
    case AddressFault::OffSubnet:
        return Fault::OffSubnet;
    case AddressFault::Same:
        return Fault::Same;
    }
    return Fault::BadAddress;
}

void Link::apply()
{
    if (m_applying)
        return;
    const AddressFault problem = checkAddress(m_address, m_mask, m_gateway);
    if (problem != AddressFault::Ok) {
        failAddress(faultFor(problem));
        return;
    }
    if (m_index < 0 || m_index >= m_nics.size()) {
        failAddress(Fault::NoInterface);
        return;
    }
    const Nic nic = m_nics.at(m_index);
    if (!validInterfaceName(nic.name)) {
        failAddress(Fault::ApplyFailed, nic.name);
        return;
    }
    m_pending.name = nic.name;
    m_pending.kind = nic.kind;
    m_pending.address = m_address.trimmed();
    m_pending.gateway = m_gateway.trimmed();
    m_pending.prefix = prefixLength(m_mask);
    m_addressFault = Fault::None;
    m_addressDetail.clear();
    m_addressSet = false;
    m_applying = true;
    emit busyChanged();
    emit messageChanged();
    if (!m_bins.nmcli.isEmpty()) {
        m_phase = Phase::Query;
        startApply(m_bins.nmcli, {QStringLiteral("-g"), QStringLiteral("GENERAL.CONNECTION"), QStringLiteral("device"),
                                  QStringLiteral("show"), m_pending.name});
        return;
    }
    beginIp();
}

void Link::beginIp()
{
    if (m_bins.ip.isEmpty()) {
        failAddress(Fault::NoTool);
        return;
    }
    const ApplyPlan plan = planIp(m_bins.ip, m_bins.pkexec, m_bins.shell, m_bins.root, m_pending.name,
                                  m_pending.address, m_pending.prefix, m_pending.gateway);
    if (plan.privilege) {
        failAddress(Fault::NeedPermission);
        return;
    }
    if (plan.steps.isEmpty()) {
        failAddress(Fault::ApplyFailed, m_pending.name);
        return;
    }
    m_queue = plan.steps;
    m_phase = Phase::Plan;
    m_step = 0;
    runStep();
}

void Link::runStep()
{
    if (m_step >= m_queue.size()) {
        succeedAddress();
        return;
    }
    const NetStep step = m_queue.at(m_step);
    m_stepElevated = step.elevated;
    startApply(step.program, step.arguments);
}

void Link::startApply(const QString &program, const QStringList &arguments)
{
    if (m_runner) {
        int code = 1;
        QString output;
        QString error;
        m_runner(program, arguments, &code, &output, &error);
        QTimer::singleShot(0, this, [this, code, output, error] {
            if (!m_applying)
                return;
            handleApply(code, QProcess::NormalExit, output, error);
        });
        return;
    }
    m_applyProc.start(program, arguments);
    m_applyTimeout.start();
}

void Link::handleApply(int code, QProcess::ExitStatus status, const QString &output, const QString &error)
{
    if (!m_applying)
        return;
    if (m_phase == Phase::Query) {
        handleQuery(code, output, error);
        return;
    }
    if (code != 0 || status != QProcess::NormalExit) {
        const QString detail = detailFrom(output, error);
        if (permissionDenied(code, detail, m_stepElevated))
            failAddress(Fault::NeedPermission);
        else
            failAddress(Fault::ApplyFailed, detail);
        return;
    }
    ++m_step;
    runStep();
}

void Link::handleQuery(int code, const QString &output, const QString &error)
{
    const QString detail = detailFrom(output, error);
    if (code != 0) {
        if (permissionDenied(code, detail, false)) {
            failAddress(Fault::NeedPermission);
            return;
        }
        if (nmUnavailable(detail)) {
            beginIp();
            return;
        }
        failAddress(Fault::ApplyFailed, detail);
        return;
    }
    const QString connection = firstLine(output);
    if (connection.isEmpty()) {
        if (m_pending.kind == QLatin1String("wireless")) {
            failAddress(Fault::JoinFirst);
            return;
        }
        m_queue = planNmcliAdd(m_bins.nmcli, m_pending.name, m_pending.address, m_pending.prefix, m_pending.gateway).steps;
    } else {
        m_queue = planNmcliModify(m_bins.nmcli, connection, m_pending.address, m_pending.prefix, m_pending.gateway).steps;
    }
    if (m_queue.isEmpty()) {
        failAddress(Fault::ApplyFailed, m_pending.name);
        return;
    }
    m_phase = Phase::Plan;
    m_step = 0;
    runStep();
}

void Link::succeedAddress()
{
    m_applying = false;
    m_queue.clear();
    m_addressFault = Fault::None;
    m_addressDetail.clear();
    m_addressSet = true;
    emit busyChanged();
    emit messageChanged();
    refresh();
}

void Link::failAddress(Fault fault, const QString &detail)
{
    m_applying = false;
    m_queue.clear();
    m_applyTimeout.stop();
    m_addressSet = false;
    m_addressFault = fault;
    m_addressDetail = detailFrom(detail, {});
    emit busyChanged();
    emit messageChanged();
}

void Link::ping()
{
    if (m_pinging)
        return;
    const QString host = m_pingAddress.trimmed();
    if (host.isEmpty()) {
        failPing(PingFault::Empty);
        return;
    }
    if (!parseIpv4(host, nullptr)) {
        failPing(PingFault::BadAddress);
        return;
    }
    if (m_bins.ping.isEmpty() && !m_runner) {
        failPing(PingFault::NoPing);
        return;
    }
    m_pingFault = PingFault::None;
    m_pingReached = false;
    m_pingLatency.clear();
    m_pinging = true;
    emit busyChanged();
    emit messageChanged();
    const QString program = m_bins.ping.isEmpty() ? QStringLiteral("ping") : m_bins.ping;
    // -n skips DNS, so a slow resolver cannot sit on the result. -W is the
    // wait per reply. The process is async; the window stays usable.
    startPing(program, {QStringLiteral("-n"), QStringLiteral("-c"), QStringLiteral("1"), QStringLiteral("-W"),
                        QStringLiteral("2"), host});
}

void Link::startPing(const QString &program, const QStringList &arguments)
{
    if (m_runner) {
        int code = 1;
        QString output;
        QString error;
        m_runner(program, arguments, &code, &output, &error);
        QTimer::singleShot(0, this, [this, code, output, error] {
            if (!m_pinging)
                return;
            handlePing(code, output, error);
        });
        return;
    }
    m_pingProc.start(program, arguments);
    m_pingTimeout.start();
}

void Link::handlePing(int code, const QString &output, const QString &error)
{
    if (!m_pinging)
        return;
    m_pinging = false;
    if (m_pingTimedOut) {
        m_pingTimedOut = false;
        failPing(PingFault::NoReply);
        return;
    }
    const PingReport report = parsePing(code, output + QLatin1Char('\n') + error);
    if (!report.reached) {
        failPing(PingFault::NoReply);
        return;
    }
    m_pingFault = PingFault::None;
    m_pingReached = true;
    m_pingLatency = report.milliseconds;
    emit busyChanged();
    emit messageChanged();
}

void Link::failPing(PingFault fault)
{
    m_pinging = false;
    m_pingTimeout.stop();
    m_pingReached = false;
    m_pingLatency.clear();
    m_pingFault = fault;
    emit busyChanged();
    emit messageChanged();
}
