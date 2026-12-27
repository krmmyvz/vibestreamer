#include "epgmanager.h"
#include "devstats.h"
#include "security.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimeZone>
#include <QXmlStreamReader>
#include <QtConcurrent>

#include <algorithm>
#include <utility>
#include <zlib.h>

// ─── Gzip decompression (with zip-bomb output size guard) ────────────────────

QByteArray EpgManager::gzipDecompress(const QByteArray &data, qint64 maxOutputBytes, bool *ok)
{
    if (ok) *ok = true;
    if (data.size() < 2)
        return data;

    // Check gzip magic bytes
    if (static_cast<unsigned char>(data[0]) != 0x1f ||
        static_cast<unsigned char>(data[1]) != 0x8b)
        return data; // not gzip, return as-is

    z_stream strm{};
    strm.next_in  = reinterpret_cast<Bytef *>(const_cast<char *>(data.data()));
    strm.avail_in = static_cast<uInt>(data.size());

    // 15 + 32 = auto-detect gzip/zlib wrapper
    if (inflateInit2(&strm, 15 + 32) != Z_OK) {
        if (ok) *ok = false;
        return {};
    }

    QByteArray out;
    out.reserve(qMin<qint64>(static_cast<qint64>(data.size()) * 4, maxOutputBytes));
    char buf[32768];
    int ret = Z_OK;
    do {
        strm.next_out  = reinterpret_cast<Bytef *>(buf);
        strm.avail_out = sizeof(buf);
        ret = inflate(&strm, Z_NO_FLUSH);
        if (ret == Z_MEM_ERROR || ret == Z_DATA_ERROR || ret == Z_NEED_DICT) {
            if (ok) *ok = false;
            inflateEnd(&strm);
            return {};
        }
        const int produced = static_cast<int>(sizeof(buf) - strm.avail_out);
        if (static_cast<qint64>(out.size()) + produced > maxOutputBytes) {
            // Zip-bomb protection: abort before OOM
            if (ok) *ok = false;
            inflateEnd(&strm);
            return {};
        }
        out.append(buf, produced);
    } while (ret == Z_OK);

    inflateEnd(&strm);
    if (ret != Z_STREAM_END) {
        if (ok) *ok = false;
        return {};
    }
    return out;
}

// ─── EpgManager ──────────────────────────────────────────────────────────────

