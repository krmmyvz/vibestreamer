#pragma once
#include <QList>
#include <QMap>
#include <QString>

enum class SourceType { Xtream, M3U };
enum class StreamType { Live, VOD, Series };
enum class SortOrder  { Provider = 0, NameAsc = 1, NameDesc = 2 };

struct Source {
    QString id;
    QString name;
    SourceType sourceType = SourceType::Xtream;
    QString serverUrl;
    QString username;
    QString password;
    QString m3uUrl;
    QString epgUrl;
    int autoUpdateIntervalHours = 0;
    qint64 lastUpdated = 0; // Unix timestamp
    SortOrder categorySortOrder = SortOrder::Provider;
    SortOrder channelSortOrder  = SortOrder::Provider;
};

struct Category {
    QString id;
    QString name;
    StreamType streamType = StreamType::Live;
    QString sourceId;
    int channelCount = 0;
};

struct Channel {
    QString id;
    QString name;
    QString streamUrl;
    StreamType streamType = StreamType::Live;
    QString sourceId;
    QString categoryId;
    QString categoryName;
    QString logoUrl;
    QString epgChannelId;
    int num = 0;
    bool isFavorite = false;
    // VOD / Series metadata
    QString rating;
    QString year;
    QString plot;
    QString genre;
    QString duration;
    QString director;
    QString cast;
    QString backdropUrl;
    // Optional per-channel HTTP headers (from #EXTVLCOPT in M3U)
    QString httpUserAgent;
    QString httpReferrer;
};

struct SeriesEpisode {
    QString id;
    int season = 1;
    int episodeNum = 1;
    QString title;
    QString streamUrl;
    QString containerExtension;
    QString duration;
    QString plot;
    QString coverUrl;
};

struct SeriesInfo {
    QString seriesId;
    QString name;
    QString plot;
    QString genre;
    QString rating;
    QString year;
    QString coverUrl;
    QMap<int, QList<SeriesEpisode>> seasons;
};

struct EpgProgram {
    QString channelId;
    QString title;
    QString description;
    QString category;
    qint64 startTs = 0;   // Unix timestamp
    qint64 stopTs  = 0;
};
