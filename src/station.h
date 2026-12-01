#pragma once

#include <QString>
#include <QVector>

// One radio station from Radio Browser, trimmed to what Skywave shows and
// plays. `lat`/`lon` is where it sits on the globe: the station's own
// coordinates when Radio Browser has them (`exact`), otherwise a spot near
// its country's centre, and NaN when the country is unknown too.
struct Station {
    QString uuid;
    QString name;
    QString url;
    QString homepage;
    QString favicon;
    QString country;
    QString countryCode;
    QString language;
    QString tags;
    QString codec;
    int bitrate = 0;
    int votes = 0;
    int clicks = 0;
    double lat = qQNaN();
    double lon = qQNaN();
    bool exact = false;

    bool placed() const { return !qIsNaN(lat) && !qIsNaN(lon); }
};

using StationList = QVector<Station>;
