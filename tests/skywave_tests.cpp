#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include "earthtiles.h"
#include "globemath.h"
#include "globeview.h"
#include "player.h"
#include "stationstore.h"
#include "theme.h"
#include "translator.h"

namespace {

// A trimmed Radio Browser page: two stations with coordinates in Germany,
// a third one there, two in Andorra without any (and no other Andorran
// station has coordinates), one with no country, and one without a URL.
QByteArray page() {
    QFile file(SRCDIR "/page.json");
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QHash<QString, QPointF> centroids() { return {{"AD", QPointF(42.546245, 1.601554)}, {"DE", QPointF(51.1657, 10.4515)}}; }

StationList placedPage() {
    StationList stations = StationStore::parse(page());
    StationStore::place(stations, centroids());
    return stations;
}

int find(const StationList &stations, const QString &uuid) {
    for (int i = 0; i < stations.size(); ++i)
        if (stations[i].uuid == uuid)
            return i;
    return -1;
}

void write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
}

} // namespace

class SkywaveTests : public QObject {
    Q_OBJECT

private slots:
    void parseKeepsPlayableStations() {
        const StationList stations = StationStore::parse(page());
        QCOMPARE(stations.size(), 6); // "Broken" has no URL at all.
        const Station &alpha = stations[find(stations, "a")];
        QCOMPARE(alpha.name, QString("Alpha FM"));
        QCOMPARE(alpha.countryCode, QString("DE"));
        QVERIFY(alpha.exact);
        QCOMPARE(alpha.lat, 52.52);
        // url_resolved empty: falls back to url.
        QCOMPARE(stations[find(stations, "b")].url, QString("https://b.example/live"));
        // (0, 0) is a missing location, not a station in the Gulf of Guinea.
        QVERIFY(!stations[find(stations, "e")].exact);
    }

    void placePutsACountrysStationsOnOnePoint() {
        const StationList stations = placedPage();
        const Station &delta = stations[find(stations, "d")], &epsilon = stations[find(stations, "e")];
        QVERIFY(delta.placed() && epsilon.placed());
        QVERIFY(!delta.exact && !epsilon.exact);
        // Both on Andorra's point, from the centroid table.
        QCOMPARE(delta.lat, 42.546245);
        QCOMPARE(delta.lon, 1.601554);
        QCOMPARE(epsilon.lat, delta.lat);
        QCOMPARE(epsilon.lon, delta.lon);
        // No country, no place on the globe.
        QVERIFY(!stations[find(stations, "f")].placed());
        // Exact coordinates are left alone.
        QCOMPARE(stations[find(stations, "c")].lat, 50.11);
    }

    void globeShowsOnePointPerCountry() {
        QTemporaryDir dir;
        StationStore store(dir.filePath("cache"), dir.filePath("data"), ":/none");
        StationList stations = StationStore::parse(page());
        StationStore::place(stations, centroids());
        store.setStations(stations);
        const auto &shown = store.shown();
        // Every exact station, and Andorra once: as Epsilon, its most popular.
        QVERIFY(shown[store.indexOf("a")] && shown[store.indexOf("b")] && shown[store.indexOf("c")]);
        QVERIFY(shown[store.indexOf("e")]);
        QVERIFY(!shown[store.indexOf("d")]);
        QVERIFY(!shown[store.indexOf("f")]);
        QCOMPARE(store.station(store.indexOf("e"))["spotCount"].toInt(), 2);
        QCOMPARE(store.station(store.indexOf("a"))["spotCount"].toInt(), 1);
        // Picking Andorra's point lists Andorra's stations, most popular first.
        const QVariantList andorra = store.nearby(store.indexOf("d"));
        QCOMPARE(andorra.size(), 2);
        QCOMPARE(andorra[0].toMap()["uuid"].toString(), QString("d"));
        QCOMPARE(andorra[1].toMap()["uuid"].toString(), QString("e"));
        // Near Berlin: the German stations and Andorra's single point.
        const QVariantList berlin = store.nearby(store.indexOf("a"));
        QCOMPARE(berlin.size(), 4);
        QCOMPARE(berlin.last().toMap()["uuid"].toString(), QString("e"));
    }

