#pragma once

#include <QDir>
#include <QHash>
#include <QImage>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QVector>
#include <cmath>

// Sharper Earth imagery for when the globe is zoomed in: Sentinel-2
// cloudless by EOX, in 256-pixel tiles of the same latitude and longitude
// grid the globe already uses, down to about 10 m a pixel. Tiles are fetched
// for what's on screen only, kept on disk, and the globe falls back to
// coarser tiles and then to the bundled image while they arrive.
class EarthTiles : public QObject {
    Q_OBJECT

public:
    // Level 3 is the bundled image itself; 13 is Sentinel-2's own 10 m.
    static constexpr int kMinLevel = 4;
    static constexpr int kMaxLevel = 13;
    static constexpr int kTileSize = 256;

    // EOX's WGS84 matrix: two 180-degree tiles at level 0, halving each level.
    static double tileDegrees(int level) { return 180.0 / double(1 << level); }
    static int columns(int level) { return 2 << level; }
    static int rows(int level) { return 1 << level; }
    // The level whose pixels are at least as fine as the screen's at this
    // many screen pixels per degree, or 0 when the bundled image will do.
    static int levelFor(double pixelsPerDegree);
    static quint64 key(int level, int row, int column) {
        return quint64(level) << 48 | quint64(row) << 24 | quint64(column);
    }
    static int levelOf(quint64 key) { return int(key >> 48); }
    static int rowOf(quint64 key) { return int((key >> 24) & 0xffffff); }
    static int columnOf(quint64 key) { return int(key & 0xffffff); }
    static QString url(int level, int row, int column);

    // An empty directory means ~/.cache/skywave/s2tiles; `online` false never
    // touches the network (tests).
    explicit EarthTiles(const QString &cacheDirectory = {}, bool online = true, QObject *parent = nullptr);

    // A loaded tile, or null. Called while painting; the GUI thread, which
    // is the only one that changes the set, is blocked then.
    const QImage *tile(quint64 key) const;
    // Starts a frame for the least-recently-used bookkeeping.
    void beginFrame() { ++m_frame; }

    int loadedCount() const { return m_tiles.size(); }

public slots:
    // Loads these tiles, from disk or the network, in this order.
    void request(const QVector<quint64> &keys);

signals:
    void tileReady();

private:
    struct Entry {
        QImage image;
        mutable quint64 lastUsed = 0;
    };

    void pump();
    void decode(quint64 key, const QByteArray &bytes);
    void insert(quint64 key, QImage image);
    QString pathFor(quint64 key) const;
    void trimDiskCache();

    QString m_directory;
    bool m_online;
    QHash<quint64, Entry> m_tiles;
    QSet<quint64> m_inFlight;
    QSet<quint64> m_failed;
    QVector<quint64> m_queue;
    int m_downloads = 0;
    quint64 m_frame = 0;
    QNetworkAccessManager m_network;
};
