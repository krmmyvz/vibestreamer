#include "xtreamclient.h"
#include "security.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>
#include <QtConcurrent>

#include <algorithm>

XtreamClient::XtreamClient(const Source &source, QObject *parent)
    : QObject(parent)
    , m_source(source)
    , m_base(source.serverUrl.trimmed())
    , m_nam(new QNetworkAccessManager(this))
{
    while (m_base.endsWith(QLatin1Char('/')))
        m_base.chop(1);
}

QString XtreamClient::buildApiUrl(const QString &action,
                                  const QList<QPair<QString, QString>> &extraParams) const
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("username"), m_source.username);
    q.addQueryItem(QStringLiteral("password"), m_source.password);
    if (!action.isEmpty())
        q.addQueryItem(QStringLiteral("action"), action);
    for (const auto &kv : extraParams)
        q.addQueryItem(kv.first, kv.second);

    QUrl u(m_base + QStringLiteral("/player_api.php"));
    u.setQuery(q);
    return u.toString(QUrl::FullyEncoded);
}

QString XtreamClient::encodedPathAuth() const
{
    return QString::fromLatin1(QUrl::toPercentEncoding(m_source.username))
           + QLatin1Char('/')
           + QString::fromLatin1(QUrl::toPercentEncoding(m_source.password));
}

void XtreamClient::get(const QString &url,
                       std::function<void(QByteArray, QString)> cb)
{
    if (!Security::isSafeHttpUrl(url)) {
        cb({}, QStringLiteral("Rejected URL with disallowed scheme"));
        return;
    }

    const QString ua = QStringLiteral("Vibestreamer/%1").arg(
        QCoreApplication::applicationVersion().isEmpty()
            ? QStringLiteral("1.3.5")
            : QCoreApplication::applicationVersion());

    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("User-Agent", ua.toUtf8());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            cb({}, reply->errorString());
            return;
        }
        constexpr qint64 kMaxApiBytes = 150LL * 1024 * 1024; // 150 MB
        const QByteArray raw = reply->read(kMaxApiBytes + 1);
        if (raw.size() > kMaxApiBytes) {
            cb({}, QStringLiteral("Server response exceeded 150 MB limit"));
            return;
        }
        cb(raw, {});
    });
}

void XtreamClient::testConnection(std::function<void(bool, QString)> cb)
{
    const QString url = buildApiUrl();
    get(url, [cb](QByteArray data, QString err) {
        if (!err.isEmpty()) { cb(false, err); return; }
        const QJsonObject obj = QJsonDocument::fromJson(data).object();
        if (!obj.contains(QStringLiteral("user_info"))) {
            cb(false, QStringLiteral("Invalid server response"));
            return;
        }
        const QJsonObject ui = obj[u"user_info"].toObject();
        const int auth = ui[u"auth"].toVariant().toInt();
        const QString status = ui[u"status"].toString();
        if (auth == 0) {
            cb(false, QStringLiteral("Authentication failed (invalid credentials)"));
            return;
        }
        if (!status.isEmpty() && status.compare(QLatin1String("Active"), Qt::CaseInsensitive) != 0) {
            cb(false, QStringLiteral("Account status: %1").arg(status));
            return;
        }
        cb(true, {});
    });
}

// ─── Categories ─────────────────────────────────────────────────────────────

static QList<Category> parseCategories(const QByteArray &data,
                                       StreamType        type,
                                       const QString    &sourceId)
{
    QList<Category> list;
    const QJsonArray arr = QJsonDocument::fromJson(data).array();
    list.reserve(arr.size());
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Category cat;
        cat.id         = o[u"category_id"].toVariant().toString();
        cat.name       = o[u"category_name"].toString(QStringLiteral("Unknown"));
        cat.streamType = type;
        cat.sourceId   = sourceId;
        list.append(std::move(cat));
    }
    return list;
}

void XtreamClient::getLiveCategories(std::function<void(QList<Category>, QString)> cb)
{
    const QString url = buildApiUrl(QStringLiteral("get_live_categories"));
    get(url, [cb, this](QByteArray data, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }
        cb(parseCategories(data, StreamType::Live, m_source.id), {});
    });
}

void XtreamClient::getVodCategories(std::function<void(QList<Category>, QString)> cb)
{
    const QString url = buildApiUrl(QStringLiteral("get_vod_categories"));
    get(url, [cb, this](QByteArray data, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }
        cb(parseCategories(data, StreamType::VOD, m_source.id), {});
    });
}

void XtreamClient::getSeriesCategories(std::function<void(QList<Category>, QString)> cb)
{
    const QString url = buildApiUrl(QStringLiteral("get_series_categories"));
    get(url, [cb, this](QByteArray data, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }
        cb(parseCategories(data, StreamType::Series, m_source.id), {});
    });
}

// ─── Streams (offloaded JSON parsing to QtConcurrent) ───────────────────────

