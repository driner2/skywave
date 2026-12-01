#include "player.h"
#include "stationstore.h"

#include <QMediaMetaData>
#include <QNetworkReply>
#include <QRegularExpression>
#include <memory>
#include <QtAudio>
#include <QUrl>
#include <algorithm>
#include <cmath>

Player::Player(QObject *parent) : QObject(parent) {
    m_player.setAudioOutput(&m_audio);
    m_volume = std::clamp(m_settings.value("volume", 0.7).toDouble(), 0.0, 1.0);
    // Perceived loudness is roughly logarithmic, so the slider maps through
    // Qt's volume scale instead of driving the gain linearly.
    m_audio.setVolume(QtAudio::convertVolume(m_volume, QtAudio::LogarithmicVolumeScale, QtAudio::LinearVolumeScale));
    m_audio.setMuted(m_settings.value("muted", false).toBool());

    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, &Player::stateChanged);
    connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::BufferedMedia || status == QMediaPlayer::LoadedMedia)
            m_stallTimer.stop();
        emit stateChanged();
    });
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &message) {
        m_stallTimer.stop();
        m_icyTimer.stop();
        m_audible = false;
        m_error = message.isEmpty() ? tr("This station can't be played right now.") : message;
        m_wantPlaying = false;
        emit stateChanged();
    });
    connect(&m_player, &QMediaPlayer::metaDataChanged, this, &Player::updateNowPlaying);

    // Qt reports a live stream as buffering for as long as it plays, so
    // "playing" is judged by the position moving instead; five seconds
    // without it moving means the stream has stalled.
    connect(&m_player, &QMediaPlayer::positionChanged, this, [this] {
        m_stallTimer.stop();
        m_silence.start();
        if (!m_audible && m_wantPlaying) {
            m_audible = true;
            emit stateChanged();
        }
    });
    m_silence.setSingleShot(true);
    m_silence.setInterval(5000);
    connect(&m_silence, &QTimer::timeout, this, [this] {
        if (m_audible) {
            m_audible = false;
            m_stallTimer.start();
            emit stateChanged();
        }
    });

    // Song titles: see fetchIcyTitle().
    m_icyTimer.setInterval(20000);
    connect(&m_icyTimer, &QTimer::timeout, this, &Player::fetchIcyTitle);

    // A dead stream can hang in "connecting" forever; say so after a while.
    m_stallTimer.setSingleShot(true);
    m_stallTimer.setInterval(15000);
    connect(&m_stallTimer, &QTimer::timeout, this, [this] {
        if (!m_wantPlaying || !buffering())
            return;
        m_player.stop();
        m_wantPlaying = false;
        m_error = tr("The station didn't answer.");
        emit stateChanged();
    });
}

bool Player::buffering() const { return m_wantPlaying && !m_audible; }

void Player::play(int index, const QString &name, const QString &url) {
    m_index = index;
    m_name = name;
    m_url = url;
    emit stationChanged();
    start();
}

void Player::start() {
    if (m_url.isEmpty())
        return;
    m_error.clear();
    m_nowPlaying.clear();
    emit nowPlayingChanged();
    m_wantPlaying = true;
    m_audible = false;
    m_player.stop();
    m_player.setSource(QUrl(m_url));
    m_player.play();
    m_stallTimer.start();
    m_icySupported = true;
    m_icyTimer.start();
    fetchIcyTitle();
    emit stateChanged();
}

void Player::toggle() {
    if (m_wantPlaying)
        stop();
    else
        start();
}

void Player::stop() {
    m_stallTimer.stop();
    m_silence.stop();
    m_icyTimer.stop();
    if (m_icyReply)
        m_icyReply->abort();
    m_wantPlaying = false;
    m_audible = false;
    m_player.stop();
    emit stateChanged();
}

void Player::setVolume(double volume) {
    volume = std::clamp(volume, 0.0, 1.0);
    if (std::abs(volume - m_volume) < 1e-4)
        return;
    m_volume = volume;
    m_audio.setVolume(QtAudio::convertVolume(m_volume, QtAudio::LogarithmicVolumeScale, QtAudio::LinearVolumeScale));
    m_settings.setValue("volume", m_volume);
    emit volumeChanged();
}

void Player::setMuted(bool muted) {
    if (muted == m_audio.isMuted())
        return;
    m_audio.setMuted(muted);
    m_settings.setValue("muted", muted);
    emit volumeChanged();
}

void Player::updateNowPlaying() {
    // Icecast and Shoutcast streams announce the current song as the title;
    // many stations put their own name there instead, which adds nothing.
    const QMediaMetaData data = m_player.metaData();
    QString title = data.stringValue(QMediaMetaData::Title).simplified();
    const QString artist = data.stringValue(QMediaMetaData::ContributingArtist).simplified();
    if (!artist.isEmpty() && !title.isEmpty() && !title.contains(artist))
        title = artist + " – " + title;
    // Most streams carry no title here at all; then the ICY reader's stands.
    if (!title.isEmpty())
        setNowPlaying(title);
}

void Player::setNowPlaying(QString title) {
    title = title.simplified();
    if (title.compare(m_name, Qt::CaseInsensitive) == 0 || title == "-")
        title.clear();
    if (title != m_nowPlaying) {
        m_nowPlaying = title;
        emit nowPlayingChanged();
    }
}

QString Player::parseIcyTitle(const QByteArray &block) {
    // "StreamTitle='Artist - Song';StreamUrl='';", padded with NULs.
    const QString text = QString::fromUtf8(block).remove(QChar(0));
    static const QRegularExpression pattern("StreamTitle='(.*?)';", QRegularExpression::DotMatchesEverythingOption);
    const auto match = pattern.match(text);
    if (!match.hasMatch())
        return {};
    QString title = match.captured(1);
    // Some servers send the title percent-encoded.
    if (title.contains("%20"))
        title = QUrl::fromPercentEncoding(title.toUtf8());
    return title.simplified();
}

// Icecast and Shoutcast interleave the song title into the stream when asked
// with "Icy-MetaData: 1": after every icy-metaint bytes of audio comes one
// length byte (times 16) and that many bytes of "StreamTitle='…';". Qt's
// player doesn't pass it on, so read up to the first block on a side
// connection now and then, and hang up.
void Player::fetchIcyTitle() {
    if (!m_wantPlaying || !m_icySupported || m_url.isEmpty() || m_icyReply)
        return;
    QNetworkRequest request{QUrl(m_url)};
    request.setRawHeader("Icy-MetaData", "1");
    request.setHeader(QNetworkRequest::UserAgentHeader, StationStore::userAgent());
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network.get(request);
    m_icyReply = reply;
    auto buffer = std::make_shared<QByteArray>();
    auto metaint = std::make_shared<int>(-1);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, buffer, metaint] {
        if (*metaint < 0) {
            *metaint = reply->rawHeader("icy-metaint").toInt();
            if (*metaint <= 0) {
                // No titles in this stream (or it's HLS); stop asking.
                m_icySupported = false;
                reply->abort();
                return;
            }
        }
        buffer->append(reply->readAll());
        if (buffer->size() > *metaint) {
            const int length = uint8_t(buffer->at(*metaint)) * 16;
            if (length == 0) {
                reply->abort();
                return;
            }
            if (buffer->size() >= *metaint + 1 + length) {
                const QString title = parseIcyTitle(buffer->mid(*metaint + 1, length));
                if (!title.isEmpty())
                    setNowPlaying(title);
                reply->abort();
            }
        }
        if (buffer->size() > 1024 * 1024)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_icyReply == reply)
            m_icyReply = nullptr;
        reply->deleteLater();
    });
}
