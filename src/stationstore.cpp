#include "stationstore.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>

namespace {

constexpr int kPageSize = 10000;
constexpr int kCacheVersion = 2;
constexpr qint64 kRefreshAfterSeconds = 7 * 24 * 3600;

bool validCoordinates(double lat, double lon) {
    if (qIsNaN(lat) || qIsNaN(lon) || std::abs(lat) > 90 || std::abs(lon) > 180)
        return false;
    // Radio Browser has stations at exactly (0, 0) whose coordinates were
    // never filled in; nothing broadcasts from that patch of ocean.
    return !(lat == 0 && lon == 0);
}

double median(QVector<double> values) {
    std::sort(values.begin(), values.end());
    const int n = values.size();
    return n % 2 ? values[n / 2] : (values[n / 2 - 1] + values[n / 2]) / 2;
}

} // namespace

StationStore::StationStore(const QString &cacheDirectory, const QString &dataDirectory,
                           const QString &centroidsPath, QObject *parent)
    : QObject(parent),
      m_cacheDirectory(!cacheDirectory.isEmpty()
                           ? cacheDirectory
                           : QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/skywave"),
      m_dataDirectory(!dataDirectory.isEmpty()
                          ? dataDirectory
                          : QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/skywave"),
      m_centroids(loadCentroids(centroidsPath)) {
    connect(&m_parser, &QFutureWatcher<StationList>::finished, this, [this] {
        StationList stations = m_parser.result();
        const bool downloaded = m_downloading;
        m_downloading = false;
        m_pages.clear();
        if (stations.isEmpty()) {
            if (downloaded)
                setStatus(false, 0, tr("Radio Browser sent no stations."));
            else
                // An unreadable or outdated cache: fetch a fresh list instead.
                QMetaObject::invokeMethod(this, &StationStore::refresh, Qt::QueuedConnection);
            return;
        }
        if (downloaded) {
            QDir().mkpath(m_cacheDirectory);
            QSaveFile file(cachePath());
            if (file.open(QIODevice::WriteOnly)) {
                file.write(serialize(stations));
                file.commit();
            }
        }
        setStations(std::move(stations));
        setStatus(false, 1, {});
    });
    loadFavorites();
}

const QStringList &StationStore::servers() {
    // Radio Browser's mirrors; when one is down the next one is tried.
    static const QStringList list{"https://de1.api.radio-browser.info", "https://de2.api.radio-browser.info",
                                  "https://fi1.api.radio-browser.info", "https://nl1.api.radio-browser.info"};
    return list;
}

QByteArray StationStore::userAgent() {
    const QString version = QCoreApplication::applicationVersion();
    return "Skywave/" + (version.isEmpty() ? QByteArray("dev") : version.toUtf8());
}

QString StationStore::cachePath() const { return m_cacheDirectory + "/stations.bin"; }

void StationStore::setStatus(bool loading, double progress, const QString &error) {
    if (loading == m_loading && progress == m_progress && error == m_error)
        return;
    m_loading = loading;
    m_progress = progress;
    m_error = error;
    emit statusChanged();
}

void StationStore::load() {
    const QFileInfo cache(cachePath());
    const bool stale = !cache.exists() ||
                       cache.lastModified().secsTo(QDateTime::currentDateTime()) > kRefreshAfterSeconds;
    if (cache.exists()) {
        const QString path = cache.absoluteFilePath();
        setStatus(true, 0, {});
        const auto centroids = m_centroids;
        m_parser.setFuture(QtConcurrent::run([path, centroids] {
            QFile file(path);
            StationList stations = file.open(QIODevice::ReadOnly) ? deserialize(file.readAll()) : StationList{};
            // Placement is cheap and may have changed since the cache was written.
            place(stations, centroids);
            return stations;
        }));
    }
    if (stale)
        QMetaObject::invokeMethod(this, [this] {
            // Wait for the cache to finish loading before downloading over it.
            if (m_parser.isRunning())
                connect(&m_parser, &QFutureWatcher<StationList>::finished, this, &StationStore::refresh,
                        Qt::SingleShotConnection);
            else
                refresh();
        }, Qt::QueuedConnection);
}

void StationStore::refresh() {
    if (m_downloading || m_parser.isRunning())
        return;
    m_downloading = true;
    m_pages.clear();
    m_offset = 0;
    m_serverIndex = 0;
    m_expected = 0;
    setStatus(true, 0, {});

    // The total, only for the progress bar; the download works without it.
    QNetworkRequest request(QUrl(servers().first() + "/json/stats"));
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    request.setTransferTimeout(10000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_expected = QJsonDocument::fromJson(reply->readAll()).object().value("stations").toInt();
        fetchPage();
    });
}

void StationStore::fetchPage() {
    const QString url = QString("%1/json/stations?hidebroken=true&limit=%2&offset=%3")
                            .arg(servers().at(m_serverIndex))
                            .arg(kPageSize)
                            .arg(m_offset);
    QNetworkRequest request{QUrl(url)};
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    request.setTransferTimeout(60000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || !body.trimmed().startsWith('[')) {
            // Try the same page on the next mirror before giving up.
            if (++m_serverIndex < servers().size()) {
                fetchPage();
                return;
            }
            m_pages.clear();
            m_downloading = false;
            setStatus(false, 0, tr("Couldn't download the station list: %1").arg(reply->errorString()));
            return;
        }
        // An empty page ("[]") means the previous one was the last.
        if (body.trimmed().size() <= 2) {
            finishDownload();
            return;
        }
        m_pages.append(body);
        m_offset += kPageSize;
        if (m_expected > 0)
            setStatus(true, std::min(0.95, double(m_offset) / m_expected), {});
        fetchPage();
    });
}

