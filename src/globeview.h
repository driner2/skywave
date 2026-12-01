#pragma once

#include <QColor>
#include <QImage>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QVariant>

#include "earthtiles.h"
#include "globemath.h"
#include "stationstore.h"

// The Earth as a lit sphere with NASA's Blue Marble on it, and every station
// as a point of light. Rendered on the CPU, one band of rows per core, so it
// needs nothing beyond Qt Quick; it repaints only when the view changes.
class GlobeView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(StationStore *store READ store WRITE setStore NOTIFY storeChanged)
    Q_PROPERTY(double centerLat READ centerLat WRITE setCenterLat NOTIFY viewChanged)
    Q_PROPERTY(double centerLon READ centerLon WRITE setCenterLon NOTIFY viewChanged)
    Q_PROPERTY(double zoom READ zoom WRITE setZoom NOTIFY viewChanged)
    Q_PROPERTY(double radius READ radius NOTIFY viewChanged)
    Q_PROPERTY(int viewRevision READ viewRevision NOTIFY viewChanged)
    Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY accentChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectedIndexChanged)
    Q_PROPERTY(bool showCities READ showCities WRITE setShowCities NOTIFY showCitiesChanged)
    Q_PROPERTY(QColor favoriteColor READ favoriteColor WRITE setFavoriteColor NOTIFY favoriteColorChanged)
    // Station points' size relative to the default.
    Q_PROPERTY(double pointScale READ pointScale WRITE setPointScale NOTIFY pointScaleChanged)
    // Rectangles where the window's own controls sit; no labels go there.
    Q_PROPERTY(QVariantList labelAvoid READ labelAvoid WRITE setLabelAvoid NOTIFY labelAvoidChanged)

public:
    explicit GlobeView(QQuickItem *parent = nullptr);

    StationStore *store() const { return m_store; }
    void setStore(StationStore *store);
    double centerLat() const { return m_centerLat; }
    void setCenterLat(double lat);
    double centerLon() const { return m_centerLon; }
    void setCenterLon(double lon);
    double zoom() const { return m_zoom; }
    void setZoom(double zoom);
    // The globe's radius in logical pixels.
    double radius() const;
    int viewRevision() const { return m_viewRevision; }
    QColor accent() const { return m_accent; }
    void setAccent(const QColor &accent);
    int selectedIndex() const { return m_selected; }
    void setSelectedIndex(int index);
    QColor favoriteColor() const { return m_favoriteColor; }
    void setFavoriteColor(const QColor &color);
    double pointScale() const { return m_pointScale; }
    void setPointScale(double scale);
    bool showCities() const { return m_showCities; }
    void setShowCities(bool show);
    QVariantList labelAvoid() const { return m_labelAvoid; }
    void setLabelAvoid(const QVariantList &rects);

    struct City {
        QString name;
        globemath::Vec3 position;
        int population = 0;
        int kind = 0; // 2 a country's capital, 1 a region's
    };
    // GeoNames' towns of 15,000 people and up, biggest first.
    static const QVector<City> &cities();
    static QVector<City> parseCities(const QByteArray &tsv);
    // Fewest people a town needs to be labelled at this zoom.
    static int labelThreshold(double zoom);

    // The nearest station drawn within `reach` logical pixels of (x, y), or -1.
    Q_INVOKABLE int stationAt(double x, double y, double reach = 12) const;
    // Where a station is drawn, or (-1, -1) when it's behind the globe.
    Q_INVOKABLE QPointF screenPos(int index) const;
    // The latitude and longitude under (x, y): {hit, lat, lon}.
    Q_INVOKABLE QVariantMap latLonAt(double x, double y) const;

    void paint(QPainter *painter) override;

    static QImage &texture();

signals:
    void storeChanged();
    void viewChanged();
    void accentChanged();
    void selectedIndexChanged();
    void showCitiesChanged();
    void favoriteColorChanged();
    void pointScaleChanged();
    void labelAvoidChanged();

private:
    void touch();
    void renderSphere(QImage &frame, double cx, double cy, double r) const;
    void renderStations(QImage &frame, double cx, double cy, double r, double dpr) const;
    void drawCityLabels(QPainter *painter) const;

    QPointer<StationStore> m_store;
    double m_centerLat = 25;
    double m_centerLon = 10;
    double m_zoom = 1;
    int m_viewRevision = 0;
    QColor m_accent = QColor("#FFD60A");
    int m_selected = -1;
    bool m_showCities = true;
    // City names drawn once with their outline, by city, and reused every
    // frame; drawing text outlines afresh each frame was far too slow.
    mutable QHash<int, QImage> m_labelSprites;
    mutable double m_labelDpr = 0;
    QColor m_favoriteColor = Qt::white;
    double m_pointScale = 1.0;
    QVariantList m_labelAvoid;
    QImage m_frame;
    EarthTiles *m_tiles = nullptr;
};
