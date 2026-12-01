#include "earthtiles.h"
#include "stationstore.h"

#include <QDateTime>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QNetworkReply>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrent>
#include <algorithm>

namespace {

// About 100 MB of decoded tiles in memory, enough for a screenful at the
// finest level plus the coarser ones behind it.
constexpr int kMaxTilesInMemory = 96;
// GIBS asks clients to be gentle; a handful at a time is plenty.
constexpr int kMaxDownloads = 6;
constexpr qint64 kDiskCacheLimit = 300LL * 1024 * 1024;
constexpr qint64 kDiskCacheTrimTo = 200LL * 1024 * 1024;

} // namespace

int EarthTiles::levelFor(double pixelsPerDegree) {
    // The bundled image has 4096 pixels for 360 degrees; it's fine until the
    // screen asks for noticeably more than that.
    if (pixelsPerDegree <= 4096.0 / 360.0 * 1.25)
        return 0;
    for (int level = kMinLevel; level <= kMaxLevel; ++level)
        if (kTileSize / tileDegrees(level) >= pixelsPerDegree)
            return level;
    return kMaxLevel;
}

QString EarthTiles::url(int level, int row, int column) {
    return QString("https://gibs.earthdata.nasa.gov/wmts/epsg4326/best/BlueMarble_NextGeneration/default/500m/"
                   "%1/%2/%3.jpeg")
        .arg(level)
        .arg(row)
        .arg(column);
}

EarthTiles::EarthTiles(const QString &cacheDirectory, bool online, QObject *parent)
    : QObject(parent),
      m_directory(!cacheDirectory.isEmpty()
                      ? cacheDirectory
                      : QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/skywave/tiles"),
      m_online(online) {
    // Trimming walks the cache once; keep it off the first frame.
    if (m_online)
        QTimer::singleShot(5000, this, &EarthTiles::trimDiskCache);
}

const QImage *EarthTiles::tile(quint32 key) const {
    const auto it = m_tiles.constFind(key);
    if (it == m_tiles.constEnd())
        return nullptr;
    it->lastUsed = m_frame;
    return &it->image;
}

QString EarthTiles::pathFor(quint32 key) const {
    return QString("%1/%2/%3/%4.jpg").arg(m_directory).arg(key >> 24).arg((key >> 12) & 0xfff).arg(key & 0xfff);
}

void EarthTiles::request(const QVector<quint32> &keys) {
    // The newest view wins: whatever was queued for an earlier one and
    // hasn't started yet is dropped.
    m_queue.clear();
    for (quint32 key : keys)
        if (!m_tiles.contains(key) && !m_inFlight.contains(key) && !m_failed.contains(key))
            m_queue.append(key);
    pump();
}

void EarthTiles::pump() {
    while (!m_queue.isEmpty()) {
        const quint32 key = m_queue.first();
        QFile file(pathFor(key));
        if (file.exists()) {
            m_queue.removeFirst();
            if (file.open(QIODevice::ReadOnly)) {
                m_inFlight.insert(key);
                decode(key, file.readAll());
                continue;
            }
        }
        if (!m_online || m_downloads >= kMaxDownloads)
            return;
        m_queue.removeFirst();
        m_inFlight.insert(key);
        ++m_downloads;

        QNetworkRequest request{QUrl(url(key >> 24, (key >> 12) & 0xfff, key & 0xfff))};
        request.setHeader(QNetworkRequest::UserAgentHeader, StationStore::userAgent());
        request.setTransferTimeout(20000);
        QNetworkReply *reply = m_network.get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, key] {
            reply->deleteLater();
            --m_downloads;
            const QByteArray bytes = reply->readAll();
            const bool ok = reply->error() == QNetworkReply::NoError && bytes.startsWith("\xff\xd8");
            if (ok) {
                const QString path = pathFor(key);
                QDir().mkpath(QFileInfo(path).absolutePath());
                QSaveFile file(path);
                if (file.open(QIODevice::WriteOnly)) {
                    file.write(bytes);
                    file.commit();
                }
                decode(key, bytes);
            } else {
                // Don't ask again this session; the bundled image covers it.
                m_inFlight.remove(key);
                m_failed.insert(key);
            }
            pump();
        });
    }
}

void EarthTiles::decode(quint32 key, const QByteArray &bytes) {
    // JPEG decoding takes a few milliseconds a tile; not on the GUI thread.
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, key] {
        watcher->deleteLater();
        m_inFlight.remove(key);
        QImage image = watcher->result();
        if (image.isNull()) {
            m_failed.insert(key);
            QFile::remove(pathFor(key));
            return;
        }
        insert(key, std::move(image));
    });
    watcher->setFuture(QtConcurrent::run([bytes] {
        QImage image = QImage::fromData(bytes, "JPEG");
        if (image.width() != kTileSize || image.height() != kTileSize)
            return QImage();
        return image.convertToFormat(QImage::Format_RGB32);
    }));
}

void EarthTiles::insert(quint32 key, QImage image) {
    m_tiles.insert(key, Entry{std::move(image), m_frame});
    // Drop the least recently drawn tiles, never ones drawn this frame.
    while (m_tiles.size() > kMaxTilesInMemory) {
        auto oldest = m_tiles.end();
        for (auto it = m_tiles.begin(); it != m_tiles.end(); ++it)
            if (it->lastUsed < m_frame && (oldest == m_tiles.end() || it->lastUsed < oldest->lastUsed))
                oldest = it;
        if (oldest == m_tiles.end())
            break;
        m_tiles.erase(oldest);
    }
    emit tileReady();
}

void EarthTiles::trimDiskCache() {
    struct File {
        QString path;
        qint64 size;
        QDateTime used;
    };
    QVector<File> files;
    qint64 total = 0;
    QDirIterator it(m_directory, {"*.jpg"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        files.append({info.absoluteFilePath(), info.size(), info.lastModified()});
        total += info.size();
    }
    if (total <= kDiskCacheLimit)
        return;
    std::sort(files.begin(), files.end(), [](const File &a, const File &b) { return a.used < b.used; });
    for (const File &file : files) {
        if (total <= kDiskCacheTrimTo)
            break;
        if (QFile::remove(file.path))
            total -= file.size;
    }
}
