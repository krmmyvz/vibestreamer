#pragma once
#include <QDir>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPixmap>
#include <QQueue>
#include <QSet>
#include <QTimer>

class ImageCache : public QObject {
    Q_OBJECT
public:
    static ImageCache& instance() {
        static ImageCache cm;
        return cm;
    }

    // Requests an image. If cached, returns the pixmap synchronously and sets `ok` to true.
    // Otherwise sets `ok` to false, queues an async disk/network lookup, and emits `imageLoaded`.
    QPixmap get(const QString &url, bool *ok = nullptr);

    // Clear queued (not yet started) downloads when switching category/source so visible
    // rows in the new view load immediately.
    void clearQueue();

signals:
    void imageLoaded(const QString &url, const QPixmap &pixmap);

private:
    ImageCache(QObject *parent = nullptr);
    ~ImageCache() override = default;

    void processQueue();
    void shutdown();
    void pruneDiskCacheAsync();
    QString getDiskCachePath(const QString &url) const;
    void insertToMemCache(const QString &url, const QPixmap &pixmap);

    QNetworkAccessManager *m_net = nullptr;
    QHash<QString, QPixmap> m_cache;
    QList<QString> m_lruOrder;         // LRU eviction order (front = oldest)
    QHash<QString, QNetworkReply*> m_pending;
    QHash<QString, qint64> m_failedAt; // Negative cache: URL → failure Unix timestamp
    QSet<QString> m_diskPending;       // URLs with in-flight disk cache lookups
    QQueue<QString> m_queue;           // URLs waiting to be fetched
    QSet<QString> m_queuedSet;         // O(1) check if already in queue
    QTimer m_throttleTimer;
    QDir m_cacheDir;
    bool m_shuttingDown = false;

    static constexpr int MaxConcurrent      = 6;    // max simultaneous downloads
    static constexpr int MaxMemCache        = 500;  // max pixmaps kept in memory
    static constexpr int MaxDiskFiles       = 2000; // max cached logo files on disk
    static constexpr int LogoThumbSize      = 96;   // crisp on 2x HiDPI and Grid cards
    static constexpr qint64 NegativeTtlSecs = 600;  // retry failed URLs after 10 min
};