void XtreamClient::getLiveStreams(const QString &categoryId,
                                  std::function<void(QList<Channel>, QString)> cb)
{
    QList<QPair<QString, QString>> params;
    if (!categoryId.isEmpty())
        params.append({QStringLiteral("category_id"), categoryId});
    const QString url = buildApiUrl(QStringLiteral("get_live_streams"), params);

    const QString base = m_base;
    const QString pathAuth = encodedPathAuth();
    const QString sourceId = m_source.id;

    get(url, [this, cb, base, pathAuth, sourceId](QByteArray data, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }
        auto *watcher = new QFutureWatcher<QList<Channel>>(this);
        connect(watcher, &QFutureWatcher<QList<Channel>>::finished, this, [watcher, cb]() {
            QList<Channel> list = watcher->result();
            watcher->deleteLater();
            cb(std::move(list), {});
        });
        watcher->setFuture(QtConcurrent::run([data, base, pathAuth, sourceId]() {
            QList<Channel> list;
            const QJsonArray arr = QJsonDocument::fromJson(data).array();
            list.reserve(arr.size());
            const QString prefix = base + QStringLiteral("/live/") + pathAuth + QLatin1Char('/');
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                const QString sid   = o[u"stream_id"].toVariant().toString();
                Channel ch;
                ch.id           = sid;
                ch.name         = o[u"name"].toString();
                ch.streamUrl    = prefix + sid + QStringLiteral(".ts");
                ch.streamType   = StreamType::Live;
                ch.sourceId     = sourceId;
                ch.categoryId   = o[u"category_id"].toVariant().toString();
                ch.logoUrl      = o[u"stream_icon"].toString();
                ch.epgChannelId = o[u"epg_channel_id"].toString();
                ch.num          = o[u"num"].toInt();
                list.append(std::move(ch));
            }
            return list;
        }));
    });
}

void XtreamClient::getVodStreams(const QString &categoryId,
                                 std::function<void(QList<Channel>, QString)> cb)
{
    QList<QPair<QString, QString>> params;
    if (!categoryId.isEmpty())
        params.append({QStringLiteral("category_id"), categoryId});
    const QString url = buildApiUrl(QStringLiteral("get_vod_streams"), params);

    const QString base = m_base;
    const QString pathAuth = encodedPathAuth();
    const QString sourceId = m_source.id;

    get(url, [this, cb, base, pathAuth, sourceId](QByteArray data, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }
        auto *watcher = new QFutureWatcher<QList<Channel>>(this);
        connect(watcher, &QFutureWatcher<QList<Channel>>::finished, this, [watcher, cb]() {
            QList<Channel> list = watcher->result();
            watcher->deleteLater();
            cb(std::move(list), {});
        });
        watcher->setFuture(QtConcurrent::run([data, base, pathAuth, sourceId]() {
            QList<Channel> list;
            const QJsonArray arr = QJsonDocument::fromJson(data).array();
            list.reserve(arr.size());
            const QString prefix = base + QStringLiteral("/movie/") + pathAuth + QLatin1Char('/');
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                const QString sid   = o[u"stream_id"].toVariant().toString();
                const QString ext   = o[u"container_extension"].toString(QStringLiteral("mp4"));
                Channel ch;
                ch.id          = sid;
                ch.name        = o[u"name"].toString();
                ch.streamUrl   = prefix + sid + QLatin1Char('.') + ext;
                ch.streamType  = StreamType::VOD;
                ch.sourceId    = sourceId;
                ch.categoryId  = o[u"category_id"].toVariant().toString();
                ch.logoUrl     = o[u"stream_icon"].toString();
                ch.rating      = o[u"rating"].toVariant().toString();
                ch.year        = o[u"year"].toVariant().toString();
                ch.plot        = o[u"plot"].toString();
                ch.genre       = o[u"genre"].toString();
                ch.duration    = o[u"duration"].toVariant().toString();
                ch.director    = o[u"director"].toString();
                ch.cast        = o[u"cast"].toString();
                const QJsonValue bp = o[u"backdrop_path"];
                if (bp.isArray() && !bp.toArray().isEmpty())
                    ch.backdropUrl = bp.toArray().first().toString();
                list.append(std::move(ch));
            }
            return list;
        }));
    });
}