void StationStore::finishDownload() {
    if (m_pages.isEmpty()) {
        m_downloading = false;
        setStatus(false, 0, tr("Radio Browser sent no stations."));
        return;
    }
    const QList<QByteArray> pages = m_pages;
    const auto centroids = m_centroids;
    m_parser.setFuture(QtConcurrent::run([pages, centroids] {
        StationList all;
        QSet<QString> seen;
        for (const QByteArray &page : pages)
            for (Station &station : parse(page))
                if (!seen.contains(station.uuid)) {
                    seen.insert(station.uuid);
                    all.append(std::move(station));
                }
        place(all, centroids);
        return all;
    }));
}

StationList StationStore::parse(const QByteArray &json) {
    StationList out;
    const QJsonArray array = QJsonDocument::fromJson(json).array();
    out.reserve(array.size());
    for (const QJsonValue &value : array) {
        const QJsonObject o = value.toObject();
        Station s;
        s.uuid = o.value("stationuuid").toString();
        s.name = o.value("name").toString().simplified();
        s.url = o.value("url_resolved").toString().trimmed();
        if (s.url.isEmpty())
            s.url = o.value("url").toString().trimmed();
        if (s.uuid.isEmpty() || s.name.isEmpty() || s.url.isEmpty())
            continue;
        s.homepage = o.value("homepage").toString().trimmed();
        s.favicon = o.value("favicon").toString().trimmed();
        s.country = o.value("country").toString().simplified();
        s.countryCode = o.value("countrycode").toString().trimmed().toUpper();
        s.language = o.value("language").toString().simplified();
        s.tags = o.value("tags").toString().simplified();
        s.codec = o.value("codec").toString().trimmed();
        s.bitrate = o.value("bitrate").toInt();
        s.votes = o.value("votes").toInt();
        s.clicks = o.value("clickcount").toInt();
        const QJsonValue lat = o.value("geo_lat"), lon = o.value("geo_long");
        if (lat.isDouble() && lon.isDouble() && validCoordinates(lat.toDouble(), lon.toDouble())) {
            s.lat = lat.toDouble();
            s.lon = lon.toDouble();
            s.exact = true;
        }
        out.append(std::move(s));
    }
    return out;
}

