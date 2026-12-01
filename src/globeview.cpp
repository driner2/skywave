#include "globeview.h"

#include <QPainter>
#include <QQuickWindow>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>

#include "stationstore.h"

using namespace globemath;

namespace {

// The globe fills this much of the shorter side at zoom 1.
constexpr double kFill = 0.42;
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
    setAntialiasing(true);
    setOpaquePainting(false);
    connect(this, &QQuickItem::widthChanged, this, &GlobeView::touch);
    connect(this, &QQuickItem::heightChanged, this, &GlobeView::touch);
}

QImage &GlobeView::texture() {
    // NASA Blue Marble, public domain; see README.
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
    zoom = std::clamp(zoom, 0.6, 40.0);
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
    int best = -1;
    double bestDistance = reach * reach;
    for (int i = 0; i < vectors.size(); ++i) {
        const Vec3 &w = vectors[i];
        if (qIsNaN(w.x))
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
    QVector<int> bands;
    const int bandHeight = 16;
    for (int y = 0; y < height; y += bandHeight)
        bands.append(y);

    QtConcurrent::blockingMap(bands, [&](int top) {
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

                // Bilinear sample of the equirectangular texture.
                const float wy = float(std::clamp(w.y, -1.0, 1.0));
                const float latitude = fastAtan2(wy, std::sqrt(std::max(0.0f, 1.0f - wy * wy)));
                double u = (fastAtan2(float(w.x), float(w.z)) / kPi + 1) * 0.5 * tw - 0.5;
                double v = (0.5 - latitude / kPi) * th - 0.5;
                int x0 = int(std::floor(u)), y0 = int(std::floor(v));
                const double fx = u - x0, fy = v - y0;
                x0 = ((x0 % tw) + tw) % tw;
                const int x1 = (x0 + 1) % tw;
                y0 = std::clamp(y0, 0, th - 1);
                const int y1 = std::min(y0 + 1, th - 1);
                const QRgb *row0 = reinterpret_cast<const QRgb *>(tex.constScanLine(y0));
                const QRgb *row1 = reinterpret_cast<const QRgb *>(tex.constScanLine(y1));
                const QRgb p00 = row0[x0], p10 = row0[x1], p01 = row1[x0], p11 = row1[x1];
                auto mixc = [&](int (*channel)(QRgb)) {
                    const double top = channel(p00) * (1 - fx) + channel(p10) * fx;
                    const double bottom = channel(p01) * (1 - fx) + channel(p11) * fx;
                    return top * (1 - fy) + bottom * fy;
                };
                double red = mixc(qRed), green = mixc(qGreen), blue = mixc(qBlue);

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
    const double size = dpr * std::clamp(0.75 + 0.22 * m_zoom, 0.8, 3.2);
    const int reach = int(std::ceil(size * 1.6));
    const double falloff2 = size * size * 2.2;
    const double accent[3] = {double(m_accent.red()), double(m_accent.green()), double(m_accent.blue())};
    const double white[3] = {255, 255, 255};
    // Faint when the whole world is in view, where thousands overlap, and
    // fully lit once they're far enough apart to pick one.
    const double zoomed = std::clamp(0.28 + 0.2 * (m_zoom - 1), 0.28, 0.95);

    // Favorites, looked up once per frame rather than once per station.
    QVector<bool> favorites(vectors.size(), false);
    for (const QVariant &favorite : m_store->favorites())
        favorites[favorite.toMap().value("index").toInt()] = true;

    auto plot = [&](double sx, double sy, double strength, const double *color) {
        const int x0 = int(sx) - reach, x1 = int(sx) + reach, y0 = int(sy) - reach, y1 = int(sy) + reach;
        for (int y = std::max(0, y0); y <= std::min(height - 1, y1); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(frame.scanLine(y));
            for (int x = std::max(0, x0); x <= std::min(width - 1, x1); ++x) {
                const double ddx = x + 0.5 - sx, ddy = y + 0.5 - sy;
                // A soft round falloff, cheaper than a Gaussian.
                const double t = 1 - (ddx * ddx + ddy * ddy) / falloff2;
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

    for (int i = 0; i < vectors.size(); ++i) {
        const Vec3 &w = vectors[i];
        if (qIsNaN(w.x))
            continue;
        const Vec3 v = view.toView(w);
        if (v.z <= 0.03)
            continue;
        const double sx = cx + v.x * r, sy = cy - v.y * r;
        if (sx < -reach || sy < -reach || sx > width + reach || sy > height + reach)
            continue;
        // Dimmer toward the limb, and a little dimmer where the spot is only
        // the country's, not the station's own.
        const double strength = (stations[i].exact ? 1.0 : 0.45) * zoomed * smoothstep(0.03, 0.3, v.z);
        const bool favorite = favorites[i];
        plot(sx, sy, favorite ? 0.95 : strength, favorite ? white : accent);
    }
}