    void placePrefersTheCountrysOwnStations() {
        StationList stations = StationStore::parse(page());
        Station extra;
        extra.uuid = "x";
        extra.name = "Extra";
        extra.url = "https://x.example";
        extra.countryCode = "DE";
        stations.append(extra);
        StationStore::place(stations, centroids());
        // The median of Berlin, Munich and Frankfurt, not the centroid table.
        const Station &placed = stations.last();
        QCOMPARE(placed.lat, 50.11);
        QCOMPARE(placed.lon, 11.58);
    }

    void searchRanksNameMatchesFirst() {
        const StationList stations = placedPage();
        QVector<int> hits = StationStore::searchIndices(stations, "jazz", 10);
        QCOMPARE(hits.size(), 2);
        // "Beta Jazz" has it in the name; Alpha only in its tags.
        QCOMPARE(stations[hits[0]].uuid, QString("b"));
        QCOMPARE(stations[hits[1]].uuid, QString("a"));
        // Every word has to match somewhere.
        hits = StationStore::searchIndices(stations, "jazz andorra", 10);
        QVERIFY(hits.isEmpty());
        hits = StationStore::searchIndices(stations, "andorra", 10);
        QCOMPARE(hits.size(), 2);
        QVERIFY(StationStore::searchIndices(stations, "   ", 10).isEmpty());
    }

    void nearestFindsNeighbours() {
        const StationList stations = placedPage();
        // From Berlin: Berlin itself, then Frankfurt and Munich before Andorra.
        const QVector<int> near = StationStore::nearestIndices(stations, 52.5, 13.4, 3);
        QCOMPARE(stations[near[0]].uuid, QString("a"));
        QVERIFY(stations[near[1]].countryCode == "DE" && stations[near[2]].countryCode == "DE");
        // The unplaced station is never returned.
        for (int i : StationStore::nearestIndices(stations, 0, 0, 100))
            QVERIFY(stations[i].placed());
    }

    void cacheRoundTrips() {
        const StationList stations = placedPage();
        const StationList back = StationStore::deserialize(StationStore::serialize(stations));
        QCOMPARE(back.size(), stations.size());
        for (int i = 0; i < stations.size(); ++i) {
            QCOMPARE(back[i].uuid, stations[i].uuid);
            QCOMPARE(back[i].name, stations[i].name);
            QCOMPARE(back[i].exact, stations[i].exact);
            QCOMPARE(back[i].placed(), stations[i].placed());
        }
        QVERIFY(StationStore::deserialize("not a cache").isEmpty());
    }

    void favoritesPersist() {
        QTemporaryDir dir;
        {
            StationStore store(dir.filePath("cache"), dir.filePath("data"), ":/none");
            store.setStations(placedPage());
            const int beta = store.indexOf("b");
            QVERIFY(!store.isFavorite(beta));
            store.toggleFavorite(beta);
            QVERIFY(store.isFavorite(beta));
            QCOMPARE(store.favorites().size(), 1);
        }
        StationStore again(dir.filePath("cache"), dir.filePath("data"), ":/none");
        again.setStations(placedPage());
        QVERIFY(again.isFavorite(again.indexOf("b")));
        again.toggleFavorite(again.indexOf("b"));
        QVERIFY(again.favorites().isEmpty());
    }

    void stationMapDescribesAStation() {
        QTemporaryDir dir;
        StationStore store(dir.filePath("cache"), dir.filePath("data"), ":/none");
        store.setStations(placedPage());
        const QVariantMap alpha = store.station(store.indexOf("a"));
        QCOMPARE(alpha["name"].toString(), QString("Alpha FM"));
        QCOMPARE(alpha["tags"].toString(), QString("pop, rock, news")); // first three
        QVERIFY(alpha["exact"].toBool());
        QCOMPARE(store.mappedCount(), 5);
        QVERIFY(store.station(-1).isEmpty());
        QVERIFY(store.nearby(store.indexOf("f")).isEmpty()); // nowhere to be near
    }