EpgManager::EpgManager(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{}

void EpgManager::abortPendingReplies()
{
    for (const QPointer<QNetworkReply> &r : m_activeReplies) {
        if (r) {
            r->abort();
            r->deleteLater();
        }
    }
    m_activeReplies.clear();
}

void EpgManager::clear()
{
    ++m_loadGeneration;
    abortPendingReplies();
    m_pendingJobs = 0;
    m_pendingResults.clear();
    m_lastError.clear();
    {
        QWriteLocker locker(&m_lock);
        m_data.clear();
        m_nameToId.clear();
        m_channelIdByLower.clear();
    }
    emit loaded();
}

void EpgManager::finalizePendingJob(int generation, const QString &errorMsg)
{
    if (generation != m_loadGeneration)
        return;

    if (!errorMsg.isEmpty())
        m_lastError = errorMsg;

    if (--m_pendingJobs > 0)
        return;

    if (m_pendingResults.isEmpty()) {
        if (!m_lastError.isEmpty())
            emit loadError(m_lastError);
        else
            emit loaded();
        return;
    }

    // Merge all successful results even if one of several URLs failed
    auto *mergeWatcher = new QFutureWatcher<EpgState>(this);
    QList<ParseResult> resultsToMerge = std::move(m_pendingResults);
    m_pendingResults.clear();
    const QString partialErr = m_lastError;

    connect(mergeWatcher, &QFutureWatcher<EpgState>::finished, this,
            [this, mergeWatcher, generation, partialErr]() {
        if (generation == m_loadGeneration) {
            EpgState finalState = mergeWatcher->result();
            {
                QWriteLocker locker(&m_lock);
                m_data             = std::move(finalState.data);
                m_nameToId         = std::move(finalState.nameToId);
                m_channelIdByLower = std::move(finalState.channelIdByLower);
            }
#ifdef DEV_MODE
            DEV_STAT("epg_channels", m_data.size());
            {
                int total = 0;
                for (const auto &v : m_data) total += v.size();
                DEV_STAT("epg_programs", total);
            }
#endif
            if (!partialErr.isEmpty())
                emit loadError(partialErr);
            emit loaded();
        }
        mergeWatcher->deleteLater();
    });

    mergeWatcher->setFuture(QtConcurrent::run([resultsToMerge = std::move(resultsToMerge)]() {
        EpgState state;
        for (const auto &res : resultsToMerge) {
            for (auto it = res.data.constBegin(); it != res.data.constEnd(); ++it) {
                state.data[it.key()].append(it.value());
            }
            for (auto it = res.nameToId.constBegin(); it != res.nameToId.constEnd(); ++it) {
                state.nameToId.insert(it.key(), it.value());
            }
        }

        for (auto it = state.data.begin(); it != state.data.end(); ++it) {
            auto &programs = it.value();
            std::sort(programs.begin(), programs.end(), [](const EpgProgram &a, const EpgProgram &b) {
                return a.startTs < b.startTs;
            });
            state.channelIdByLower.insert(it.key().toLower(), it.key());
        }

        return state;
    }));
}

void EpgManager::load(const QString &urlsStr)
{
    if (urlsStr.trimmed().isEmpty()) return;

    const int generation = ++m_loadGeneration;
    abortPendingReplies();

    const QStringList urls = urlsStr.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (urls.isEmpty()) return;

    // Keep existing m_data visible until the new EPG finishes merging
    m_pendingResults.clear();
    m_lastError.clear();
    m_pendingJobs = urls.size();

    const QString ua = QStringLiteral("Vibestreamer/%1").arg(
        QCoreApplication::applicationVersion().isEmpty()
            ? QStringLiteral("1.3.5")
            : QCoreApplication::applicationVersion());

    for (const QString &u : urls) {
        const QString url = u.trimmed();
        if (url.isEmpty()) {
            finalizePendingJob(generation);
            continue;
        }

        if (!Security::isSafeHttpUrl(url)) {
            finalizePendingJob(generation, QStringLiteral("Rejected EPG URL with disallowed scheme"));
            continue;
        }

        QNetworkRequest req{QUrl(url)};
        req.setRawHeader("User-Agent", ua.toUtf8());
        req.setRawHeader("Accept-Encoding", "gzip, deflate");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(60000);

        QNetworkReply *reply = m_nam->get(req);
        m_activeReplies.append(reply);

        connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
            m_activeReplies.removeAll(reply);
            if (generation != m_loadGeneration) {
                reply->deleteLater();
                return;
            }

            if (reply->error() != QNetworkReply::NoError) {
                const QString err = reply->errorString();
                reply->deleteLater();
                finalizePendingJob(generation, err);
                return;
            }

            constexpr qint64 kMaxEpgBytes = 200LL * 1024 * 1024; // 200 MB compressed cap
            QByteArray raw = reply->read(kMaxEpgBytes + 1);
            reply->deleteLater();
            if (raw.size() > kMaxEpgBytes) {
                finalizePendingJob(generation, QStringLiteral("EPG download exceeded 200 MB limit"));
                return;
            }

            const qint64 pruneBefore = QDateTime::currentSecsSinceEpoch() - 3600;
            auto *watcher = new QFutureWatcher<std::pair<bool, ParseResult>>(this);
            connect(watcher, &QFutureWatcher<std::pair<bool, ParseResult>>::finished, this,
                    [this, watcher, generation]() {
                const auto outcome = watcher->result();
                watcher->deleteLater();
                if (generation != m_loadGeneration)
                    return;

                if (!outcome.first) {
                    finalizePendingJob(generation, QStringLiteral("EPG decompression failed or exceeded safety limit"));
                    return;
                }

                m_pendingResults.append(outcome.second);
                finalizePendingJob(generation);
            });

            watcher->setFuture(QtConcurrent::run([raw, pruneBefore]() -> std::pair<bool, ParseResult> {
                bool ok = true;
                QByteArray xml = gzipDecompress(raw, 512LL * 1024 * 1024, &ok);
                if (!ok)
                    return {false, {}};
                return {true, parseXmltv(xml, pruneBefore)};
            }));
        });
    }
}

// Parse an XMLTV timestamp: "20240101120000 +0300", "20240101120000 +03:00", or "20240101120000 Z"
qint64 EpgManager::parseXmltvTime(const QString &s)
{
    QString clean = s.trimmed();
    if (clean.length() < 14) return 0;
    const QString dt = clean.left(14);

    QDateTime parsed = QDateTime::fromString(dt, QStringLiteral("yyyyMMddHHmmss"));
    if (!parsed.isValid()) return 0;
    parsed.setTimeZone(QTimeZone::utc());

    const QString remainder = clean.mid(14).trimmed();
    if (!remainder.isEmpty()
        && remainder != QLatin1String("+0000")
        && remainder != QLatin1String("+00:00")
        && remainder.compare(QLatin1String("Z"), Qt::CaseInsensitive) != 0
        && remainder.compare(QLatin1String("UTC"), Qt::CaseInsensitive) != 0) {
        if (remainder[0] == QLatin1Char('+') || remainder[0] == QLatin1Char('-')) {
            const int sign = (remainder[0] == QLatin1Char('-')) ? -1 : 1;
            QString digits = remainder.mid(1);
            digits.remove(QLatin1Char(':'));
            const int hh = digits.mid(0, 2).toInt();
            const int mm = digits.mid(2, 2).toInt();
            parsed = parsed.addSecs(-sign * (hh * 3600 + mm * 60));
        }
    }

    return parsed.toSecsSinceEpoch();
}

