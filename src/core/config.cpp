#include "config.h"

#include <QColor>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

Config::Config(const QString &overridePath)
    : m_overridePath(overridePath)
{
    shortcuts.insert(QStringLiteral("play_pause"),       QStringLiteral("Space"));
    shortcuts.insert(QStringLiteral("fullscreen"),       QStringLiteral("F11"));
    shortcuts.insert(QStringLiteral("mute"),             QStringLiteral("M"));
    shortcuts.insert(QStringLiteral("vol_up"),           QStringLiteral("Up"));
    shortcuts.insert(QStringLiteral("vol_down"),         QStringLiteral("Down"));
    shortcuts.insert(QStringLiteral("ch_next"),          QStringLiteral("N"));
    shortcuts.insert(QStringLiteral("ch_prev"),          QStringLiteral("P"));
    shortcuts.insert(QStringLiteral("info"),             QStringLiteral("I"));
    shortcuts.insert(QStringLiteral("audio"),            QStringLiteral("A"));
    shortcuts.insert(QStringLiteral("subs"),             QStringLiteral("S"));
    shortcuts.insert(QStringLiteral("favorite"),         QStringLiteral("F"));
    shortcuts.insert(QStringLiteral("refresh_playlist"), QStringLiteral("F5"));

    load();
}

Config::~Config()
{
    if (m_saveTimer)
        m_saveTimer->stop();
    if (m_dirty)
        doSave();
}