QHash<QString, QPointF> StationStore::loadCentroids(const QString &path) {
    QHash<QString, QPointF> out;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return out;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        const QJsonArray pair = it.value().toArray();
        if (pair.size() == 2)
            out.insert(it.key(), QPointF(pair[0].toDouble(), pair[1].toDouble()));
    }
    return out;
}

void StationStore::place(StationList &stations, const QHash<QString, QPointF> &centroids) {
    // Each country's point is the median of its own stations' coordinates,
    // which lands where its broadcasters are rather than at the geographic
    // centre; a country with too few falls back to the centroid table.
    QHash<QString, QPair<QVector<double>, QVector<double>>> exact;
    for (const Station &s : stations)
        if (s.exact && !s.countryCode.isEmpty()) {
            exact[s.countryCode].first.append(s.lat);
            exact[s.countryCode].second.append(s.lon);
        }

    QHash<QString, QVector<int>> pending;
    for (int i = 0; i < stations.size(); ++i)
        if (!stations[i].exact && !stations[i].countryCode.isEmpty())
            pending[stations[i].countryCode].append(i);

    for (auto it = pending.begin(); it != pending.end(); ++it) {
        QPointF center;
        const auto known = exact.value(it.key());
        if (known.first.size() >= 3)
            center = QPointF(median(known.first), median(known.second));
        else if (centroids.contains(it.key()))
            center = centroids.value(it.key());
        else
            continue;

        // All of them on that one point: the globe draws it once, and
        // picking it lists the country's stations.
        for (int index : it.value()) {
            stations[index].lat = center.x();
            stations[index].lon = center.y();
        }
    }
}

void StationStore::setStations(StationList stations) {
    m_stations = std::move(stations);
    m_vectors.clear();
    m_vectors.reserve(m_stations.size());
    m_byUuid.clear();
    m_mapped = 0;
    m_shown.fill(false, m_stations.size());
    m_byCountry.clear();
    m_sharedSpot.clear();
    QHash<QString, int> representative;
    auto popularity = [this](int i) { return m_stations[i].votes + m_stations[i].clicks; };
    for (int i = 0; i < m_stations.size(); ++i) {
        const Station &s = m_stations[i];
        m_byUuid.insert(s.uuid, i);
        if (!s.countryCode.isEmpty())
            m_byCountry[s.countryCode].append(i);
        if (s.placed()) {
            m_vectors.append(globemath::fromLatLon(s.lat, s.lon));
            ++m_mapped;
            if (s.exact) {
                m_shown[i] = true;
            } else {
                // Each country's shared point is drawn once, as its most
                // popular station.
                ++m_sharedSpot[s.countryCode];
                const int current = representative.value(s.countryCode, -1);
                if (current < 0 || popularity(i) > popularity(current))
                    representative.insert(s.countryCode, i);
            }
        } else {
            m_vectors.append({qQNaN(), qQNaN(), qQNaN()});
        }
    }
    for (int i : representative)
        m_shown[i] = true;
    for (QVector<int> &list : m_byCountry)
        std::stable_sort(list.begin(), list.end(), [&](int a, int b) { return popularity(a) > popularity(b); });
    ++m_revision;
    emit stationsChanged();
    emit favoritesChanged();
}

