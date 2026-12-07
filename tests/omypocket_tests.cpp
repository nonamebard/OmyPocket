#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "phone.h"
#include "theme.h"
#include "translator.h"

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
                                  QStringLiteral("cli.cpp"), QStringLiteral("phone.cpp")};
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
