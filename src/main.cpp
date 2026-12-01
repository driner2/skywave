// skywave — every radio station in the world on a 3D globe; pick one and listen.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "globeview.h"
#include "player.h"
#include "stationstore.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("skywave");
    app.setOrganizationName("skywave");
    app.setApplicationVersion("0.1.2");

    // Matches the window to skywave.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("skywave");
    app.setWindowIcon(QIcon::fromTheme("skywave"));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    StationStore stations;
    Player player;

    qmlRegisterType<GlobeView>("Skywave", 1, 0, "EarthGlobe");
    qmlRegisterUncreatableType<StationStore>("Skywave", 1, 0, "StationStore", "Provided by the app");

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("stations", &stations);
    engine.rootContext()->setContextProperty("player", &player);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    stations.load();
    return app.exec();
}
