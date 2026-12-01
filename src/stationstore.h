#pragma once

#include <QDateTime>
#include <QFutureWatcher>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QVariant>

#include "globemath.h"
#include "station.h"

// Every station Radio Browser lists, cached on disk and refreshed weekly.
// Stations without coordinates of their own are placed around their
// country's centre, so the whole directory is on the globe; the ones with no
// country either can still be found by searching.
class StationStore : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY stationsChanged)
    Q_PROPERTY(int mappedCount READ mappedCount NOTIFY stationsChanged)
    Q_PROPERTY(int revision READ revision NOTIFY stationsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY statusChanged)
    Q_PROPERTY(double progress READ progress NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    Q_PROPERTY(int favoritesRevision READ favoritesRevision NOTIFY favoritesChanged)

public:
    // Empty directories mean ~/.cache/skywave and ~/.local/share/skywave.
    explicit StationStore(const QString &cacheDirectory = {}, const QString &dataDirectory = {},
                          const QString &centroidsPath = ":/assets/centroids.json", QObject *parent = nullptr);

    const StationList &stations() const { return m_stations; }
    const QVector<globemath::Vec3> &vectors() const { return m_vectors; }
    // Which stations the globe draws: every one with coordinates of its own,
    // and one per country for those placed only by their country.
    const QVector<bool> &shown() const { return m_shown; }
    int count() const { return m_stations.size(); }
    int mappedCount() const { return m_mapped; }
    int revision() const { return m_revision; }
    bool loading() const { return m_loading; }
    double progress() const { return m_progress; }
    QString error() const { return m_error; }
    int favoritesRevision() const { return m_favoritesRevision; }

    // The cache right away, then a download when there is none or it is
    // more than a week old.
    Q_INVOKABLE void load();
    Q_INVOKABLE void refresh();

    Q_INVOKABLE QVariantMap station(int index) const;
    Q_INVOKABLE QVariantList search(const QString &query, int limit = 200) const;
    Q_INVOKABLE QVariantList nearby(int index, int limit = 80) const;
    Q_INVOKABLE QVariantList favorites() const;
    Q_INVOKABLE bool isFavorite(int index) const;
    Q_INVOKABLE void toggleFavorite(int index);
    Q_INVOKABLE int randomIndex() const;
    Q_INVOKABLE int indexOf(const QString &uuid) const;
    // Radio Browser counts plays through this call; it asks clients to make it.
    Q_INVOKABLE void reportClick(int index);

    void setStations(StationList stations);

    static StationList parse(const QByteArray &json);
    static QHash<QString, QPointF> loadCentroids(const QString &path);
    static void place(StationList &stations, const QHash<QString, QPointF> &centroids);
    static QVector<int> searchIndices(const StationList &stations, const QString &query, int limit);
    static QVector<int> nearestIndices(const StationList &stations, double lat, double lon, int limit,
                                       int exclude = -1, const QVector<bool> &only = {});
    static QByteArray serialize(const StationList &stations);
    static StationList deserialize(const QByteArray &data);

    static const QStringList &servers();
    static QByteArray userAgent();

signals:
    void stationsChanged();
    void statusChanged();
    void favoritesChanged();

private:
    void setStatus(bool loading, double progress, const QString &error);
    void fetchPage();
    void finishDownload();
    void loadFavorites();
    void saveFavorites() const;
    QString cachePath() const;

    QString m_cacheDirectory;
    QString m_dataDirectory;
    QHash<QString, QPointF> m_centroids;
    StationList m_stations;
    QVector<globemath::Vec3> m_vectors;
    QHash<QString, int> m_byUuid;
    QVector<bool> m_shown;
    QHash<QString, QVector<int>> m_byCountry;
    QHash<QString, int> m_sharedSpot;
    int m_mapped = 0;
    int m_revision = 0;

    bool m_loading = false;
    double m_progress = 0;
    QString m_error;

    QNetworkAccessManager m_network;
    QList<QByteArray> m_pages;
    bool m_downloading = false;
    int m_offset = 0;
    int m_serverIndex = 0;
    int m_expected = 0;
    QFutureWatcher<StationList> m_parser;

    QStringList m_favorites;
    QSet<QString> m_favoriteSet;
    int m_favoritesRevision = 0;
};