    void viewProjectionRoundTrips() {
        using namespace globemath;
        const View view(37.5, -122.25);
        // The centre of the view is the point facing the viewer.
        const Vec3 center = view.toView(fromLatLon(37.5, -122.25));
        QVERIFY(std::abs(center.x) < 1e-9 && std::abs(center.y) < 1e-9 && std::abs(center.z - 1) < 1e-9);
        // East of the centre is to the right, north is up.
        QVERIFY(view.toView(fromLatLon(37.5, -120)).x > 0);
        QVERIFY(view.toView(fromLatLon(40, -122.25)).y > 0);
        // toWorld undoes toView.
        const Vec3 tokyo = fromLatLon(35.68, 139.69);
        const Vec3 back = view.toWorld(view.toView(tokyo));
        QVERIFY(std::abs(latOf(back) - 35.68) < 1e-9 && std::abs(lonOf(back) - 139.69) < 1e-9);
        QVERIFY(std::abs(distanceKm(48.8566, 2.3522, 51.5074, -0.1278) - 344) < 5); // Paris–London
    }

    void tilesFollowEoxGrid() {
        // EOX's WGS84 matrix: 16 x 8 tiles at level 3 (the bundled map),
        // 16384 x 8192 at level 13.
        QCOMPARE(EarthTiles::columns(3), 16);
        QCOMPARE(EarthTiles::rows(3), 8);
        QCOMPARE(EarthTiles::columns(13), 16384);
        QCOMPARE(EarthTiles::rows(13), 8192);
        QCOMPARE(EarthTiles::tileDegrees(1), 90.0);
        // Keys keep level, row and column apart even at the finest level.
        const quint64 key = EarthTiles::key(13, 8191, 16383);
        QCOMPARE(EarthTiles::levelOf(key), 13);
        QCOMPARE(EarthTiles::rowOf(key), 8191);
        QCOMPARE(EarthTiles::columnOf(key), 16383);
        QCOMPARE(EarthTiles::url(13, 2236, 8840),
                 QString("https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2025/default/WGS84/13/2236/8840.jpg"));
    }

    void tileLevelMatchesTheScreen() {
        // The whole globe in view: the bundled image is enough.
        QCOMPARE(EarthTiles::levelFor(5), 0);
        // Finer screens get finer tiles, never coarser than the screen.
        for (double ppd : {20.0, 60.0, 200.0, 1500.0, 9000.0}) {
            const int level = EarthTiles::levelFor(ppd);
            QVERIFY(level >= EarthTiles::kMinLevel && level <= EarthTiles::kMaxLevel);
            QVERIFY(EarthTiles::kTileSize / EarthTiles::tileDegrees(level) >= ppd);
            if (level > EarthTiles::kMinLevel)
                QVERIFY(EarthTiles::kTileSize / EarthTiles::tileDegrees(level - 1) < ppd);
        }
        // Past the finest level it stays there.
        QCOMPARE(EarthTiles::levelFor(10000), EarthTiles::kMaxLevel);
    }

