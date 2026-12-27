#include "imagecache.h"
#include "devstats.h"
#include "security.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrent>

#include <algorithm>
#include <utility>

void ImageCache::insertToMemCache(const QString &url, const QPixmap &pixmap)
{
    if (m_cache.contains(url)) {
        m_lruOrder.removeOne(url);
    } else if (m_cache.size() >= MaxMemCache) {
        const int toEvict = MaxMemCache / 10;
        for (int i = 0; i < toEvict && !m_lruOrder.isEmpty(); ++i) {
            m_cache.remove(m_lruOrder.takeFirst());
        }
    }
    m_cache.insert(url, pixmap);
    m_lruOrder.append(url);
    DEV_STAT("image_cache_entries", m_cache.size());
}

ImageCache::ImageCache(QObject *parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
{
    const QString cachePath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                              + QDir::separator() + QStringLiteral("logos");
    m_cacheDir.setPath(cachePath);
    if (!m_cacheDir.exists())
        m_cacheDir.mkpath(QStringLiteral("."));

    m_throttleTimer.setSingleShot(true);
    m_throttleTimer.setInterval(10);
    connect(&m_throttleTimer, &QTimer::timeout, this, &ImageCache::processQueue);

    if (auto *app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this, &ImageCache::shutdown);
    }

    pruneDiskCacheAsync();
}

void ImageCache::shutdown()
{
    m_shuttingDown = true;
    m_throttleTimer.stop();
    m_queue.clear();
    m_queuedSet.clear();
    for (QNetworkReply *reply : std::as_const(m_pending)) {
        if (reply) {
            reply->abort();
            reply->deleteLater();
        }
    }
    m_pending.clear();
    delete m_net;
    m_net = nullptr;
}

void ImageCache::clearQueue()
{
    m_queue.clear();
    m_queuedSet.clear();
}

void ImageCache::pruneDiskCacheAsync()
{
    const QString dirPath = m_cacheDir.absolutePath();
    (void)QtConcurrent::run([dirPath]() {
        QDir dir(dirPath);
        QFileInfoList files = dir.entryInfoList({QStringLiteral("*.png")}, QDir::Files);
        if (files.size() <= MaxDiskFiles)
            return;
        std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
            return a.lastModified() < b.lastModified();
        });
        const int toDelete = files.size() - MaxDiskFiles;
        for (int i = 0; i < toDelete; ++i)
            QFile::remove(files[i].absoluteFilePath());
    });
}

QString ImageCache::getDiskCachePath(const QString &url) const
{
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Md5).toHex());
    return m_cacheDir.absoluteFilePath(hash + QStringLiteral(".png"));
}

QPixmap ImageCache::get(const QString &url, bool *ok)
{
    if (url.isEmpty() || m_shuttingDown || !m_net) {
        if (ok) *ok = false;
        return QPixmap();
    }

    // Fast path: memory cache hit + refresh LRU position
    auto it = m_cache.constFind(url);
    if (it != m_cache.constEnd()) {
        if (ok) *ok = true;
        if (!m_lruOrder.isEmpty() && m_lruOrder.last() != url) {
            m_lruOrder.removeOne(url);
            m_lruOrder.append(url);
        }
        return *it;
    }

    if (ok) *ok = false;

    // Negative cache check: avoid retrying broken logo URLs on every paint
    const auto failIt = m_failedAt.constFind(url);
    if (failIt != m_failedAt.constEnd()) {
        if (QDateTime::currentSecsSinceEpoch() - *failIt < NegativeTtlSecs)
            return QPixmap();
        m_failedAt.erase(failIt);
    }

    if (m_pending.contains(url) || m_queuedSet.contains(url) || m_diskPending.contains(url))
        return QPixmap();

    const QString diskPath = getDiskCachePath(url);
    m_diskPending.insert(url);

    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, url, watcher]() {
        m_diskPending.remove(url);
        const QImage img = watcher->result();
        watcher->deleteLater();

        if (m_shuttingDown || !m_net)
            return;

        if (!img.isNull()) {
            const QPixmap pixmap = QPixmap::fromImage(img);
            insertToMemCache(url, pixmap);
            emit imageLoaded(url, pixmap);
            return;
        }

        if (!m_cache.contains(url) && !m_pending.contains(url) && !m_queuedSet.contains(url)) {
            m_queue.enqueue(url);
            m_queuedSet.insert(url);
            if (!m_throttleTimer.isActive())
                m_throttleTimer.start();
        }
    });

    watcher->setFuture(QtConcurrent::run([diskPath]() {
        QImage img;
        if (QFile::exists(diskPath))
            img.load(diskPath);
        return img;
    }));

    return QPixmap();
}

void ImageCache::processQueue()
{
    if (m_shuttingDown || !m_net)
        return;

    while (!m_queue.isEmpty() && m_pending.size() < MaxConcurrent) {
        const QString url = m_queue.dequeue();
        m_queuedSet.remove(url);

        if (m_cache.contains(url))
            continue;

        if (!Security::isSafeHttpUrl(url)) {
            m_failedAt.insert(url, QDateTime::currentSecsSinceEpoch());
            continue;
        }

        QNetworkRequest req{QUrl(url)};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(10000); // 10s timeout prevents hung logo servers from starving slots

        QNetworkReply *reply = m_net->get(req);
        m_pending.insert(url, reply);

        connect(reply, &QNetworkReply::finished, this, [this, url, reply]() {
            m_pending.remove(url);
            reply->deleteLater();

            if (m_shuttingDown || !m_net)
                return;

            if (reply->error() == QNetworkReply::NoError) {
                constexpr qint64 kMaxLogoBytes = 2LL * 1024 * 1024; // 2 MB
                const QByteArray rawData = reply->read(kMaxLogoBytes + 1);
                if (rawData.size() > kMaxLogoBytes) {
                    m_failedAt.insert(url, QDateTime::currentSecsSinceEpoch());
                } else {
                    auto *watcher = new QFutureWatcher<QImage>(this);
                    const QString diskPath = getDiskCachePath(url);

                    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, url, watcher]() {
                        const QImage img = watcher->result();
                        watcher->deleteLater();
                        if (m_shuttingDown)
                            return;

                        if (!img.isNull()) {
                            const QPixmap pixmap = QPixmap::fromImage(img);
                            insertToMemCache(url, pixmap);
                            emit imageLoaded(url, pixmap);
                        } else {
                            m_failedAt.insert(url, QDateTime::currentSecsSinceEpoch());
                        }
                    });

                    watcher->setFuture(QtConcurrent::run([rawData, diskPath]() {
                        QImage img;
                        if (img.loadFromData(rawData)) {
                            QImage scaled = img.scaled(LogoThumbSize, LogoThumbSize,
                                                       Qt::KeepAspectRatio,
                                                       Qt::SmoothTransformation);
                            scaled.save(diskPath, "PNG");
                            return scaled;
                        }
                        return QImage();
                    }));
                }
            } else {
                m_failedAt.insert(url, QDateTime::currentSecsSinceEpoch());
            }

            if (!m_queue.isEmpty() && !m_throttleTimer.isActive())
                m_throttleTimer.start();
        });
    }
}