EpgManager::ParseResult EpgManager::parseXmltv(const QByteArray &data, qint64 pruneBeforeTs)
{
    ParseResult result;

    QXmlStreamReader xml(data);
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;

        if (xml.name() == QLatin1String("channel")) {
            const QString chId = xml.attributes().value(QStringLiteral("id")).toString();
            while (!xml.atEnd()) {
                xml.readNext();
                if (xml.isEndElement() && xml.name() == QLatin1String("channel"))
                    break;
                if (xml.isStartElement() && xml.name() == QLatin1String("display-name")) {
                    const QString name = xml.readElementText().trimmed();
                    if (!name.isEmpty() && !chId.isEmpty()) {
                        const QString lower = name.toLower();
                        result.nameToId.insert(lower, chId);
                        QString simplified = lower;
                        simplified.remove(QLatin1Char(' ')).remove(QLatin1Char('.'));
                        result.nameToId.insert(simplified, chId);
                    }
                }
            }
        } else if (xml.name() == QLatin1String("programme")) {
            EpgProgram prog;
            prog.channelId = xml.attributes().value(QStringLiteral("channel")).toString();
            prog.startTs   = parseXmltvTime(
                xml.attributes().value(QStringLiteral("start")).toString());
            prog.stopTs    = parseXmltvTime(
                xml.attributes().value(QStringLiteral("stop")).toString());

            // Skip already-expired programmes early to keep memory bounded
            if (pruneBeforeTs > 0 && prog.stopTs > 0 && prog.stopTs < pruneBeforeTs) {
                xml.skipCurrentElement();
                continue;
            }

            while (!xml.atEnd()) {
                xml.readNext();
                if (xml.isEndElement() && xml.name() == QLatin1String("programme"))
                    break;
                if (!xml.isStartElement()) continue;

                if (xml.name() == QLatin1String("title"))
                    prog.title = xml.readElementText();
                else if (xml.name() == QLatin1String("desc"))
                    prog.description = xml.readElementText();
                else if (xml.name() == QLatin1String("category"))
                    prog.category = xml.readElementText();
            }

            if (!prog.channelId.isEmpty())
                result.data[prog.channelId].append(std::move(prog));
        }
    }

    return result;
}

QString EpgManager::resolveChannelId(const QString &epgChannelId) const
{
    if (epgChannelId.isEmpty()) return {};

    QReadLocker locker(&m_lock);

    if (m_data.contains(epgChannelId))
        return epgChannelId;

    const QString lower = epgChannelId.toLower();
    if (m_channelIdByLower.contains(lower))
        return m_channelIdByLower.value(lower);

    if (m_nameToId.contains(lower))
        return m_nameToId.value(lower);

    const QString simplified = lower.simplified().remove(QLatin1Char(' ')).remove(QLatin1Char('.'));
    if (m_nameToId.contains(simplified))
        return m_nameToId.value(simplified);

    return epgChannelId;
}

EpgProgram EpgManager::currentProgram(const QString &channelId) const
{
    if (channelId.isEmpty())
        return {};

    const qint64 now = QDateTime::currentSecsSinceEpoch();

    QReadLocker locker(&m_lock);
    const QString resolved = resolveChannelId(channelId);
    const auto mapIt = m_data.constFind(resolved);
    if (mapIt == m_data.constEnd() || mapIt->isEmpty())
        return {};

    const QList<EpgProgram> &list = *mapIt;
    auto it = std::upper_bound(list.begin(), list.end(), now, [](qint64 value, const EpgProgram &program) {
        return value < program.startTs;
    });

    if (it != list.begin()) {
        const EpgProgram &candidate = *std::prev(it);
        if (candidate.startTs <= now && now < candidate.stopTs)
            return candidate;
    }

    if (it != list.end() && it->startTs <= now && now < it->stopTs)
        return *it;

    return {};
}

EpgProgram EpgManager::nextProgram(const QString &channelId) const
{
    if (channelId.isEmpty())
        return {};

    const qint64 now = QDateTime::currentSecsSinceEpoch();

    QReadLocker locker(&m_lock);
    const QString resolved = resolveChannelId(channelId);
    const auto mapIt = m_data.constFind(resolved);
    if (mapIt == m_data.constEnd() || mapIt->isEmpty())
        return {};

    const QList<EpgProgram> &list = *mapIt;
    auto it = std::upper_bound(list.begin(), list.end(), now, [](qint64 value, const EpgProgram &program) {
        return value < program.startTs;
    });

    return it == list.end() ? EpgProgram{} : *it;
}

QList<EpgProgram> EpgManager::programs(const QString &channelId) const
{
    if (channelId.isEmpty())
        return {};
    QReadLocker locker(&m_lock);
    return m_data.value(resolveChannelId(channelId));
}