QVariantMap StationStore::station(int index) const {
    if (index < 0 || index >= m_stations.size())
        return {};
    const Station &s = m_stations[index];
    QStringList tags = s.tags.split(',', Qt::SkipEmptyParts);
    for (QString &tag : tags)
        tag = tag.trimmed();
    if (tags.size() > 3)
        tags = tags.mid(0, 3);
    return {
        {"index", index},
        {"uuid", s.uuid},
        {"name", s.name},
        {"url", s.url},
        {"homepage", s.homepage},
        {"favicon", s.favicon},
        {"country", s.country},
        {"countryCode", s.countryCode},
        {"language", s.language},
        {"tags", tags.join(", ")},
        {"codec", s.codec},
        {"bitrate", s.bitrate},
        {"votes", s.votes},
        {"exact", s.exact},
        {"placed", s.placed()},
        {"lat", s.placed() ? s.lat : 0.0},
        {"lon", s.placed() ? s.lon : 0.0},
        {"favorite", m_favoriteSet.contains(s.uuid)},
        // How many stations share this point on the globe.
        {"spotCount", s.exact || !s.placed() ? 1 : m_sharedSpot.value(s.countryCode, 1)},
    };
}

QVector<int> StationStore::searchIndices(const StationList &stations, const QString &query, int limit) {
    const QString needle = query.simplified().toLower();
    if (needle.isEmpty())
        return {};
    const QStringList terms = needle.split(' ', Qt::SkipEmptyParts);

    QVector<QPair<double, int>> scored;
    for (int i = 0; i < stations.size(); ++i) {
        const Station &s = stations[i];
        const QString name = s.name.toLower();
        bool all = true;
        for (const QString &term : terms) {
            if (!name.contains(term) && !s.country.contains(term, Qt::CaseInsensitive) &&
                !s.tags.contains(term, Qt::CaseInsensitive) && !s.language.contains(term, Qt::CaseInsensitive) &&
                s.countryCode.compare(term, Qt::CaseInsensitive) != 0) {
                all = false;
                break;
            }
        }
        if (!all)
            continue;
        // Name matches first, then the stations people actually listen to.
        double score = std::log1p(s.votes + s.clicks);
        if (name == needle)
            score += 2000;
        else if (name.startsWith(needle))
            score += 1000;
        else if (name.contains(needle))
            score += 500;
        scored.append({score, i});
    }
    const int n = std::min<int>(limit, scored.size());
    std::partial_sort(scored.begin(), scored.begin() + n, scored.end(),
                      [](const auto &a, const auto &b) { return a.first > b.first; });
    QVector<int> out;
    out.reserve(n);
    for (int i = 0; i < n; ++i)
        out.append(scored[i].second);
    return out;
}

QVector<int> StationStore::nearestIndices(const StationList &stations, double lat, double lon, int limit,
                                          int exclude, const QVector<bool> &only) {
    const globemath::Vec3 p = globemath::fromLatLon(lat, lon);
    QVector<QPair<double, int>> scored;
    scored.reserve(stations.size());
    for (int i = 0; i < stations.size(); ++i) {
        if (i == exclude || !stations[i].placed() || (!only.isEmpty() && !only[i]))
            continue;
        const globemath::Vec3 q = globemath::fromLatLon(stations[i].lat, stations[i].lon);
        scored.append({p.x * q.x + p.y * q.y + p.z * q.z, i});
    }
    const int n = std::min<int>(limit, scored.size());
    std::partial_sort(scored.begin(), scored.begin() + n, scored.end(),
                      [](const auto &a, const auto &b) { return a.first > b.first; });
    QVector<int> out;
    out.reserve(n);
    for (int i = 0; i < n; ++i)
        out.append(scored[i].second);
    return out;
}

QVariantList StationStore::search(const QString &query, int limit) const {
    QVariantList out;
    for (int index : searchIndices(m_stations, query, limit))
        out.append(station(index));
    return out;
}

QVariantList StationStore::nearby(int index, int limit) const {
    QVariantList out;
    if (index < 0 || index >= m_stations.size() || !m_stations[index].placed())
        return out;
    out.append(station(index));
    const Station &s = m_stations[index];
    if (!s.exact) {
        // A country's shared point: that country's stations, most popular first.
        for (int i : m_byCountry.value(s.countryCode)) {
            if (out.size() >= limit)
                break;
            if (i != index)
                out.append(station(i));
        }
        return out;
    }
    // Stations of their own nearby, and the shared points of nearby countries.
    for (int i : nearestIndices(m_stations, s.lat, s.lon, limit - 1, index, m_shown))
        out.append(station(i));
    return out;
}

