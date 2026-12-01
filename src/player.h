#pragma once

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QObject>
#include <QSettings>
#include <QTimer>

// Plays one station's stream. Internet radio is a live stream, so "pause"
// stops it, and playing again reconnects to hear what's on now rather than
// what was buffered minutes ago.
class Player : public QObject {
    Q_OBJECT
    Q_PROPERTY(int stationIndex READ stationIndex NOTIFY stationChanged)
    Q_PROPERTY(QString stationName READ stationName NOTIFY stationChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QString nowPlaying READ nowPlaying NOTIFY nowPlayingChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY volumeChanged)

public:
    explicit Player(QObject *parent = nullptr);

    int stationIndex() const { return m_index; }
    QString stationName() const { return m_name; }
    bool playing() const { return m_wantPlaying; }
    bool buffering() const;
    QString error() const { return m_error; }
    QString nowPlaying() const { return m_nowPlaying; }
    double volume() const { return m_volume; }
    void setVolume(double volume);
    bool muted() const { return m_audio.isMuted(); }
    void setMuted(bool muted);

    Q_INVOKABLE void play(int index, const QString &name, const QString &url);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void stop();

    static QString parseIcyTitle(const QByteArray &block);

signals:
    void stationChanged();
    void stateChanged();
    void nowPlayingChanged();
    void volumeChanged();

private:
    void start();
    void updateNowPlaying();
    void setNowPlaying(QString title);
    void fetchIcyTitle();

    QMediaPlayer m_player;
    QAudioOutput m_audio;
    QSettings m_settings;
    QTimer m_stallTimer;
    QTimer m_silence;
    QTimer m_icyTimer;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_icyReply;
    bool m_icySupported = true;
    bool m_audible = false;
    int m_index = -1;
    QString m_name;
    QString m_url;
    bool m_wantPlaying = false;
    QString m_error;
    QString m_nowPlaying;
    double m_volume = 0.7;
};
