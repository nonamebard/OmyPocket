// OmyPocket — SSH into the Android phone in your pocket.

#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "appearance.h"
#include "backend.h"
#include "cli.h"
#include "link.h"
#include "phone.h"
#include "rdp.h"
#include "theme.h"
#include "translator.h"
#include "vnc.h"

static void installOutfit()
{
    const QStringList faces{QStringLiteral(":/fonts/Outfit-Regular.ttf"),
                            QStringLiteral(":/fonts/Outfit-SemiBold.ttf"),
                            QStringLiteral(":/fonts/Outfit-Bold.ttf")};
    QString family;
    for (const auto &face : faces) {
        const int id = QFontDatabase::addApplicationFont(face);
        if (id >= 0 && family.isEmpty())
            family = QFontDatabase::applicationFontFamilies(id).value(0);
    }
    if (!family.isEmpty())
        QGuiApplication::setFont(QFont(family));
}

int main(int argc, char *argv[])
{
    QStringList arguments;
    arguments.reserve(argc);
    for (int i = 0; i < argc; ++i)
        arguments << QString::fromLocal8Bit(argv[i]);
    const QString command = arguments.value(1);
    if (isCliCommand(command) || command == QLatin1String("--help") || command == QLatin1String("-h")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QGuiApplication app(argc, argv);
        QGuiApplication::setApplicationName(QStringLiteral("omypocket"));
        QGuiApplication::setApplicationVersion(QStringLiteral("2.0.0a"));
        Translator translator;
        app.installTranslator(&translator);
        return runCli(arguments);
    }

    // `omypocket open` is the window. Drop the word so Qt does not warn about it.
    QVector<QByteArray> owned;
    owned.append(arguments.value(0).toLocal8Bit());
    for (int i = 1; i < arguments.size(); ++i) {
        if (i == 1 && command == QLatin1String("open"))
            continue;
        owned.append(arguments.at(i).toLocal8Bit());
    }
    QVector<char *> av;
    av.reserve(owned.size());
    for (auto &item : owned)
        av.append(item.data());
    int count = int(av.size());

    QGuiApplication app(count, av.data());
    QGuiApplication::setApplicationName(QStringLiteral("omypocket"));
    QGuiApplication::setApplicationVersion(QStringLiteral("2.0.0a"));
    QGuiApplication::setOrganizationName(QStringLiteral("omypocket"));
    // Matches the window to omypocket.desktop, so the compositor and the launcher
    // pick up the installed icon. The bundled copy is used before install.
    QGuiApplication::setDesktopFileName(QStringLiteral("omypocket"));
    QGuiApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("omypocket"),
                                                    QIcon(QStringLiteral(":/omypocket.svg"))));

    installOutfit();
    QQuickStyle::setStyle(QStringLiteral("Material"));

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Appearance appearance;
    Backend backend(phoneConfigPath());
    Link link;
    // Bring a pre-encryption config forward to the shared location before the
    // Rdp object loads, so its first read already sees the migrated file.
    migrateLegacyRdpConfig();
    Rdp rdp(rdpConfigPath());
    Vnc vnc(vncConfigPath());
    // Make the bundled Omarchy bar plugin available. Ignore failure silently:
    // the app still works without the bar launcher.
    QString pluginError;
    if (!installRdpBarPlugin(QStringLiteral(":/plugins/imine.rdp"), rdpBarPluginTargetDir(), &pluginError))
        qWarning("could not install the RDP bar plugin: %s", qPrintable(pluginError));

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::retranslate);
    QObject::connect(&translator, &Translator::changed, &link, &Link::retranslate);
    QObject::connect(&translator, &Translator::changed, &rdp, &Rdp::retranslate);
    QObject::connect(&translator, &Translator::changed, &vnc, &Vnc::retranslate);
    engine.rootContext()->setContextProperty(QStringLiteral("translator"), &translator);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("appearance"), &appearance);
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("link"), &link);
    engine.rootContext()->setContextProperty(QStringLiteral("rdp"), &rdp);
    engine.rootContext()->setContextProperty(QStringLiteral("vnc"), &vnc);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