QVariantList StationStore::favorites() const {
    QVariantList out;
    for (const QString &uuid : m_favorites) {
        const int index = m_byUuid.value(uuid, -1);
        if (index >= 0)
            out.append(station(index));
    }
    return out;
}

bool StationStore::isFavorite(int index) const {
    return index >= 0 && index < m_stations.size() && m_favoriteSet.contains(m_stations[index].uuid);
}

void StationStore::toggleFavorite(int index) {
    if (index < 0 || index >= m_stations.size())
        return;
    const QString uuid = m_stations[index].uuid;
    if (m_favoriteSet.remove(uuid))
        m_favorites.removeAll(uuid);
    else {
        m_favoriteSet.insert(uuid);
        m_favorites.append(uuid);
    }
    saveFavorites();
    ++m_favoritesRevision;
    emit favoritesChanged();
}

int StationStore::randomIndex() const {
    // Somewhere on the map that people listen to, so a spin lands on
    // something worth hearing more often than not.
    QVector<int> candidates;
    for (int i = 0; i < m_stations.size(); ++i)
        if (m_stations[i].placed() && m_stations[i].votes + m_stations[i].clicks >= 5)
            candidates.append(i);
    if (candidates.isEmpty())
        for (int i = 0; i < m_stations.size(); ++i)
            if (m_stations[i].placed())
                candidates.append(i);
    if (candidates.isEmpty())
        return -1;
    return candidates[QRandomGenerator::global()->bounded(int(candidates.size()))];
}

int StationStore::indexOf(const QString &uuid) const { return m_byUuid.value(uuid, -1); }

void StationStore::reportClick(int index) {
    if (index < 0 || index >= m_stations.size())
        return;
    QNetworkRequest request(QUrl(servers().first() + "/json/url/" + m_stations[index].uuid));
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    request.setTransferTimeout(10000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

void StationStore::loadFavorites() {
    QFile file(m_dataDirectory + "/favorites.json");
    if (!file.open(QIODevice::ReadOnly))
        return;
    m_favorites.clear();
    for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array())
        if (value.isString() && !m_favorites.contains(value.toString()))
            m_favorites.append(value.toString());
    m_favoriteSet = QSet<QString>(m_favorites.begin(), m_favorites.end());
}

void StationStore::saveFavorites() const {
    QDir().mkpath(m_dataDirectory);
    QSaveFile file(m_dataDirectory + "/favorites.json");
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(QJsonArray::fromStringList(m_favorites)).toJson());
    file.commit();
}

QByteArray StationStore::serialize(const StationList &stations) {
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << qint32(kCacheVersion) << qint32(stations.size());
    for (const Station &s : stations)
        out << s.uuid << s.name << s.url << s.homepage << s.favicon << s.country << s.countryCode << s.language
            << s.tags << s.codec << qint32(s.bitrate) << qint32(s.votes) << qint32(s.clicks) << s.lat << s.lon
            << s.exact;
    return data;
}

StationList StationStore::deserialize(const QByteArray &data) {
    QDataStream in(data);
    in.setVersion(QDataStream::Qt_6_0);
    qint32 version = 0, count = 0;
    in >> version >> count;
    if (version != kCacheVersion || count < 0 || count > 1000000)
        return {};
    StationList out;
    out.reserve(count);
    for (int i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
        Station s;
        qint32 bitrate, votes, clicks;
        in >> s.uuid >> s.name >> s.url >> s.homepage >> s.favicon >> s.country >> s.countryCode >> s.language
           >> s.tags >> s.codec >> bitrate >> votes >> clicks >> s.lat >> s.lon >> s.exact;
        s.bitrate = bitrate;
        s.votes = votes;
        s.clicks = clicks;
        out.append(std::move(s));
    }
    return in.status() == QDataStream::Ok ? out : StationList{};
}
