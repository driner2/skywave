#include "globeview.h"

#include <QFile>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>

#include "stationstore.h"

using namespace globemath;

namespace {

// The globe fills this much of the shorter side at zoom 1.
constexpr double kFill = 0.42;
// Close enough for Sentinel-2's 10 m pixels on a laptop screen.
constexpr double kMaxZoom = 2000;
// The atmosphere's glow reaches this far past the surface, in radii.
constexpr double kHalo = 0.09;

inline uint8_t clampByte(double v) { return uint8_t(std::clamp(v, 0.0, 255.0)); }

// atan2 to about 1e-5 radians, which is a hundredth of a texel on a 4K Earth
// texture, at a fraction of the cost of the libm call made for every pixel.
inline float fastAtan2(float y, float x) {
    const float ax = std::abs(x), ay = std::abs(y);
    const float a = std::min(ax, ay) / std::max(std::max(ax, ay), 1e-30f);
    const float s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = 1.57079637f - r;
    if (x < 0) r = 3.14159274f - r;
    return y < 0 ? -r : r;
}

inline double smoothstep(double a, double b, double x) {
    const double t = std::clamp((x - a) / (b - a), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

} // namespace

GlobeView::GlobeView(QQuickItem *parent) : QQuickPaintedItem(parent) {
    m_tiles = new EarthTiles({}, !qEnvironmentVariableIsSet("SKYWAVE_OFFLINE"), this);
    connect(m_tiles, &EarthTiles::tileReady, this, [this] { update(); });
    setAntialiasing(true);
    setOpaquePainting(false);
    connect(this, &QQuickItem::widthChanged, this, &GlobeView::touch);
    connect(this, &QQuickItem::heightChanged, this, &GlobeView::touch);
}

QImage &GlobeView::texture() {
    // NASA Blue Marble Next Generation (via GIBS), public domain; see README.
    static QImage image = QImage(":/assets/earth.jpg").convertToFormat(QImage::Format_RGB32);
    return image;
}

void GlobeView::setStore(StationStore *store) {
    if (m_store == store)
        return;
    if (m_store)
        disconnect(m_store, nullptr, this, nullptr);
    m_store = store;
    if (m_store) {
        connect(m_store, &StationStore::stationsChanged, this, [this] { update(); });
        connect(m_store, &StationStore::favoritesChanged, this, [this] { update(); });
    }
    emit storeChanged();
    update();
}

void GlobeView::touch() {
    ++m_viewRevision;
    emit viewChanged();
    update();
}

void GlobeView::setCenterLat(double lat) {
    lat = std::clamp(lat, -85.0, 85.0);
    if (lat == m_centerLat)
        return;
    m_centerLat = lat;
    touch();
}

void GlobeView::setCenterLon(double lon) {
    lon = std::remainder(lon, 360.0);
    if (lon == m_centerLon)
        return;
    m_centerLon = lon;
    touch();
}

void GlobeView::setZoom(double zoom) {
    zoom = std::clamp(zoom, 0.6, kMaxZoom);
    if (zoom == m_zoom)
        return;
    m_zoom = zoom;
    touch();
}

double GlobeView::radius() const { return std::min(width(), height()) * kFill * m_zoom; }

void GlobeView::setAccent(const QColor &accent) {
    if (accent == m_accent)
        return;
    m_accent = accent;
    emit accentChanged();
    update();
}

void GlobeView::setSelectedIndex(int index) {
    if (index == m_selected)
        return;
    m_selected = index;
    emit selectedIndexChanged();
    update();
}

int GlobeView::stationAt(double x, double y, double reach) const {
    if (!m_store)
        return -1;
    const View view(m_centerLat, m_centerLon);
    const double r = radius(), cx = width() / 2, cy = height() / 2;
    const auto &vectors = m_store->vectors();
    const auto &shown = m_store->shown();
    int best = -1;
    double bestDistance = reach * reach;
    for (int i = 0; i < vectors.size(); ++i) {
        const Vec3 &w = vectors[i];
        if (qIsNaN(w.x) || !shown[i])
            continue;
        const Vec3 v = view.toView(w);
        if (v.z <= 0.05)
            continue;
        const double dx = cx + v.x * r - x, dy = cy - v.y * r - y;
        const double d = dx * dx + dy * dy;
        if (d < bestDistance) {
            bestDistance = d;
            best = i;
        }
    }
    return best;
}

QPointF GlobeView::screenPos(int index) const {
    if (!m_store || index < 0 || index >= m_store->vectors().size())
        return {-1, -1};
    const Vec3 &w = m_store->vectors()[index];
    if (qIsNaN(w.x))
        return {-1, -1};
    const Vec3 v = View(m_centerLat, m_centerLon).toView(w);
    if (v.z <= 0.0)
        return {-1, -1};
    const double r = radius();
    return {width() / 2 + v.x * r, height() / 2 - v.y * r};
}

QVariantMap GlobeView::latLonAt(double x, double y) const {
    const double r = radius();
    const double dx = (x - width() / 2) / r, dy = (height() / 2 - y) / r;
    const double d2 = dx * dx + dy * dy;
    if (d2 > 1)
        return {{"hit", false}};
    const Vec3 w = View(m_centerLat, m_centerLon).toWorld({dx, dy, std::sqrt(1 - d2)});
    return {{"hit", true}, {"lat", latOf(w)}, {"lon", lonOf(w)}};
}

void GlobeView::paint(QPainter *painter) {
    const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const QSize size(std::max(1, int(std::ceil(width() * dpr))), std::max(1, int(std::ceil(height() * dpr))));
    if (m_frame.size() != size)
        m_frame = QImage(size, QImage::Format_ARGB32_Premultiplied);
    m_frame.setDevicePixelRatio(dpr);

    const double r = radius() * dpr, cx = size.width() / 2.0, cy = size.height() / 2.0;
    renderSphere(m_frame, cx, cy, r);
    renderStations(m_frame, cx, cy, r, dpr);
    painter->drawImage(QRectF(0, 0, width(), height()), m_frame);
    if (m_showCities)
        drawCityLabels(painter);
}

void GlobeView::setFavoriteColor(const QColor &color) {
    if (color == m_favoriteColor || !color.isValid())
        return;
    m_favoriteColor = color;
    emit favoriteColorChanged();
    update();
}

void GlobeView::setPointScale(double scale) {
    scale = std::clamp(scale, 0.5, 2.5);
    if (scale == m_pointScale)
        return;
    m_pointScale = scale;
    emit pointScaleChanged();
    update();
}

void GlobeView::setShowCities(bool show) {
    if (show == m_showCities)
        return;
    m_showCities = show;
    emit showCitiesChanged();
    update();
}

void GlobeView::setLabelAvoid(const QVariantList &rects) {
    if (rects == m_labelAvoid)
        return;
    m_labelAvoid = rects;
    emit labelAvoidChanged();
    update();
}

const QVector<GlobeView::City> &GlobeView::cities() {
    static const QVector<City> list = [] {
        QFile file(":/assets/cities.tsv");
        return file.open(QIODevice::ReadOnly) ? parseCities(file.readAll()) : QVector<City>{};
    }();
    return list;
}

QVector<GlobeView::City> GlobeView::parseCities(const QByteArray &tsv) {
    QVector<City> out;
    for (const QByteArray &line : tsv.split('\n')) {
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const QList<QByteArray> f = line.split('\t');
        if (f.size() < 5)
            continue;
        City city;
        city.name = QString::fromUtf8(f[0]);
        city.position = fromLatLon(f[1].toDouble(), f[2].toDouble());
        city.population = f[3].toInt();
        city.kind = f[4].toInt();
        out.append(city);
    }
    return out;
}

int GlobeView::labelThreshold(double zoom) {
    // The whole globe: only megacities. Each step in shows smaller towns,
    // down to the smallest in the list once you're looking at a region.
    return int(std::max(15000.0, 4.0e6 / (zoom * zoom)));
}

void GlobeView::drawCityLabels(QPainter *painter) const {
    const View view(m_centerLat, m_centerLon);
    const double r = radius(), cx = width() / 2, cy = height() / 2;
    const int threshold = labelThreshold(m_zoom);
    const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    if (dpr != m_labelDpr) {
        m_labelSprites.clear();
        m_labelDpr = dpr;
    }

    QFont regular = QGuiApplication::font();
    regular.setPixelSize(11);
    QFont capital = regular;
    capital.setPixelSize(12);
    capital.setWeight(QFont::DemiBold);
    const QFontMetricsF regularMetrics(regular), capitalMetrics(capital);
    const double pad = 2; // room for the outline around the text

    // White text in a dark outline, so it reads on bright desert and dark
    // sea; the outline is the text drawn dark around itself.
    auto sprite = [&](int index, const City &city) -> const QImage & {
        auto it = m_labelSprites.find(index);
        if (it != m_labelSprites.end())
            return *it;
        const bool bold = city.kind == 2;
        const QFontMetricsF &metrics = bold ? capitalMetrics : regularMetrics;
        const QSizeF size(metrics.horizontalAdvance(city.name) + 2 * pad, metrics.height() + 2 * pad);
        QImage image((size * dpr).toSize() + QSize(1, 1), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setFont(bold ? capital : regular);
        const QPointF origin(pad, pad + metrics.ascent());
        p.setPen(QColor(0, 0, 0, 150));
        for (double ox : {-1.2, 0.0, 1.2})
            for (double oy : {-1.2, 0.0, 1.2})
                if (ox != 0 || oy != 0)
                    p.drawText(origin + QPointF(ox, oy), city.name);
        p.setPen(QColor(255, 255, 255, 240));
        p.drawText(origin, city.name);
        p.end();
        // A rough cap; a few thousand small images are a few megabytes.
        if (m_labelSprites.size() > 4000)
            m_labelSprites.clear();
        return *m_labelSprites.insert(index, image);
    };

    // Biggest first; a label only goes where nothing is yet, checked on a
    // coarse grid of taken cells.
    const int cell = 6;
    const int columns = int(width() / cell) + 2, rows = int(height() / cell) + 2;
    QVector<bool> taken(columns * rows, false);
    auto free = [&](const QRectF &box) {
        for (int y = std::max(0, int(box.top() / cell)); y <= std::min(rows - 1, int(box.bottom() / cell)); ++y)
            for (int x = std::max(0, int(box.left() / cell)); x <= std::min(columns - 1, int(box.right() / cell)); ++x)
                if (taken[y * columns + x])
                    return false;
        return true;
    };
    auto take = [&](const QRectF &box) {
        for (int y = std::max(0, int(box.top() / cell)); y <= std::min(rows - 1, int(box.bottom() / cell)); ++y)
            for (int x = std::max(0, int(box.left() / cell)); x <= std::min(columns - 1, int(box.right() / cell)); ++x)
                taken[y * columns + x] = true;
    };
    for (const QVariant &rect : m_labelAvoid)
        take(rect.toRectF().adjusted(-4, -4, 4, 4));

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    const QVector<City> &all = cities();
    int placed = 0;
    for (int i = 0; i < all.size() && placed < 400; ++i) {
        const City &city = all[i];
        if (city.population < threshold)
            break;
        const Vec3 v = view.toView(city.position);
        if (v.z < 0.15)
            continue;
        const double x = cx + v.x * r, y = cy - v.y * r;
        if (x < 0 || y < 0 || x > width() || y > height())
            continue;
        const QFontMetricsF &metrics = city.kind == 2 ? capitalMetrics : regularMetrics;
        // Measure before drawing: most candidates lose to a bigger neighbour.
        const auto cached = m_labelSprites.constFind(i);
        const double textWidth = cached != m_labelSprites.constEnd()
                                     ? cached->width() / dpr - 2 * pad
                                     : metrics.horizontalAdvance(city.name);
        const QRectF box(x - 3, y - metrics.height() / 2, textWidth + 10, metrics.height());
        if (!free(box))
            continue;
        take(box);
        ++placed;
        const QImage &label = sprite(i, city);
        painter->drawImage(QPointF(x + 6 - pad, y - (metrics.height() / 2) - pad), label);
        painter->setBrush(QColor(0, 0, 0, 150));
        painter->drawEllipse(QPointF(x, y), 2.6, 2.6);
        painter->setBrush(QColor(255, 255, 255, 235));
        painter->drawEllipse(QPointF(x, y), 1.6, 1.6);
    }
    painter->restore();
}

void GlobeView::renderSphere(QImage &frame, double cx, double cy, double r) const {
    const QImage &tex = texture();
    const int tw = tex.width(), th = tex.height();
    const View view(m_centerLat, m_centerLon);

    // Sunlight from the upper left, a little in front of the viewer.
    const double ln = std::sqrt(0.42 * 0.42 + 0.5 * 0.5 + 0.76 * 0.76);
    const double lx = -0.42 / ln, ly = 0.5 / ln, lz = 0.76 / ln;
    // The atmosphere: a cool blue, a fifth of the way to the theme accent.
    const double ar = 0.8 * 110 + 0.2 * m_accent.red(), ag = 0.8 * 165 + 0.2 * m_accent.green(),
                 ab = 0.8 * 255 + 0.2 * m_accent.blue();

    const int height = frame.height(), width = frame.width();
    const double outer = 1 + kHalo;

    // Zoomed in, the bundled image is too coarse: use the tiles for what's
    // on screen, at the level that matches the screen's pixels, with every
    // coarser level behind it as a fallback while finer ones arrive.
    const int level = m_tiles ? EarthTiles::levelFor(r * kDeg) : 0;
    QHash<quint64, const QImage *> visible;
    if (level > 0) {
        m_tiles->beginFrame();
        // Find the tiles on screen by sampling it coarsely.
        const int coarseLevel = std::max(EarthTiles::kMinLevel, level - 3);
        QVector<quint64> coarse, fine;
        const int step = 16;
        for (int y = 0; y <= height + step; y += step) {
            for (int x = 0; x <= width + step; x += step) {
                double dx = (std::min(x, width - 1) + 0.5 - cx) / r, dy = (cy - (std::min(y, height - 1) + 0.5)) / r;
                const double d2 = dx * dx + dy * dy;
                if (d2 > 1.2)
                    continue;
                if (d2 > 0.998) {
                    const double k = std::sqrt(0.998 / d2);
                    dx *= k;
                    dy *= k;
                }
                const Vec3 w = view.toWorld({dx, dy, std::sqrt(std::max(0.0, 1 - dx * dx - dy * dy))});
                const double u = lonOf(w) + 180, v = 90 - latOf(w);
                for (int l = EarthTiles::kMinLevel; l <= level; ++l) {
                    const double degrees = EarthTiles::tileDegrees(l);
                    const int column = std::clamp(int(u / degrees), 0, EarthTiles::columns(l) - 1);
                    const int row = std::clamp(int(v / degrees), 0, EarthTiles::rows(l) - 1);
                    const quint64 key = EarthTiles::key(l, row, column);
                    if (visible.contains(key))
                        continue;
                    const QImage *image = m_tiles->tile(key);
                    visible.insert(key, image);
                    if (!image && l == coarseLevel)
                        coarse.append(key);
                    else if (!image && l == level)
                        fine.append(key);
                }
            }
        }
        // Coarse ones first: they arrive fast and cover a lot.
        if (!coarse.isEmpty() || !fine.isEmpty()) {
            QPointer<EarthTiles> tiles = m_tiles;
            const QVector<quint64> keys = coarse + fine;
            QMetaObject::invokeMethod(m_tiles, [tiles, keys] { if (tiles) tiles->request(keys); }, Qt::QueuedConnection);
        }
    }
    // The fast atan2 is good to about 60 m; past level 8 that's visible, so
    // close in the exact functions are worth their cost.
    const bool precise = level >= 9;

    // Bilinear sample of an image at (u, v) pixels; the bundled image wraps
    // around in longitude, a tile just stops at its edge.
    auto sample = [](const QImage &image, double u, double v, bool wrap, double &red, double &green, double &blue) {
        const int iw = image.width(), ih = image.height();
        int x0 = int(std::floor(u)), y0 = int(std::floor(v));
        const double fx = u - x0, fy = v - y0;
        int x1;
        if (wrap) {
            x0 = ((x0 % iw) + iw) % iw;
            x1 = (x0 + 1) % iw;
        } else {
            x0 = std::clamp(x0, 0, iw - 1);
            x1 = std::min(x0 + 1, iw - 1);
        }
        y0 = std::clamp(y0, 0, ih - 1);
        const int y1 = std::min(y0 + 1, ih - 1);
        const QRgb *row0 = reinterpret_cast<const QRgb *>(image.constScanLine(y0));
        const QRgb *row1 = reinterpret_cast<const QRgb *>(image.constScanLine(y1));
        const QRgb p00 = row0[x0], p10 = row0[x1], p01 = row1[x0], p11 = row1[x1];
        auto mix = [&](int (*channel)(QRgb)) {
            const double top = channel(p00) * (1 - fx) + channel(p10) * fx;
            const double bottom = channel(p01) * (1 - fx) + channel(p11) * fx;
            return top * (1 - fy) + bottom * fy;
        };
        red = mix(qRed);
        green = mix(qGreen);
        blue = mix(qBlue);
    };

    QVector<int> bands;
    const int bandHeight = 16;
    for (int y = 0; y < height; y += bandHeight)
        bands.append(y);

    struct Recent {
        quint64 key = ~quint64(0);
        const QImage *image = nullptr;
    };
    QtConcurrent::blockingMap(bands, [&](int top) {
        Recent recents[EarthTiles::kMaxLevel + 1];
        const int bottom = std::min(height, top + bandHeight);
        for (int y = top; y < bottom; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(frame.scanLine(y));
            const double dy = (cy - (y + 0.5)) / r;
            if (std::abs(dy) > outer) {
                std::fill(line, line + width, 0u);
                continue;
            }
            for (int x = 0; x < width; ++x) {
                const double dx = (x + 0.5 - cx) / r;
                const double d2 = dx * dx + dy * dy;
                if (d2 >= outer * outer) {
                    line[x] = 0;
                    continue;
                }
                if (d2 > 1) {
                    // Halo: fades out from the limb.
                    const double t = (std::sqrt(d2) - 1) / kHalo;
                    const double a = (1 - t) * (1 - t) * 0.55;
                    line[x] = qRgba(clampByte(ar * a), clampByte(ag * a), clampByte(ab * a), clampByte(255 * a));
                    continue;
                }
                const double z = std::sqrt(1 - d2);
                const Vec3 w = view.toWorld({dx, dy, z});

                double latitude, longitude;
                if (precise) {
                    latitude = std::asin(std::clamp(w.y, -1.0, 1.0));
                    longitude = std::atan2(w.x, w.z);
                } else {
                    const float wy = float(std::clamp(w.y, -1.0, 1.0));
                    latitude = fastAtan2(wy, std::sqrt(std::max(0.0f, 1.0f - wy * wy)));
                    longitude = fastAtan2(float(w.x), float(w.z));
                }
                double red = 0, green = 0, blue = 0;
                bool sampled = false;
                if (level > 0) {
                    const double u = longitude / kDeg + 180, v = 90 - latitude / kDeg;
                    for (int l = level; l >= EarthTiles::kMinLevel && !sampled; --l) {
                        const double degrees = EarthTiles::tileDegrees(l);
                        const int column = std::clamp(int(u / degrees), 0, EarthTiles::columns(l) - 1);
                        const int row = std::clamp(int(v / degrees), 0, EarthTiles::rows(l) - 1);
                        const quint64 key = EarthTiles::key(l, row, column);
                        // Neighbouring pixels nearly always share a tile.
                        Recent &recent = recents[l];
                        if (recent.key != key) {
                            recent.key = key;
                            recent.image = visible.value(key, nullptr);
                        }
                        if (recent.image) {
                            const double scale = EarthTiles::kTileSize / degrees;
                            sample(*recent.image, (u - column * degrees) * scale - 0.5,
                                   (v - row * degrees) * scale - 0.5, false, red, green, blue);
                            sampled = true;
                        }
                    }
                }
                if (!sampled)
                    sample(tex, (longitude / kPi + 1) * 0.5 * tw - 0.5, (0.5 - latitude / kPi) * th - 0.5, true, red,
                           green, blue);

                // Daylight with a soft terminator, never fully black so the
                // night side still reads, then haze toward the limb.
                const double sun = std::max(0.0, dx * lx + dy * ly + z * lz);
                // sun^0.8, near enough, without pow() per pixel.
                const double shade = 0.22 + 0.86 * sun * (1.25 - 0.25 * sun);
                red *= shade;
                green *= shade;
                blue *= shade;
                const double rim = 1 - z;
                const double haze = rim * rim * rim * 0.4 + rim * rim * 0.35;
                red = red * (1 - haze) + ar * haze;
                green = green * (1 - haze) + ag * haze;
                blue = blue * (1 - haze) + ab * haze;
                line[x] = qRgba(clampByte(red), clampByte(green), clampByte(blue), 255);
            }
        }
    });
}

void GlobeView::renderStations(QImage &frame, double cx, double cy, double r, double dpr) const {
    if (!m_store)
        return;
    const View view(m_centerLat, m_centerLon);
    const auto &vectors = m_store->vectors();
    const auto &stations = m_store->stations();
    const int width = frame.width(), height = frame.height();

    // Points of light: tiny when the whole world is in view, so dense regions
    // glow like cities at night, and bigger as you zoom in to pick one.
    const double size = dpr * m_pointScale * std::clamp(0.75 + 0.22 * m_zoom, 0.8, 3.2);
    const int reach = int(std::ceil(size * 1.6));
    const double falloff2 = size * size * 2.2;
    const double accent[3] = {double(m_accent.red()), double(m_accent.green()), double(m_accent.blue())};
    const double favoriteRgb[3] = {double(m_favoriteColor.red()), double(m_favoriteColor.green()),
                                   double(m_favoriteColor.blue())};
    // A little softer when the whole world is in view, where Europe's
    // stations crowd together, and fully lit once they're apart.
    const double zoomed = std::clamp(0.6 + 0.12 * (m_zoom - 1), 0.6, 0.95);

    // Favorites, looked up once per frame rather than once per station.
    QVector<bool> favorites(vectors.size(), false);
    for (const QVariant &favorite : m_store->favorites())
        favorites[favorite.toMap().value("index").toInt()] = true;

    auto plot = [&](double sx, double sy, double strength, const double *color, double scale) {
        const int spread = int(std::ceil(reach * scale));
        const double falloff = falloff2 * scale * scale;
        const int x0 = int(sx) - spread, x1 = int(sx) + spread, y0 = int(sy) - spread, y1 = int(sy) + spread;
        for (int y = std::max(0, y0); y <= std::min(height - 1, y1); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(frame.scanLine(y));
            for (int x = std::max(0, x0); x <= std::min(width - 1, x1); ++x) {
                const double ddx = x + 0.5 - sx, ddy = y + 0.5 - sy;
                // A soft round falloff, cheaper than a Gaussian.
                const double t = 1 - (ddx * ddx + ddy * ddy) / falloff;
                if (t <= 0)
                    continue;
                const double a = strength * t * t;
                if (a < 0.01)
                    continue;
                const QRgb p = line[x];
                // Painted over the globe, so a crowded city builds up to the
                // accent itself instead of burning out to white.
                const double k = std::min(1.0, a);
                line[x] = qRgba(clampByte(qRed(p) * (1 - k) + color[0] * k),
                                clampByte(qGreen(p) * (1 - k) + color[1] * k),
                                clampByte(qBlue(p) * (1 - k) + color[2] * k), qAlpha(p));
            }
        }
    };

    const auto &shown = m_store->shown();
    for (int i = 0; i < vectors.size(); ++i) {
        const Vec3 &w = vectors[i];
        if (qIsNaN(w.x) || !shown[i])
            continue;
        const Vec3 v = view.toView(w);
        if (v.z <= 0.03)
            continue;
        const double sx = cx + v.x * r, sy = cy - v.y * r;
        if (sx < -reach || sy < -reach || sx > width + reach || sy > height + reach)
            continue;
        // Dimmer toward the limb, and a little dimmer where the spot is only
        // the country's, not the station's own.
        const double strength = zoomed * smoothstep(0.03, 0.3, v.z);
        const bool favorite = favorites[i];
        // A country's shared point stands for many stations: a bit bigger.
        plot(sx, sy, favorite ? 0.95 : (stations[i].exact ? strength : std::min(1.0, strength * 1.6)),
             favorite ? favoriteRgb : accent, stations[i].exact ? 1.0 : 1.5);
    }
}