void XtreamClient::getSeries(const QString &categoryId,
                             std::function<void(QList<Channel>, QString)> cb)
{
    QList<QPair<QString, QString>> params;
    if (!categoryId.isEmpty())
        params.append({QStringLiteral("category_id"), categoryId});
    const QString url = buildApiUrl(QStringLiteral("get_series"), params);

    const QString base = m_base;
    const QString pathAuth = encodedPathAuth();
    const QString sourceId = m_source.id;

    get(url, [this, cb, base, pathAuth, sourceId](QByteArray data, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }
        auto *watcher = new QFutureWatcher<QList<Channel>>(this);
        connect(watcher, &QFutureWatcher<QList<Channel>>::finished, this, [watcher, cb]() {
            QList<Channel> list = watcher->result();
            watcher->deleteLater();
            cb(std::move(list), {});
        });
        watcher->setFuture(QtConcurrent::run([data, base, pathAuth, sourceId]() {
            QList<Channel> list;
            const QJsonArray arr = QJsonDocument::fromJson(data).array();
            list.reserve(arr.size());
            const QString prefix = base + QStringLiteral("/series/") + pathAuth + QLatin1Char('/');
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                const QString sid   = o[u"series_id"].toVariant().toString();
                Channel ch;
                ch.id         = sid;
                ch.name       = o[u"name"].toString();
                // Placeholder identifier; real playback resolves episodes via getSeriesInfo()
                ch.streamUrl  = prefix + sid;
                ch.streamType = StreamType::Series;
                ch.sourceId   = sourceId;
                ch.categoryId = o[u"category_id"].toVariant().toString();
                ch.logoUrl    = o[u"cover"].toString();
                ch.rating     = o[u"rating"].toVariant().toString();
                ch.year       = o[u"releaseDate"].toString();
                ch.plot       = o[u"plot"].toString();
                ch.genre      = o[u"genre"].toString();
                ch.cast       = o[u"cast"].toString();
                ch.director   = o[u"director"].toString();
                list.append(std::move(ch));
            }
            return list;
        }));
    });
}

void XtreamClient::getSeriesInfo(const QString &seriesId,
                                 std::function<void(SeriesInfo, QString)> cb)
{
    const QString url = buildApiUrl(
        QStringLiteral("get_series_info"),
        {{QStringLiteral("series_id"), seriesId}});

    const QString prefix = m_base + QStringLiteral("/series/") + encodedPathAuth() + QLatin1Char('/');

    get(url, [this, cb, seriesId, prefix](QByteArray data, QString err) {
        if (!err.isEmpty()) { cb({}, err); return; }

        auto *watcher = new QFutureWatcher<SeriesInfo>(this);
        connect(watcher, &QFutureWatcher<SeriesInfo>::finished, this, [watcher, cb]() {
            SeriesInfo info = watcher->result();
            watcher->deleteLater();
            cb(std::move(info), {});
        });

        watcher->setFuture(QtConcurrent::run([data, seriesId, prefix]() {
            SeriesInfo info;
            info.seriesId = seriesId;

            const QJsonObject root = QJsonDocument::fromJson(data).object();
            const QJsonObject meta = root[u"info"].toObject();
            info.name     = meta[u"name"].toString();
            info.plot     = meta[u"plot"].toString();
            info.genre    = meta[u"genre"].toString();
            info.rating   = meta[u"rating"].toVariant().toString();
            info.year     = meta[u"releaseDate"].toString();
            info.coverUrl = meta[u"cover"].toString();

            const QJsonObject episodesObj = root[u"episodes"].toObject();
            for (auto it = episodesObj.constBegin(); it != episodesObj.constEnd(); ++it) {
                const int seasonNum = it.key().toInt();
                QList<SeriesEpisode> eps;
                const QJsonArray arr = it.value().toArray();
                eps.reserve(arr.size());
                for (const QJsonValue &ev : arr) {
                    const QJsonObject eo = ev.toObject();
                    SeriesEpisode ep;
                    ep.id                 = eo[u"id"].toVariant().toString();
                    ep.season             = eo[u"season"].toVariant().toInt();
                    if (ep.season <= 0) ep.season = seasonNum;
                    ep.episodeNum         = eo[u"episode_num"].toVariant().toInt();
                    ep.title              = eo[u"title"].toString();
                    ep.containerExtension = eo[u"container_extension"].toString(QStringLiteral("mp4"));
                    if (ep.containerExtension.isEmpty())
                        ep.containerExtension = QStringLiteral("mp4");
                    ep.streamUrl          = prefix + ep.id + QLatin1Char('.') + ep.containerExtension;

                    const QJsonObject epInfo = eo[u"info"].toObject();
                    ep.duration = epInfo[u"duration"].toVariant().toString();
                    ep.plot     = epInfo[u"plot"].toString();
                    ep.coverUrl = epInfo[u"movie_image"].toString();
                    eps.append(std::move(ep));
                }
                std::sort(eps.begin(), eps.end(), [](const SeriesEpisode &a, const SeriesEpisode &b) {
                    return a.episodeNum < b.episodeNum;
                });
                if (!eps.isEmpty())
                    info.seasons.insert(seasonNum > 0 ? seasonNum : 1, std::move(eps));
            }
            return info;
        }));
    });
}

QString XtreamClient::epgUrl() const
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("username"), m_source.username);
    q.addQueryItem(QStringLiteral("password"), m_source.password);
    QUrl u(m_base + QStringLiteral("/xmltv.php"));
    u.setQuery(q);
    return u.toString(QUrl::FullyEncoded);
}
