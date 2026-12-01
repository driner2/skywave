#pragma once

#include <QDir>
#include <QHash>
#include <QImage>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QVector>
#include <cmath>

// Sharper Earth imagery for when the globe is zoomed in: NASA's Blue Marble
// Next Generation from GIBS, in 512-pixel tiles of the same latitude and
// longitude grid the globe already uses, down to about 500 m a pixel. Tiles
// are fetched for what's on screen only, kept on disk, and the globe falls
// back to coarser tiles and then to the bundled image while they arrive.
class EarthTiles : public QObject {
    Q_OBJECT

public:
    static constexpr int kMinLevel = 3;
    static constexpr int kMaxLevel = 7;
    static constexpr int kTileSize = 512;

    // GIBS's "500m" matrix: a level-0 tile spans 288 degrees, halving each level.
    static double tileDegrees(int level) { return 288.0 / double(1 << level); }
    static int columns(int level) { return int(std::lround(360.0 / tileDegrees(level))); }
    static int rows(int level) { return int(std::lround(180.0 / tileDegrees(level))); }
    // The level whose pixels are at least as fine as the screen's at this
    // many screen pixels per degree, or 0 when the bundled image will do.
    static int levelFor(double pixelsPerDegree);
    static quint32 key(int level, int row, int column) { return quint32(level) << 24 | quint32(row) << 12 | quint32(column); }
    static QString url(int level, int row, int column);

    // An empty directory means ~/.cache/skywave/tiles; `online` false never
    // touches the network (tests).
    explicit EarthTiles(const QString &cacheDirectory = {}, bool online = true, QObject *parent = nullptr);

    // A loaded tile, or null. Called while painting; the GUI thread, which
    // is the only one that changes the set, is blocked then.
    const QImage *tile(quint32 key) const;
    // Starts a frame for the least-recently-used bookkeeping.
    void beginFrame() { ++m_frame; }

    int loadedCount() const { return m_tiles.size(); }

public slots:
    // Loads these tiles, from disk or the network, in this order.
    void request(const QVector<quint32> &keys);

signals:
    void tileReady();

private:
    struct Entry {
        QImage image;
        mutable quint64 lastUsed = 0;
    };

    void pump();
    void decode(quint32 key, const QByteArray &bytes);
    void insert(quint32 key, QImage image);
    QString pathFor(quint32 key) const;
    void trimDiskCache();

    QString m_directory;
    bool m_online;
    QHash<quint32, Entry> m_tiles;
    QSet<quint32> m_inFlight;
    QSet<quint32> m_failed;
    QVector<quint32> m_queue;
    int m_downloads = 0;
    quint64 m_frame = 0;
    QNetworkAccessManager m_network;
};