QString Config::configFilePath() const
{
    if (!m_overridePath.isEmpty()) {
        QFileInfo fi(m_overridePath);
        QDir().mkpath(fi.absolutePath());
        return m_overridePath;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/config.json");
}

QString Config::favoriteKey(const QString &streamUrl)
{
    if (streamUrl.isEmpty())
        return {};
    if (streamUrl.startsWith(QStringLiteral("sha256:")))
        return streamUrl;
    const QByteArray digest = QCryptographicHash::hash(
        streamUrl.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QStringLiteral("sha256:") + QString::fromLatin1(digest);
}

void Config::load()
{
    QFile f(configFilePath());
    if (!f.open(QIODevice::ReadOnly))
        return;

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;

    const QJsonObject root = doc.object();

    for (const QJsonValue &v : root[u"sources"].toArray()) {
        const QJsonObject s = v.toObject();
        Source src;
        src.id         = s[u"id"].toString();
        src.name       = s[u"name"].toString();
        src.sourceType = s[u"source_type"].toString() == QLatin1String("m3u")
                             ? SourceType::M3U
                             : SourceType::Xtream;
        src.serverUrl  = s[u"server_url"].toString();
        src.username   = s[u"username"].toString();
        src.password   = s[u"password"].toString();
        src.m3uUrl     = s[u"m3u_url"].toString();
        src.epgUrl     = s[u"epg_url"].toString();
        src.autoUpdateIntervalHours = qBound(0, s[u"auto_update_interval_hours"].toInt(0), 168);
        src.lastUpdated = s[u"last_updated"].toInteger(0);
        src.categorySortOrder = static_cast<SortOrder>(
            qBound(0, s[u"category_sort_order"].toInt(0), 2));
        src.channelSortOrder = static_cast<SortOrder>(
            qBound(0, s[u"channel_sort_order"].toInt(0), 2));
        sources.append(src);
    }

    // Migrate legacy plaintext stream URLs in favorites to credential-free SHA-256 hashes
    bool migratedFavorites = false;
    for (const QJsonValue &v : root[u"favorites"].toArray()) {
        const QString raw = v.toString();
        if (raw.isEmpty()) continue;
        const QString key = favoriteKey(raw);
        if (key != raw)
            migratedFavorites = true;
        if (!m_favoriteSet.contains(key)) {
            m_favoriteSet.insert(key);
            favorites.append(key);
        }
    }

    for (const QJsonValue &v : root[u"search_history"].toArray())
        searchHistory.append(v.toString());

    if (root.contains(u"shortcuts")) {
        const QJsonObject shObj = root[u"shortcuts"].toObject();
        for (auto it = shObj.constBegin(); it != shObj.constEnd(); ++it) {
            shortcuts.insert(it.key(), it.value().toString());
        }
    }

    lastSourceId          = root[u"last_source_id"].toString();
    lastChannelId         = root[u"last_channel_id"].toString();
    lastChannelSourceId   = root[u"last_channel_source_id"].toString();
    lastChannelUrl        = root[u"last_channel_url"].toString();
    lastCategoryId        = root[u"last_category_id"].toString();
    lastStreamType  = qBound(0, root[u"last_stream_type"].toInt(0), 2);
    viewMode        = qBound(0, root[u"view_mode"].toInt(0), 1);
    volume          = qBound(0, root[u"volume"].toInt(100), 200);
    statePersistence= root[u"state_persistence"].toBool(true);
    windowWidth     = qBound(320,  root[u"window_width"].toInt(1280),  7680);
    windowHeight    = qBound(240,  root[u"window_height"].toInt(720),  4320);
    showEpg         = root[u"show_epg"].toBool(true);
    minimizeToTray  = root[u"minimize_to_tray"].toBool(false);
    language        = root[u"language"].toString(QStringLiteral("en"));
    recordPath      = root[u"record_path"].toString();
    themeMode       = qBound(0, root[u"theme_mode"].toInt(0), 1);
    accentColor     = root[u"accent_color"].toString(QStringLiteral("#BB86FC"));
    if (!QColor(accentColor).isValid())
        accentColor = QStringLiteral("#BB86FC");
    mpvHwDecode     = root[u"mpv_hw_decode"].toString(QStringLiteral("auto-safe"));
    mpvExtraArgs    = root[u"mpv_extra_args"].toString();

    if (migratedFavorites)
        doSave();
}

void Config::save()
{
    m_dirty = true;
    if (!QCoreApplication::instance()) {
        // Headless/unit-test context without event loop — write immediately
        doSave();
        m_dirty = false;
        return;
    }
    if (!m_saveTimer) {
        m_saveTimer = std::make_unique<QTimer>();
        m_saveTimer->setSingleShot(true);
        m_saveTimer->setInterval(300);
        QObject::connect(m_saveTimer.get(), &QTimer::timeout, m_saveTimer.get(), [this]() {
            if (m_dirty) {
                doSave();
                m_dirty = false;
            }
        });
    }
    m_saveTimer->start();
}

void Config::flushSave()
{
    if (m_saveTimer)
        m_saveTimer->stop();
    doSave();
    m_dirty = false;
}

void Config::doSave()
{
    QJsonArray srcArr;
    for (const Source &s : sources) {
        QJsonObject o;
        o[u"id"]          = s.id;
        o[u"name"]        = s.name;
        o[u"source_type"] = s.sourceType == SourceType::M3U
                                ? QLatin1String("m3u")
                                : QLatin1String("xtream");
        o[u"server_url"]  = s.serverUrl;
        o[u"username"]    = s.username;
        o[u"password"]    = s.password;
        o[u"m3u_url"]     = s.m3uUrl;
        o[u"epg_url"]     = s.epgUrl;
        o[u"auto_update_interval_hours"] = s.autoUpdateIntervalHours;
        o[u"last_updated"]        = s.lastUpdated;
        o[u"category_sort_order"] = static_cast<int>(s.categorySortOrder);
        o[u"channel_sort_order"]  = static_cast<int>(s.channelSortOrder);
        srcArr.append(o);
    }

    QJsonArray favArr;
    for (const QString &f : favorites)
        favArr.append(f);

    QJsonArray histArr;
    for (const QString &s : searchHistory)
        histArr.append(s);

    QJsonObject shObj;
    for (auto it = shortcuts.constBegin(); it != shortcuts.constEnd(); ++it) {
        shObj[it.key()] = it.value();
    }

    QJsonObject root;
    root[u"sources"]          = srcArr;
    root[u"favorites"]        = favArr;
    root[u"search_history"]   = histArr;
    root[u"shortcuts"]        = shObj;
    root[u"last_source_id"]          = lastSourceId;
    root[u"last_channel_id"]         = lastChannelId;
    root[u"last_channel_source_id"]  = lastChannelSourceId;
    // Note: last_channel_url intentionally NOT saved — credentials must not persist
    root[u"last_category_id"]        = lastCategoryId;
    root[u"last_stream_type"] = lastStreamType;
    root[u"view_mode"]        = viewMode;
    root[u"volume"]           = volume;
    root[u"state_persistence"] = statePersistence;
    root[u"window_width"]     = windowWidth;
    root[u"window_height"]    = windowHeight;
    root[u"show_epg"]         = showEpg;
    root[u"minimize_to_tray"] = minimizeToTray;
    root[u"language"]         = language;
    root[u"record_path"]      = recordPath;
    root[u"theme_mode"]       = themeMode;
    root[u"accent_color"]     = accentColor;
    root[u"mpv_hw_decode"]    = mpvHwDecode;
    root[u"mpv_extra_args"]   = mpvExtraArgs;

    const QString path = configFilePath();
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    f.write(QJsonDocument(root).toJson());
    if (f.commit()) {
        // Restrict permissions to owner read/write since sources may contain credentials
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

void Config::addSource(Source source)
{
    if (source.id.isEmpty())
        source.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    sources.append(source);
    flushSave();
}

void Config::removeSource(const QString &sourceId)
{
    sources.removeIf([&](const Source &s){ return s.id == sourceId; });
    flushSave();
}

void Config::updateSource(const Source &source)
{
    for (Source &s : sources) {
        if (s.id == source.id) { s = source; break; }
    }
    flushSave();
}

Source *Config::getSource(const QString &sourceId)
{
    for (Source &s : sources)
        if (s.id == sourceId) return &s;
    return nullptr;
}

bool Config::toggleFavorite(const QString &streamUrl)
{
    const QString key = favoriteKey(streamUrl);
    if (key.isEmpty())
        return false;

    if (m_favoriteSet.contains(key)) {
        m_favoriteSet.remove(key);
        favorites.removeAll(key);
        save();
        return false;
    }
    m_favoriteSet.insert(key);
    favorites.append(key);
    save();
    return true;
}

bool Config::isFavorite(const QString &streamUrl) const
{
    const QString key = favoriteKey(streamUrl);
    return !key.isEmpty() && m_favoriteSet.contains(key);
}