    void tilesLoadFromDisk() {
        QTemporaryDir dir;
        EarthTiles tiles(dir.path(), false);
        const quint64 key = EarthTiles::key(9, 300, 900);
        QDir(dir.path()).mkpath("9/300");
        QImage image(256, 256, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.filePath("9/300/900.jpg"), "JPEG"));
        QVERIFY(!tiles.tile(key));
        QSignalSpy ready(&tiles, &EarthTiles::tileReady);
        tiles.request({key, EarthTiles::key(9, 300, 901)}); // the second isn't there, and offline
        QTRY_COMPARE(ready.count(), 1);
        QVERIFY(tiles.tile(key));
        QCOMPARE(tiles.tile(key)->size(), QSize(256, 256));
        QVERIFY(!tiles.tile(EarthTiles::key(9, 300, 901)));
    }

    void citiesParse() {
        const QByteArray tsv = "# header\nTokyo\t35.6895\t139.6917\t8336599\t2\n"
                               "Gandia\t38.9667\t-0.1833\t73829\t0\nbroken line\n";
        const auto cities = GlobeView::parseCities(tsv);
        QCOMPARE(cities.size(), 2);
        QCOMPARE(cities[0].name, QString("Tokyo"));
        QCOMPARE(cities[0].kind, 2);
        QCOMPARE(cities[1].population, 73829);
        QVERIFY(std::abs(globemath::latOf(cities[1].position) - 38.9667) < 1e-9);
    }

    void shippedCitiesAreBiggestFirst() {
        QFile file(SRCDIR "/../src/assets/cities.tsv");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto cities = GlobeView::parseCities(file.readAll());
        QVERIFY(cities.size() > 30000);
        for (int i = 1; i < cities.size(); ++i)
            QVERIFY(cities[i - 1].population >= cities[i].population);
        // Every country's capital is marked, Moscow among them.
        bool moscow = false;
        for (const auto &city : cities)
            if (city.name == "Moscow" && city.kind == 2)
                moscow = true;
        QVERIFY(moscow);
    }

    void moreCitiesAsYouZoomIn() {
        QVERIFY(GlobeView::labelThreshold(1) >= 1000000);
        QVERIFY(GlobeView::labelThreshold(5) < GlobeView::labelThreshold(2));
        QCOMPARE(GlobeView::labelThreshold(100), 15000);
    }

    void icyTitleParses() {
        QCOMPARE(Player::parseIcyTitle(QByteArray("StreamTitle='Artist - Song';StreamUrl='';") + QByteArray(5, '\0')),
                 QString("Artist - Song"));
        QCOMPARE(Player::parseIcyTitle("StreamTitle='CV%20Makkelijk%20Zat - Los%20';"), QString("CV Makkelijk Zat - Los"));
        QVERIFY(Player::parseIcyTitle("nothing here").isEmpty());
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Live").isNull());
    }

    void shippedCatalogsCoverEveryString() {
        // Every catalog has every string Russian has, and each counted string
        // carries the plural forms its language needs.
        auto load = [](const QString &code) {
            QFile file(QString(SRCDIR "/../src/i18n/%1.json").arg(code));
            if (!file.open(QIODevice::ReadOnly))
                return QJsonObject();
            return QJsonDocument::fromJson(file.readAll()).object();
        };
        const QJsonObject ru = load("ru");
        QVERIFY(!ru.isEmpty());
        const QStringList ruKeys = ru.keys();
        const QSet<QString> expected(ruKeys.begin(), ruKeys.end());
        for (const QString &code : {"es", "de", "fr", "it", "pt", "nl", "sv", "pl", "uk", "tr", "ar", "zh-CN",
                                    "ja", "ko"}) {
            const QJsonObject catalog = load(code);
            const QStringList keys = catalog.keys();
            QVERIFY2(QSet<QString>(keys.begin(), keys.end()) == expected, qPrintable(code));
            const QJsonObject stations = catalog.value("%Ln stations").toObject();
            for (long long n : {0LL, 1LL, 2LL, 3LL, 5LL, 11LL, 21LL, 22LL, 25LL, 100LL, 1000000LL}) {
                const QString form = Translator::pluralCategory(code, n);
                QVERIFY2(stations.contains(form) || stations.contains("other"),
                         qPrintable(code + ": no " + form));
            }
        }
        for (const char *form : {"one", "few", "many"})
            QVERIFY(ru.value("%Ln stations").toObject().contains(form));
    }

    void chosenLanguageWinsOverOmarchy() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/es.json", R"({"Live": "En directo"})");
        write(dir.path() + "/ru.json", R"({"Live": "В эфире"})");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("ru"));
        QSignalSpy changed(&translator, &Translator::changed);
        translator.setChosenLanguage("es");
        QCOMPARE(translator.language(), QString("es"));
        QCOMPARE(translator.translate("Main", "Live"), QString("En directo"));
        QCOMPARE(changed.count(), 1);
        // Empty follows Omarchy again; nonsense is ignored as empty.
        translator.setChosenLanguage("");
        QCOMPARE(translator.language(), QString("ru"));
        translator.setChosenLanguage("../../etc");
        QCOMPARE(translator.language(), QString("ru"));
    }

    void translatorPicksRussianPlurals() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        QFile::copy(SRCDIR "/../src/i18n/ru.json", dir.path() + "/ru.json");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%Ln stations", nullptr, 21), QString("%Ln станция"));
        QCOMPARE(translator.translate("Main", "%Ln stations", nullptr, 22), QString("%Ln станции"));
        QCOMPARE(translator.translate("Main", "%Ln stations", nullptr, 25), QString("%Ln станций"));
    }
};

QTEST_MAIN(SkywaveTests)
#include "skywave_tests.moc"
