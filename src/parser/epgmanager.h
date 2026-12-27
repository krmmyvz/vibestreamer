#pragma once
#include "models.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QReadWriteLock>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

class EpgManager : public QObject {
    Q_OBJECT
public:
    explicit EpgManager(QObject *parent = nullptr);

    void load(const QString &url);
    void clear();

    // Returns current and next programme for a given epg channel id
    // Tries exact channelId match first, then falls back to display name
    EpgProgram currentProgram(const QString &channelId) const;
    EpgProgram nextProgram(const QString &channelId) const;
    QList<EpgProgram> programs(const QString &channelId) const;

    // Resolve an epg_channel_id to the actual XMLTV channel id
    QString resolveChannelId(const QString &epgChannelId) const;

    // Exposed for unit tests
    struct ParseResult {
        QHash<QString, QList<EpgProgram>> data;
        QHash<QString, QString>           nameToId;
    };
    static ParseResult parseXmltv(const QByteArray &data, qint64 pruneBeforeTs = 0);
    static qint64 parseXmltvTime(const QString &s);
    static QByteArray gzipDecompress(const QByteArray &data, qint64 maxOutputBytes = 512LL * 1024 * 1024, bool *ok = nullptr);

signals:
    void loaded();
    void loadError(const QString &message);

private:
    struct EpgState {
        QHash<QString, QList<EpgProgram>> data;
        QHash<QString, QString>           nameToId;
        QHash<QString, QString>           channelIdByLower;
    };

    void abortPendingReplies();
    void finalizePendingJob(int generation, const QString &errorMsg = QString());

    QNetworkAccessManager              *m_nam;
    QList<QPointer<QNetworkReply>>      m_activeReplies;
    mutable QReadWriteLock              m_lock{QReadWriteLock::Recursive};
    QHash<QString, QList<EpgProgram>>   m_data;         // channelId → programs
    QHash<QString, QString>             m_nameToId;     // display-name (lower) → channelId
    QHash<QString, QString>             m_channelIdByLower;
    int                                 m_pendingJobs = 0;
    int                                 m_loadGeneration = 0;
    QList<ParseResult>                  m_pendingResults;
    QString                             m_lastError;
};
