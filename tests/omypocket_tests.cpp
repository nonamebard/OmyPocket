#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

#include "appearance.h"
#include "backend.h"
#include "link.h"
#include "phone.h"
#include "rdp.h"
#include "theme.h"
#include "translator.h"
#include "vnc.h"

#include <QNetworkInterface>

class OmyPocketTests : public QObject {
    Q_OBJECT

private slots:
    void parseAdbDevicesSkipsTheDaemonBanner()
    {
        const auto probe = parseAdbDevices(
            "List of devices attached\n"
            "* daemon not running; starting now at tcp:5037\n"
            "* daemon started successfully\n"
            "ZZ\tdevice usb:1-1 product:x\n");
        QCOMPARE(probe.state, QString("ready"));
        QCOMPARE(probe.serial, QString("ZZ"));
        QCOMPARE(probe.count, 1);
    }

    void parseAdbDevicesPrefersAnAuthorizedPhone()
    {
        const auto probe = parseAdbDevices("List of devices attached\nAAA\tunauthorized\nBBB\tdevice\n");
        QCOMPARE(probe.state, QString("ready"));
        QCOMPARE(probe.serial, QString("BBB"));
        QCOMPARE(probe.count, 1);
    }

    void parseAdbDevicesCountsEveryPhone()
    {
        const auto probe = parseAdbDevices("A\tdevice\nB\tdevice\n");
        QCOMPARE(probe.count, 2);
        QCOMPARE(usbCaption(probe), QString("2 phones on USB"));
    }

    void emptyAdbReportMeansNoPhone()
    {
        QCOMPARE(parseAdbDevices("List of devices attached\n").state, QString("none"));
    }

    void cableWinsOverWifi()
    {
        const Phone phone = sample();
        Reach reach;
        reach.usb = {QStringLiteral("ready"), QStringLiteral("ZZ"), 1};
        reach.wifi = QStringLiteral("open");
        QCOMPARE(chooseRoute(phone, reach), QString("usb"));
        QCOMPARE(blockReason(phone, QStringLiteral("usb"), reach, QString()), Block::None);
    }

    void wifiIsTheFallback()
    {
        const Phone phone = sample();
        Reach reach;
        reach.usb.state = QStringLiteral("none");
        reach.wifi = QStringLiteral("closed");
        QCOMPARE(chooseRoute(phone, reach), QString("wifi"));
        // A closed port does not block. sshd may have just started, and the
        // terminal is where that failure should show.
        QCOMPARE(blockReason(phone, QStringLiteral("wifi"), reach, QString()), Block::None);
    }

    void nothingReachableWhenBothPathsAreEmpty()
    {
        Phone phone;
        phone.port = 8022;
        Reach reach;
        reach.usb.state = QStringLiteral("missing");
        reach.wifi = QStringLiteral("empty");
        QCOMPARE(chooseRoute(phone, reach), QString("none"));
        QCOMPARE(blockReason(phone, QStringLiteral("none"), reach, QString()), Block::NoUser);
    }

    void sshOverUsbUsesLocalhostAndOneKey()
    {
        Phone phone = sample();
        const QStringList args = sshArguments(phone, QStringLiteral("usb"), QStringLiteral("/keys/id_ed25519"));
        QCOMPARE(args.last(), QString("u0_a123@127.0.0.1"));
        QVERIFY(args.contains(QStringLiteral("IdentitiesOnly=yes")));
        QCOMPARE(args.at(args.indexOf(QStringLiteral("-i")) + 1), QString("/keys/id_ed25519"));
        QCOMPARE(forwardArguments(QStringLiteral("ZZ"), 8022),
                 QStringList({QStringLiteral("-s"), QStringLiteral("ZZ"), QStringLiteral("forward"),
                              QStringLiteral("tcp:8022"), QStringLiteral("tcp:8022")}));
    }

    void shellQuoteEscapesSpacesAndQuotes()
    {
        QCOMPARE(shellQuote(QStringLiteral("plain")), QString("plain"));
        QCOMPARE(shellQuote(QStringLiteral("a b")), QString("'a b'"));
        QCOMPARE(shellQuote(QStringLiteral("a'b")), QString("'a'\\''b'"));
    }

    void saveRoundTripsAtomically()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("nested/phone.json");
        Phone phone = sample();
        phone.identity = QStringLiteral("/keys/id_ed25519");
        QString error;
        QVERIFY2(savePhone(path, phone, &error), qPrintable(error));
        QCOMPARE(loadPhone(path), phone);
        QFileInfo info(path);
        QVERIFY(info.size() > 0);
        QVERIFY(!(info.permissions() & QFileDevice::ReadGroup));
    }

    void brokenSettingsFallBackToTheTermuxPort()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath("phone.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{not json");
        file.close();
        QCOMPARE(loadPhone(file.fileName()).port, 8022);
    }

    void connectForwardsThenLaunchesSshToLocalhost()
    {
        QTemporaryDir dir;
        QString forwarded;
        QStringList launched;
        Tools tools;
        tools.ssh = QStringLiteral("ssh");
        tools.forward = [&](const QString &serial, int port, QString *) {
            forwarded = serial + QLatin1Char(':') + QString::number(port);
            return true;
        };
        tools.launch = [&](const QString &ssh, const QStringList &args, QString *) {
            launched = QStringList{ssh} + args;
            return true;
        };
        Backend backend(dir.filePath("phone.json"), dir.filePath("ssh"), tools, false);
        backend.setUser(QStringLiteral("u0_a123"));
        backend.setHost(QStringLiteral("192.0.2.10"));
        Reach reach;
        reach.usb = {QStringLiteral("ready"), QStringLiteral("ZZ"), 1};
        reach.wifi = QStringLiteral("closed");
        backend.setReach(reach);
        backend.connectAuto();
        QCOMPARE(forwarded, QString("ZZ:8022"));
        QCOMPARE(launched.first(), QString("ssh"));
        QVERIFY(launched.contains(QStringLiteral("u0_a123@127.0.0.1")));
        QCOMPARE(backend.notice(), QString("Opening a terminal."));
        QCOMPARE(backend.error(), QString());
    }

    void wifiConnectDoesNotForward()
    {
        QTemporaryDir dir;
        bool forwarded = false;
        QString target;
        Tools tools;
        tools.ssh = QStringLiteral("ssh");
        tools.forward = [&](const QString &, int, QString *) {
            forwarded = true;
            return true;
        };
        tools.launch = [&](const QString &, const QStringList &args, QString *) {
            target = args.last();
            return true;
        };
        Backend backend(dir.filePath("phone.json"), dir.filePath("ssh"), tools, false);
        backend.setUser(QStringLiteral("u0_a123"));
        backend.setHost(QStringLiteral("192.0.2.10"));
        Reach reach;
        reach.usb.state = QStringLiteral("none");
        reach.wifi = QStringLiteral("open");
        backend.setReach(reach);
        backend.connectWifi();
        QVERIFY(!forwarded);
        QCOMPARE(target, QString("u0_a123@192.0.2.10"));
    }

    void connectRefusesAMissingUser()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("phone.json"), dir.filePath("ssh"), Tools{}, false);
        backend.setHost(QStringLiteral("192.0.2.10"));
        Reach reach;
        reach.usb.state = QStringLiteral("none");
        reach.wifi = QStringLiteral("open");
        backend.setReach(reach);
        backend.connectAuto();
        QCOMPARE(backend.error(), QString("Set the Termux user. In Termux, whoami prints it."));
    }

    void missingKeyFileIsReported()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("phone.json"), dir.filePath("ssh"), Tools{}, false);
        backend.setUser(QStringLiteral("u0_a123"));
        backend.setIdentity(dir.filePath("missing"));
        Reach reach;
        reach.wifi = QStringLiteral("open");
        reach.usb.state = QStringLiteral("none");
        backend.setReach(reach);
        backend.connectWifi();
        QCOMPARE(backend.error(), QString("That key file is missing."));
    }

    void undoAndRedoThePhone()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("phone.json"), dir.filePath("ssh"), Tools{}, false);
        backend.setUser(QStringLiteral("a"));
        QTest::qWait(800);
        backend.setUser(QStringLiteral("ab"));
        QVERIFY(backend.canUndo());
        backend.undo();
        QCOMPARE(backend.user(), QString("a"));
        QVERIFY(backend.canRedo());
        backend.redo();
        QCOMPARE(backend.user(), QString("ab"));
        const Phone saved = loadPhone(dir.filePath("phone.json"));
        QCOMPARE(saved.user, QString("ab"));
    }

    void refreshReadsAdbAndThePort()
    {
        QTemporaryDir dir;
        const QString script = dir.filePath("adb");
        QFile file(script);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("#!/bin/sh\nprintf 'List of devices attached\\nZZ\\tdevice\\n'\n");
        file.close();
        QVERIFY(QFile::setPermissions(script, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

        Phone phone = sample();
        QString error;
        QVERIFY(savePhone(dir.filePath("phone.json"), phone, &error));
        Tools tools;
        tools.adb = script;
        tools.tcp = [](const QString &, int) { return true; };
        Backend backend(dir.filePath("phone.json"), dir.filePath("ssh"), tools, true);
        QTRY_COMPARE(backend.usbState(), QString("ready"));
        QCOMPARE(backend.wifiState(), QString("open"));
        QCOMPARE(backend.route(), QString("usb"));
        QCOMPARE(backend.usbCaptionText(), QString("ZZ"));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath(QStringLiteral("theme"));
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json");
        const QString command = dir.filePath("hyprctl");
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})");
        write(dir.path() + "/ru.json",
              R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

    void everyLanguageTranslatesEveryString()
    {
        const QString root = QFileInfo(__FILE__).dir().filePath(QStringLiteral("../src"));
        const QStringList sources{QStringLiteral("Main.qml"), QStringLiteral("HelpOverlay.qml"), QStringLiteral("backend.cpp"),
                                  QStringLiteral("cli.cpp"), QStringLiteral("link.cpp"), QStringLiteral("phone.cpp"), QStringLiteral("rdp.cpp")};
        const QRegularExpression call(
            QStringLiteral("(?:qsTr|trText|\\btext|\\btr)\\(\\s*\"((?:\\\\.|[^\"])*)\""));
        QSet<QString> keys;
        for (const auto &name : sources) {
            QFile file(root + QLatin1Char('/') + name);
            QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
            const QString body = QString::fromUtf8(file.readAll());
            auto it = call.globalMatch(body);
            while (it.hasNext())
                keys.insert(it.next().captured(1));
        }
        QVERIFY(keys.contains(QStringLiteral("%n phones on USB")));

        QDir i18n(root + QStringLiteral("/i18n"));
        const QStringList files = i18n.entryList({QStringLiteral("*.json")});
        QVERIFY(files.contains(QStringLiteral("en.json")));
        QFile locales(qEnvironmentVariable("OMARCHY_PATH", "/usr/share/omarchy") + "/default/i18n/locales.json");
        QVERIFY(locales.open(QIODevice::ReadOnly));
        const QJsonObject registry = QJsonDocument::fromJson(locales.readAll()).object();
        QCOMPARE(files.size(), registry.size());

        for (const auto &name : files) {
            const QString code = QFileInfo(name).completeBaseName();
            QFile catalog(i18n.filePath(name));
            QVERIFY(catalog.open(QIODevice::ReadOnly));
            const QJsonObject object = QJsonDocument::fromJson(catalog.readAll()).object();
            if (code == QLatin1String("en")) {
                QVERIFY(object.value(QStringLiteral("%n phones on USB")).isObject());
                continue;
            }
            for (const auto &key : keys) {
                QVERIFY2(object.contains(key), qPrintable(code + ": " + key));
                const QJsonValue value = object.value(key);
                if (key == QLatin1String("%n phones on USB")) {
                    const QJsonObject forms = value.toObject();
                    QSet<int> counts{0, 1, 2, 3, 5, 11, 21, 1000000};
                    for (int count : counts) {
                        const QString form = Translator::pluralCategory(code, count);
                        QVERIFY2(forms.contains(form) && !forms.value(form).toString().isEmpty(),
                                 qPrintable(code + " " + form));
                    }
                } else {
                    QVERIFY2(value.isString() && !value.toString().isEmpty(), qPrintable(code + ": " + key));
                }
            }
        }
    }

    void rdpValidatesServerAndGeometry()
    {
        QVERIFY(validRdpServer(QStringLiteral("host")));
        QVERIFY(validRdpServer(QStringLiteral("host:3389")));
        QVERIFY(validRdpServer(QStringLiteral("192.0.2.10")));
        QVERIFY(validRdpServer(QStringLiteral("[2001:db8::1]:3389")));
        QVERIFY(!validRdpServer(QStringLiteral("bad host")));
        QVERIFY(!validRdpServer(QStringLiteral("host; rm -rf /")));
        QVERIFY(!validRdpServer(QString()));
        QVERIFY(validRdpGeometry(QStringLiteral("1920x1080")));
        QVERIFY(validRdpGeometry(QStringLiteral("1280X720")));
        QVERIFY(!validRdpGeometry(QStringLiteral("wide")));
        QVERIFY(validRdpGeometry(QString())); // empty leaves FreeRDP's default
    }

    void rdpBuildsArguments()
    {
        RdpConnection connection;
        connection.server = QStringLiteral("win:3390");
        connection.username = QStringLiteral("admin");
        connection.domain = QStringLiteral("CORP");
        connection.password = QStringLiteral("s3cret");
        connection.geometry = QStringLiteral("1280x720");
        connection.keyboard = QStringLiteral("en-us");
        QCOMPARE(freerdpArguments(connection),
                 QStringList({"/v:win:3390", "/u:admin", "/d:CORP", "/p:s3cret", "/cert:ignore", "/size:1280x720"}));

        connection.password.clear();
        connection.fullscreen = true;
        const QStringList full = freerdpArguments(connection);
        QVERIFY(!full.contains(QStringLiteral("/p:s3cret")));
        QVERIFY(full.contains(QStringLiteral("/cert:ignore")));
        QVERIFY(full.contains(QStringLiteral("/f")));
        QVERIFY(!full.contains(QStringLiteral("/size:1280x720"))); // fullscreen overrides geometry
    }

    void rdpSaveRoundTrips()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("rdp.json");
        RdpConnection one;
        one.name = QStringLiteral("Work");
        one.server = QStringLiteral("win:3389");
        one.username = QStringLiteral("admin");
        one.password = QStringLiteral("pw");
        one.geometry = QStringLiteral("1920x1080");
        QString error;
        QVERIFY2(saveConnections(path, {one}, &error), qPrintable(error));
        const QVector<RdpConnection> loaded = loadConnections(path);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first(), one);
        QVERIFY(!(QFileInfo(path).permissions() & QFileDevice::ReadGroup));
    }

    void rdpSaveSkipsEntriesWithoutAServer()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("rdp.json");
        RdpConnection blank;
        RdpConnection good;
        good.server = QStringLiteral("host");
        QString error;
        QVERIFY(saveConnections(path, {blank, good}, &error));
        QCOMPARE(loadConnections(path).size(), 1);
    }

    void rdpEncryptsConnectionsAtRest()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("rdp.json");
        RdpConnection one;
        one.name = QStringLiteral("Vault");
        one.server = QStringLiteral("10.0.0.5");
        one.username = QStringLiteral("admin");
        one.password = QStringLiteral("super-secret-password");
        QString error;
        QVERIFY2(saveConnections(path, {one}, &error), qPrintable(error));

        QFile raw(path);
        QVERIFY(raw.open(QIODevice::ReadOnly));
        const QByteArray bytes = raw.readAll();
        QVERIFY(bytes.startsWith("OMPRDP01"));
        QVERIFY(!bytes.contains("super-secret-password"));
        QVERIFY(!bytes.contains("10.0.0.5"));

        const QVector<RdpConnection> loaded = loadConnections(path);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().password, QStringLiteral("super-secret-password"));
    }

    void rdpCorruptedFileLoadsEmpty()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("rdp.json");
        RdpConnection one;
        one.server = QStringLiteral("host");
        one.username = QStringLiteral("admin");
        one.password = QStringLiteral("pw");
        QString error;
        QVERIFY(saveConnections(path, {one}, &error));

        // Flip a byte in the ciphertext (past the 8-byte magic and 12-byte
        // nonce): GCM authentication must then fail and load nothing.
        QFile raw(path);
        QVERIFY(raw.open(QIODevice::ReadWrite));
        raw.seek(20);
        char byte = 0;
        QCOMPARE(raw.read(&byte, 1), qint64(1));
        raw.seek(20);
        byte = char(byte ^ 0x01);
        QCOMPARE(raw.write(&byte, 1), qint64(1));
        raw.close();

        QVERIFY(loadConnections(path).isEmpty());
    }

    void rdpConnectsAndSaves()
    {
        QTemporaryDir dir;
        RdpConnection launched;
        RdpTools tools;
        tools.freerdp = QStringLiteral("/usr/bin/xfreerdp3");
        tools.tcp = [](const QString &, int) { return true; };
        tools.launch = [&](const RdpConnection &connection, QString *) {
            launched = connection;
            return true;
        };
        Rdp rdp(dir.filePath("rdp.json"), tools, false);
        rdp.setServer(QStringLiteral("win:3389"));
        rdp.setUsername(QStringLiteral("admin"));
        rdp.setPassword(QStringLiteral("pw"));
        rdp.save();
        QCOMPARE(rdp.connections().size(), 1);
        rdp.connectNow();
        QCOMPARE(launched.server, QStringLiteral("win:3389"));
        QCOMPARE(rdp.notice(), QString("Opening FreeRDP."));

        launched = RdpConnection{};
        rdp.newConnection();
        rdp.connectNow();
        QCOMPARE(rdp.error(), QString("Set the server address."));
        QVERIFY(launched.server.isEmpty());
    }

    void rdpRefusesWhenPortClosed()
    {
        QTemporaryDir dir;
        RdpConnection launched;
        RdpTools tools;
        tools.freerdp = QStringLiteral("/usr/bin/xfreerdp3");
        QString probedHost;
        int probedPort = 0;
        tools.tcp = [&](const QString &host, int port) {
            probedHost = host;
            probedPort = port;
            return false;
        };
        tools.launch = [&](const RdpConnection &connection, QString *) {
            launched = connection;
            return true;
        };
        Rdp rdp(dir.filePath("rdp.json"), tools, false);
        rdp.setServer(QStringLiteral("10.70.1.222"));
        rdp.setUsername(QStringLiteral("VarianInstaller"));
        rdp.connectNow();
        QCOMPARE(probedHost, QString("10.70.1.222"));
        QCOMPARE(probedPort, 3389);
        QCOMPARE(rdp.error(), QString("Cannot connect: port 3389 on 10.70.1.222 is closed."));
        QVERIFY(launched.server.isEmpty()); // never launched
    }

    void rdpBarPluginInstallsAndUpdates()
    {
        QTemporaryDir src;
        QDir source(src.path());
        QVERIFY(source.mkpath(QStringLiteral("i18n")));
        auto write = [&](const QString &relative, const QByteArray &data) {
            QFile file(src.path() + QLatin1Char('/') + relative);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(data), qint64(data.size()));
        };
        write(QStringLiteral("manifest.json"), QByteArrayLiteral("{\"version\":\"2.0.0\"}"));
        write(QStringLiteral("BarWidget.qml"), QByteArrayLiteral("// one"));
        write(QStringLiteral("Rdp.js"), QByteArrayLiteral("// one"));
        write(QStringLiteral("i18n/en.json"), QByteArrayLiteral("{}"));

        QString error;
        const QString target = src.path() + QStringLiteral("/imine.rdp");
        QVERIFY(installRdpBarPlugin(src.path(), target, &error));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(QFile::exists(target + QStringLiteral("/Rdp.js")));
        QVERIFY(QFile::exists(target + QStringLiteral("/i18n/en.json")));

        // Same version -> no-op.
        QVERIFY(installRdpBarPlugin(src.path(), target, &error));

        // Bumped version -> files are re-copied.
        write(QStringLiteral("manifest.json"), QByteArrayLiteral("{\"version\":\"2.1.0\"}"));
        write(QStringLiteral("Rdp.js"), QByteArrayLiteral("// two"));
        QVERIFY(installRdpBarPlugin(src.path(), target, &error));
        QFile copied(target + QStringLiteral("/Rdp.js"));
        QVERIFY(copied.open(QIODevice::ReadOnly));
        QCOMPARE(copied.readAll(), QByteArrayLiteral("// two"));

        // Missing bundled manifest -> reports an error, copies nothing.
        QVERIFY(source.mkpath(QStringLiteral("empty")));
        const QString empty = src.path() + QStringLiteral("/empty");
        QVERIFY(!installRdpBarPlugin(empty, target, &error));
        QVERIFY(!error.isEmpty());
    }

    void vncValidatesServerAndGeometry()
    {
        QVERIFY(validVncServer(QStringLiteral("host")));
        QVERIFY(validVncServer(QStringLiteral("host:5901")));
        QVERIFY(validVncServer(QStringLiteral("192.0.2.10")));
        QVERIFY(!validVncServer(QStringLiteral("bad host")));
        QVERIFY(!validVncServer(QString()));

        QString host;
        int port = 0;
        QVERIFY(splitVncServer(QStringLiteral("host"), &host, &port));
        QCOMPARE(host, QString("host"));
        QCOMPARE(port, 5900);
        QVERIFY(splitVncServer(QStringLiteral("host:5901"), &host, &port));
        QCOMPARE(host, QString("host"));
        QCOMPARE(port, 5901);

        QVERIFY(validVncGeometry(QStringLiteral("1920x1080")));
        QVERIFY(!validVncGeometry(QStringLiteral("wide")));
    }

    void vncBuildsArguments()
    {
        VncConnection connection;
        connection.server = QStringLiteral("host");
        connection.fullscreen = true;
        connection.geometry = QStringLiteral("1280x720");
        QCOMPARE(vncArguments(connection),
                 QStringList({QStringLiteral("-AlwaysCursor"), QStringLiteral("-CursorType"),
                              QStringLiteral("System"), QStringLiteral("-FullScreen")}));

        connection.fullscreen = false;
        QCOMPARE(vncArguments(connection),
                 QStringList({QStringLiteral("-AlwaysCursor"), QStringLiteral("-CursorType"),
                              QStringLiteral("System"), QStringLiteral("-geometry"),
                              QStringLiteral("1280x720")}));
    }

    void vncLaunchArgumentsOrder()
    {
        VncConnection connection;
        connection.server = QStringLiteral("10.0.0.5");
        connection.geometry = QStringLiteral("1280x720");

        // Without a password file: flags first, target host::port last.
        QCOMPARE(vncLaunchArguments(connection, QString()),
                 QStringList({QStringLiteral("-AlwaysCursor"), QStringLiteral("-CursorType"),
                              QStringLiteral("System"), QStringLiteral("-geometry"),
                              QStringLiteral("1280x720"), QStringLiteral("10.0.0.5::5900")}));

        // With a password file: -PasswordFile <path> MUST come first, with the
        // path immediately after the flag (prepend order regression), and the
        // target still last.
        QCOMPARE(vncLaunchArguments(connection, QStringLiteral("/tmp/pwdfile")),
                 QStringList({QStringLiteral("-PasswordFile"), QStringLiteral("/tmp/pwdfile"),
                              QStringLiteral("-AlwaysCursor"), QStringLiteral("-CursorType"),
                              QStringLiteral("System"), QStringLiteral("-geometry"),
                              QStringLiteral("1280x720"), QStringLiteral("10.0.0.5::5900")}));

        // A named display uses host::port too (host:N is a display, host::N is
        // a raw port).
        connection.server = QStringLiteral("10.0.0.5:5901");
        QCOMPARE(vncLaunchArguments(connection, QString()).last(),
                 QStringLiteral("10.0.0.5::5901"));
    }

    void vncSaveRoundTripsEncrypted()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("vnc.json");
        VncConnection one;
        one.name = QStringLiteral("Box");
        one.server = QStringLiteral("10.0.0.5:5901");
        one.password = QStringLiteral("secretpw");
        one.geometry = QStringLiteral("1920x1080");
        QString error;
        QVERIFY2(saveVncConnections(path, {one}, &error), qPrintable(error));
        const QVector<VncConnection> loaded = loadVncConnections(path);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first(), one);
        QFile raw(path);
        QVERIFY(raw.open(QIODevice::ReadOnly));
        QVERIFY(!raw.readAll().contains("secretpw"));
    }

    void vncRefusesWhenPortClosed()
    {
        QTemporaryDir dir;
        VncConnection launched;
        VncTools tools;
        tools.vncviewer = QStringLiteral("/usr/bin/vncviewer");
        QString probedHost;
        int probedPort = 0;
        tools.tcp = [&](const QString &host, int port) {
            probedHost = host;
            probedPort = port;
            return false;
        };
        tools.launch = [&](const VncConnection &connection, QString *) {
            launched = connection;
            return true;
        };
        Vnc vnc(dir.filePath("vnc.json"), tools, false);
        vnc.setServer(QStringLiteral("10.70.1.222"));
        vnc.connectNow();
        QCOMPARE(probedHost, QString("10.70.1.222"));
        QCOMPARE(probedPort, 5900);
        QCOMPARE(vnc.error(), QString("Cannot connect: port 5900 on 10.70.1.222 is closed."));
        QVERIFY(launched.server.isEmpty());
    }

    void vncImportExportCertificate()
    {
        QTemporaryDir src;
        const QString sourcePath = src.filePath("server.pem");
        QFile cert(sourcePath);
        QVERIFY(cert.open(QIODevice::WriteOnly));
        cert.write("-----BEGIN CERTIFICATE-----\n");
        cert.close();

        QString error;
        QVERIFY2(importCertificate(sourcePath, &error), qPrintable(error));
        QVERIFY(listCertificates().contains(QStringLiteral("server.pem")));

        const QString dest = src.filePath("exported.pem");
        QVERIFY2(exportCertificate(QStringLiteral("server.pem"), dest, &error), qPrintable(error));
        QVERIFY(QFile::exists(dest));

        QFile::remove(vncCertDir() + QStringLiteral("/server.pem"));
    }

    void defaultGatewayUsesLittleEndianAndTheLowestMetric()
    {
        const QString table =
            "Iface Destination Gateway Flags RefCnt Use Metric Mask MTU Window IRTT\n"
            "enp0s3 00000000 02001EAC 0003 0 0 100 00000000 0 0 0\n"
            "enp0s3 00000000 01001EAC 0003 0 0 10 00000000 0 0 0\n"
            "enp0s3 00001EAC 00000000 0001 0 0 0 00FFFFFF 0 0 0\n"
            "wlan0 00000000 0101A8C0 0003 0 0 600 00000000 0 0 0\n";
        QCOMPARE(defaultGateway(table, QStringLiteral("enp0s3")), QString("172.30.0.1"));
        QCOMPARE(defaultGateway(table, QStringLiteral("wlan0")), QString("192.168.1.1"));
        QCOMPARE(defaultGateway(table, QStringLiteral("missing")), QString());
    }

    void describeNicsKeepsWiredAndWireless()
    {
        const QVector<RawNic> raw{{QStringLiteral("docker0"), int(QNetworkInterface::Ethernet), QStringLiteral("172.17.0.1"), QStringLiteral("255.255.0.0")},
                                  {QStringLiteral("wlan0"), int(QNetworkInterface::Wifi), QStringLiteral("192.168.1.20"), QStringLiteral("255.255.255.0")},
                                  {QStringLiteral("enp0s3"), int(QNetworkInterface::Ethernet), QStringLiteral("172.30.0.8"), QStringLiteral("255.255.255.0")},
                                  {QStringLiteral("lo"), int(QNetworkInterface::Loopback), QStringLiteral("127.0.0.1"), QStringLiteral("255.0.0.0")},
                                  {QStringLiteral("wg0"), int(QNetworkInterface::Unknown), QStringLiteral("10.0.0.2"), QStringLiteral("255.255.255.0")},
                                  {QStringLiteral("eth0"), int(QNetworkInterface::Unknown), QString(), QString()}};
        const QString table = QStringLiteral("Iface Destination Gateway Flags RefCnt Use Metric Mask MTU Window IRTT\n"
                                             "enp0s3 00000000 01001EAC 0003 0 0 0 00000000 0 0 0\n");
        const auto nics = describeNics(raw, table);
        QCOMPARE(nics.size(), 3);
        QCOMPARE(nics.at(0).name, QString("enp0s3"));
        QCOMPARE(nics.at(0).kind, QString("wired"));
        QCOMPARE(nics.at(0).gateway, QString("172.30.0.1"));
        QCOMPARE(nics.at(1).name, QString("eth0"));
        QCOMPARE(nics.at(1).kind, QString("wired"));
        QCOMPARE(nics.at(1).gateway, QString());
        QCOMPARE(nics.at(2).name, QString("wlan0"));
        QCOMPARE(nics.at(2).kind, QString("wireless"));
        QVERIFY(validInterfaceName(QStringLiteral("enp0s3")));
        QVERIFY(validInterfaceName(QStringLiteral("eth0.10")));
        QVERIFY(!validInterfaceName(QStringLiteral("eth0;rm")));
        QVERIFY(!validInterfaceName(QStringLiteral("a b")));
        QVERIFY(!validInterfaceName(QString()));
    }

    void addressChecksRejectABadMaskOrGateway()
    {
        QCOMPARE(prefixLength(QStringLiteral("255.255.255.0")), 24);
        QCOMPARE(prefixLength(QStringLiteral("255.255.255.128")), 25);
        QCOMPARE(prefixLength(QStringLiteral("255.0.0.0")), 8);
        QCOMPARE(prefixLength(QStringLiteral("255.255.255.1")), -1);
        QCOMPARE(prefixLength(QStringLiteral("255.255.255.255")), -1);
        QCOMPARE(prefixLength(QStringLiteral("0.0.0.0")), -1);
        QCOMPARE(checkAddress(QStringLiteral("192.168.1.10"), QStringLiteral("255.255.255.0"), QStringLiteral("192.168.1.1")), AddressFault::Ok);
        QCOMPARE(checkAddress(QStringLiteral("10.1.2.3"), QStringLiteral("255.255.0.0"), QStringLiteral("10.1.9.9")), AddressFault::Ok);
        QCOMPARE(checkAddress(QString(), QStringLiteral("255.255.255.0"), QStringLiteral("192.168.1.1")), AddressFault::Empty);
        QCOMPARE(checkAddress(QStringLiteral("192.168.1"), QStringLiteral("255.255.255.0"), QStringLiteral("192.168.1.1")), AddressFault::BadAddress);
        QCOMPARE(checkAddress(QStringLiteral("192.168.1.10"), QStringLiteral("255.255.255.1"), QStringLiteral("192.168.1.1")), AddressFault::BadMask);
        QCOMPARE(checkAddress(QStringLiteral("192.168.1.0"), QStringLiteral("255.255.255.0"), QStringLiteral("192.168.1.1")), AddressFault::NotHost);
        QCOMPARE(checkAddress(QStringLiteral("192.168.1.10"), QStringLiteral("255.255.255.0"), QStringLiteral("10.0.0.1")), AddressFault::OffSubnet);
        QCOMPARE(checkAddress(QStringLiteral("192.168.1.10"), QStringLiteral("255.255.255.0"), QStringLiteral("192.168.1.10")), AddressFault::Same);
        QCOMPARE(checkAddress(QStringLiteral("192.168.1.10"), QStringLiteral("255.255.255.0"), QStringLiteral("192.168.1.255")), AddressFault::BadGateway);

        const auto lost = parsePing(1, QStringLiteral("1 packets transmitted, 0 received, 100% packet loss\n"));
        QVERIFY(!lost.reached);
        const auto ok = parsePing(0, QStringLiteral("64 bytes from 192.0.2.1: icmp_seq=1 ttl=64 time=1.25 ms\n"));
        QVERIFY(ok.reached);
        QCOMPARE(ok.milliseconds, QString("1.25"));
        QCOMPARE(parsePing(0, QStringLiteral("time<1 ms")).milliseconds, QString("<1"));
        QCOMPARE(parsePing(0, QStringLiteral("time=0,4 ms")).milliseconds, QString("0.4"));
        QVERIFY(permissionDenied(4, QStringLiteral("Error: Insufficient privileges"), false));
        QVERIFY(permissionDenied(126, QString(), true));
        QVERIFY(!permissionDenied(127, QStringLiteral("No such file or directory"), true));
    }

    void staticPlanUsesNmcliOrIp()
    {
        const auto modified = planNmcliModify(QStringLiteral("nmcli"), QStringLiteral("Home Wi-Fi"), QStringLiteral("192.168.1.50"), 24,
                                              QStringLiteral("192.168.1.1"));
        QCOMPARE(modified.steps.size(), 2);
        QVERIFY(modified.steps.at(0).arguments.contains(QStringLiteral("manual")));
        QVERIFY(modified.steps.at(0).arguments.contains(QStringLiteral("192.168.1.50/24")));
        QVERIFY(modified.steps.at(0).arguments.contains(QStringLiteral("Home Wi-Fi")));
        QCOMPARE(modified.steps.at(1).arguments.at(1), QString("up"));

        const auto added = planNmcliAdd(QStringLiteral("nmcli"), QStringLiteral("enp0s3"), QStringLiteral("192.168.1.50"), 24,
                                        QStringLiteral("192.168.1.1"));
        QVERIFY(added.steps.at(0).arguments.contains(QStringLiteral("ethernet")));
        QVERIFY(added.steps.at(0).arguments.contains(QStringLiteral("pocket-enp0s3")));

        const auto elevated = planIp(QStringLiteral("/usr/sbin/ip"), QStringLiteral("/usr/bin/pkexec"), QStringLiteral("/bin/sh"), false,
                                     QStringLiteral("enp0s3"), QStringLiteral("192.168.1.50"), 24, QStringLiteral("192.168.1.1"));
        QCOMPARE(elevated.steps.size(), 1);
        QVERIFY(elevated.steps.at(0).elevated);
        QCOMPARE(elevated.steps.at(0).program, QString("/usr/bin/pkexec"));
        QVERIFY(elevated.steps.at(0).arguments.last().contains(QStringLiteral("192.168.1.50/24")));
        QVERIFY(elevated.steps.at(0).arguments.last().contains(QStringLiteral("dev enp0s3")));

        const auto root = planIp(QStringLiteral("/sbin/ip"), QString(), QString(), true, QStringLiteral("enp0s3"),
                                 QStringLiteral("192.168.1.50"), 24, QStringLiteral("192.168.1.1"));
        QCOMPARE(root.steps.size(), 4);
        QCOMPARE(root.steps.at(0).arguments.at(0), QString("-4"));
        QVERIFY(!root.privilege);

        const auto blocked = planIp(QStringLiteral("/sbin/ip"), QString(), QString(), false, QStringLiteral("enp0s3"),
                                    QStringLiteral("192.168.1.50"), 24, QStringLiteral("192.168.1.1"));
        QVERIFY(blocked.privilege);
        QVERIFY(blocked.steps.isEmpty());
    }

    void applyUsesTheActiveConnection()
    {
        QStringList seen;
        NetBins bins;
        bins.nmcli = QStringLiteral("nmcli");
        bins.ip = QStringLiteral("/sbin/ip");
        Link link(bins, [&](const QString &program, const QStringList &args, int *code, QString *out, QString *) {
            seen << program + QLatin1Char(' ') + args.join(QLatin1Char(' '));
            *code = 0;
            if (args.contains(QStringLiteral("device")))
                *out = QStringLiteral("Home Wi-Fi\n");
        }, [] { return QVector<Nic>{Nic{QStringLiteral("wlan0"), QStringLiteral("wireless"), QStringLiteral("192.168.1.20"), QStringLiteral("255.255.255.0"), QStringLiteral("192.168.1.1")}}; });
        link.setAddress(QStringLiteral("192.168.1.50"));
        link.setMask(QStringLiteral("255.255.255.0"));
        link.setGateway(QStringLiteral("192.168.1.1"));
        link.apply();
        QVERIFY(link.applying());
        QCOMPARE(link.addressNotice(), QString("Setting the address…"));
        QTRY_COMPARE(link.addressNotice(), QString("Address set."));
        QVERIFY(!link.applying());
        QCOMPARE(seen.size(), 3);
        QVERIFY(seen.at(1).contains(QStringLiteral("modify")));
        QVERIFY(seen.at(1).contains(QStringLiteral("192.168.1.50/24")));
        QVERIFY(seen.at(1).contains(QStringLiteral("Home Wi-Fi")));
        QVERIFY(seen.at(2).contains(QStringLiteral(" up ")));
    }

    void applyValidatesBeforeTouchingTheNetwork()
    {
        int calls = 0;
        NetBins bins;
        bins.nmcli = QStringLiteral("nmcli");
        Link link(bins, [&](const QString &, const QStringList &, int *code, QString *, QString *) {
            ++calls;
            *code = 0;
        }, [] { return QVector<Nic>{Nic{QStringLiteral("enp0s3"), QStringLiteral("wired"), QStringLiteral("172.30.0.8"), QStringLiteral("255.255.255.0"), QStringLiteral("172.30.0.1")}}; });
        link.setAddress(QStringLiteral("10.0.0.1"));
        link.setMask(QStringLiteral("255.255.255.0"));
        link.setGateway(QStringLiteral("10.1.0.1"));
        link.apply();
        QCOMPARE(calls, 0);
        QCOMPARE(link.addressError(), QString("The gateway is not on that subnet."));
        QVERIFY(!link.applying());
        link.setAddress(QStringLiteral("10.0.0.5"));
        QCOMPARE(link.addressError(), QString());
        link.setGateway(QString());
        link.apply();
        QCOMPARE(link.addressError(), QString("Set the address, mask, and gateway."));
        QCOMPARE(calls, 0);
    }

    void applyAsksForAnAdministratorWithoutPkexec()
    {
        int calls = 0;
        NetBins bins;
        bins.ip = QStringLiteral("/sbin/ip");
        Link link(bins, [&](const QString &, const QStringList &, int *code, QString *, QString *) {
            ++calls;
            *code = 0;
        }, [] { return QVector<Nic>{Nic{QStringLiteral("enp0s3"), QStringLiteral("wired"), QString(), QString(), QString()}}; });
        link.setAddress(QStringLiteral("192.168.1.50"));
        link.setMask(QStringLiteral("255.255.255.0"));
        link.setGateway(QStringLiteral("192.168.1.1"));
        link.apply();
        QCOMPARE(calls, 0);
        QVERIFY(!link.applying());
        QCOMPARE(link.addressError(), QString("This needs administrator permission."));

        NetBins none;
        Link bare(none, {}, [] { return QVector<Nic>{Nic{QStringLiteral("enp0s3"), QStringLiteral("wired"), QString(), QString(), QString()}}; });
        bare.setAddress(QStringLiteral("192.168.1.50"));
        bare.setMask(QStringLiteral("255.255.255.0"));
        bare.setGateway(QStringLiteral("192.168.1.1"));
        bare.apply();
        QCOMPARE(bare.addressError(), QString("No network tool is installed."));
    }

    void applyFallsBackWhenNetworkManagerIsDown()
    {
        QStringList seen;
        NetBins bins;
        bins.nmcli = QStringLiteral("nmcli");
        bins.ip = QStringLiteral("/usr/sbin/ip");
        bins.pkexec = QStringLiteral("/usr/bin/pkexec");
        bins.shell = QStringLiteral("/bin/sh");
        Link link(bins, [&](const QString &program, const QStringList &args, int *code, QString *out, QString *err) {
            seen << program + QLatin1Char(' ') + args.join(QLatin1Char(' '));
            if (args.contains(QStringLiteral("device"))) {
                *code = 8;
                *err = QStringLiteral("Error: NetworkManager is not running.");
                return;
            }
            *code = 0;
            *out = QString();
        }, [] { return QVector<Nic>{Nic{QStringLiteral("enp0s3"), QStringLiteral("wired"), QString(), QString(), QString()}}; });
        link.setAddress(QStringLiteral("192.168.1.50"));
        link.setMask(QStringLiteral("255.255.255.0"));
        link.setGateway(QStringLiteral("192.168.1.1"));
        link.apply();
        QTRY_COMPARE(link.addressNotice(), QString("Address set."));
        QCOMPARE(seen.size(), 2);
        QVERIFY(seen.at(1).startsWith(QStringLiteral("/usr/bin/pkexec")));
        QVERIFY(seen.at(1).contains(QStringLiteral("192.168.1.50/24")));
    }

    void wirelessWithoutAProfileExplainsWhy()
    {
        QStringList seen;
        NetBins bins;
        bins.nmcli = QStringLiteral("nmcli");
        Link link(bins, [&](const QString &program, const QStringList &args, int *code, QString *out, QString *) {
            seen << program;
            *code = 0;
            *out = args.contains(QStringLiteral("device")) ? QStringLiteral("--\n") : QString();
        }, [] { return QVector<Nic>{Nic{QStringLiteral("wlan0"), QStringLiteral("wireless"), QString(), QString(), QString()}}; });
        link.setAddress(QStringLiteral("192.168.1.50"));
        link.setMask(QStringLiteral("255.255.255.0"));
        link.setGateway(QStringLiteral("192.168.1.1"));
        link.apply();
        QTRY_COMPARE(link.addressError(), QString("Join the network once, then set the address."));
        QCOMPARE(seen.size(), 1);

        int adds = 0;
        Link wired(bins, [&](const QString &, const QStringList &args, int *code, QString *out, QString *) {
            if (args.contains(QStringLiteral("add")))
                ++adds;
            *code = 0;
            *out = args.contains(QStringLiteral("device")) ? QString() : QString();
        }, [] { return QVector<Nic>{Nic{QStringLiteral("enp0s3"), QStringLiteral("wired"), QString(), QString(), QString()}}; });
        wired.setAddress(QStringLiteral("192.168.1.50"));
        wired.setMask(QStringLiteral("255.255.255.0"));
        wired.setGateway(QStringLiteral("192.168.1.1"));
        wired.apply();
        QTRY_COMPARE(wired.addressNotice(), QString("Address set."));
        QCOMPARE(adds, 1);
    }

    void nmcliPermissionDoesNotRunIp()
    {
        QStringList programs;
        NetBins bins;
        bins.nmcli = QStringLiteral("nmcli");
        bins.ip = QStringLiteral("/sbin/ip");
        bins.pkexec = QStringLiteral("/usr/bin/pkexec");
        bins.shell = QStringLiteral("/bin/sh");
        Link link(bins, [&](const QString &program, const QStringList &args, int *code, QString *out, QString *err) {
            programs << program;
            if (args.contains(QStringLiteral("modify"))) {
                *code = 4;
                *err = QStringLiteral("Error: Insufficient privileges");
                return;
            }
            *code = 0;
            *out = QStringLiteral("Wired\n");
        }, [] { return QVector<Nic>{Nic{QStringLiteral("enp0s3"), QStringLiteral("wired"), QStringLiteral("192.168.1.20"), QStringLiteral("255.255.255.0"), QStringLiteral("192.168.1.1")}}; });
        link.setAddress(QStringLiteral("192.168.1.50"));
        link.setMask(QStringLiteral("255.255.255.0"));
        link.setGateway(QStringLiteral("192.168.1.1"));
        link.apply();
        QTRY_COMPARE(link.addressError(), QString("This needs administrator permission."));
        QVERIFY(!programs.contains(QStringLiteral("/sbin/ip")));
        QVERIFY(!programs.contains(QStringLiteral("/usr/bin/pkexec")));
    }

    void pingReturnsBeforeTheReply()
    {
        QStringList args;
        NetBins bins;
        bins.ping = QStringLiteral("ping");
        Link link(bins, [&](const QString &, const QStringList &arguments, int *code, QString *out, QString *) {
            args = arguments;
            *code = 0;
            *out = QStringLiteral("64 bytes from 192.0.2.10: icmp_seq=1 ttl=64 time=1.25 ms\n");
        }, [] { return QVector<Nic>{}; });
        link.setPingAddress(QStringLiteral("not an ip"));
        link.ping();
        QCOMPARE(link.pingError(), QString("The address is not a valid IP."));
        link.setPingAddress(QString());
        link.ping();
        QCOMPARE(link.pingError(), QString("Set an address to ping."));
        link.setPingAddress(QStringLiteral("192.0.2.10"));
        link.ping();
        QVERIFY(link.pinging());
        QCOMPARE(link.pingNotice(), QString("Checking…"));
        QTRY_COMPARE(link.pingNotice(), QString("Replied in 1.25 ms."));
        QVERIFY(!link.pinging());
        QCOMPARE(args, QStringList({QStringLiteral("-n"), QStringLiteral("-c"), QStringLiteral("1"), QStringLiteral("-W"), QStringLiteral("2"), QStringLiteral("192.0.2.10")}));

        Link again(bins, [&](const QString &, const QStringList &, int *code, QString *out, QString *) {
            *code = 1;
            *out = QStringLiteral("1 packets transmitted, 0 received, 100% packet loss\n");
        }, [] { return QVector<Nic>{}; });
        again.setPingAddress(QStringLiteral("192.0.2.10"));
        again.ping();
        QTRY_COMPARE(again.pingError(), QString("No reply."));

        Link missing(NetBins{}, {}, [] { return QVector<Nic>{}; });
        missing.setPingAddress(QStringLiteral("192.0.2.10"));
        missing.ping();
        QCOMPARE(missing.pingError(), QString("ping is not installed."));
    }

    void refreshKeepsATypedAddress()
    {
        const auto source = [] {
            return QVector<Nic>{Nic{QStringLiteral("enp0s3"), QStringLiteral("wired"), QStringLiteral("172.30.0.8"),
                                    QStringLiteral("255.255.255.0"), QStringLiteral("172.30.0.1")}};
        };
        Link link(NetBins{}, {}, source);
        QCOMPARE(link.address(), QString("172.30.0.8"));
        QCOMPARE(link.interfaces().size(), 1);
        link.setAddress(QStringLiteral("10.1.1.1"));
        link.refresh();
        QCOMPARE(link.address(), QString("10.1.1.1"));
        link.setIndex(0);
        QCOMPARE(link.address(), QString("172.30.0.8"));
    }

    void liveInterfacesArePhysical()
    {
        const auto nics = readSystemNics();
        for (const auto &nic : nics) {
            QVERIFY(nic.kind == QLatin1String("wired") || nic.kind == QLatin1String("wireless"));
            QVERIFY(validInterfaceName(nic.name));
            QVERIFY(!nic.name.startsWith(QStringLiteral("docker")));
            QVERIFY(!nic.name.startsWith(QStringLiteral("veth")));
            QVERIFY(!nic.name.startsWith(QStringLiteral("br-")));
        }
    }

    void migratesTheOldConfigDirectoryOnce()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString oldDir = root.filePath(QStringLiteral("pocket"));
        const QString newDir = root.filePath(QStringLiteral("omypocket"));
        QVERIFY(QDir().mkpath(oldDir));
        QVERIFY(write(oldDir + QStringLiteral("/phone.json"), QByteArrayLiteral("{\"user\":\"u0\"}")));

        QVERIFY(migrateConfigDirectory(oldDir, newDir));
        QVERIFY(!QFileInfo::exists(oldDir));
        QFile moved(newDir + QStringLiteral("/phone.json"));
        QVERIFY(moved.open(QIODevice::ReadOnly));
        QCOMPARE(moved.readAll(), QByteArrayLiteral("{\"user\":\"u0\"}"));

        QVERIFY(QDir().mkpath(oldDir));
        QVERIFY(write(oldDir + QStringLiteral("/phone.json"), QByteArrayLiteral("{\"user\":\"old\"}")));
        QVERIFY(!migrateConfigDirectory(oldDir, newDir));
        QVERIFY(QFileInfo::exists(oldDir + QStringLiteral("/phone.json")));
        QVERIFY(moved.seek(0));
        QCOMPARE(moved.readAll(), QByteArrayLiteral("{\"user\":\"u0\"}"));
        QVERIFY(!migrateConfigDirectory(root.filePath(QStringLiteral("missing")), root.filePath(QStringLiteral("also-missing"))));
    }

    void appearanceDefaultsToDarkAndRemembersLight()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("theme"));
        Appearance first(path);
        QCOMPARE(first.dark(), true);
        first.setDark(false);
        QCOMPARE(first.dark(), false);
        Appearance second(path);
        QCOMPARE(second.dark(), false);
        second.setDark(true);
        Appearance third(path);
        QCOMPARE(third.dark(), true);
        second.setDark(false);
        QCOMPARE(second.dark(), false);
    }

    void desktopFileNamesEveryLanguage()
    {
        QFile locales(qEnvironmentVariable("OMARCHY_PATH", "/usr/share/omarchy") + "/default/i18n/locales.json");
        QVERIFY(locales.open(QIODevice::ReadOnly));
        const QJsonObject registry = QJsonDocument::fromJson(locales.readAll()).object();
        QFile desktop(QFileInfo(__FILE__).dir().filePath(QStringLiteral("../pkgbuild/omypocket.desktop")));
        QVERIFY(desktop.open(QIODevice::ReadOnly));
        const QString body = QString::fromUtf8(desktop.readAll());
        QVERIFY(body.contains(QStringLiteral("Exec=omypocket")));
        QVERIFY(body.contains(QStringLiteral("Icon=omypocket")));
        QVERIFY(body.contains(QStringLiteral("StartupWMClass=omypocket")));
        for (auto it = registry.begin(); it != registry.end(); ++it) {
            if (it.key() == QLatin1String("en"))
                continue;
            const QString code = QString(it.key()).replace(QLatin1Char('-'), QLatin1Char('_'));
            QVERIFY2(body.contains(QStringLiteral("Name[") + code + QStringLiteral("]=OmyPocket")), qPrintable(code));
            QVERIFY2(body.contains(QStringLiteral("Comment[") + code + QStringLiteral("]=")), qPrintable(code));
        }
    }

private:
    static Phone sample()
    {
        Phone phone;
        phone.user = QStringLiteral("u0_a123");
        phone.host = QStringLiteral("192.0.2.10");
        phone.port = 8022;
        return phone;
    }

    static bool write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        return file.write(contents) == contents.size();
    }
};

QTEST_MAIN(OmyPocketTests)
#include "omypocket_tests.moc"
