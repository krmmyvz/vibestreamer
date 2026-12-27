#include "mainwindow.h"
#include "channellistmodel.h"
#include "devstats.h"
#include "localization.h"
#include "m3uparser.h"
#include "mpvwidget.h"
#include "multiviewwidget.h"
#include "security.h"
#include "seriesdialog.h"
#include "settingsdialog.h"
#include "sorting.h"
#include "sourcedialog.h"
#include "xtreamclient.h"

#include <QBrush>
#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListView>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressBar>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QStatusBar>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QtConcurrent>

#include <utility>

// ─── M3U disk cache helpers ──────────────────────────────────────────────────

static QString m3uCachePath(const QString &sourceId)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                        + QStringLiteral("/m3u");
    QDir().mkpath(dir);
    QString safe = sourceId;
    safe.replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9_-]")), QStringLiteral("_"));
    return dir + QLatin1Char('/') + safe + QStringLiteral(".json");
}

static void removeM3UDiskCache(const QString &sourceId)
{
    QFile::remove(m3uCachePath(sourceId));
}

static QJsonObject channelToJson(const Channel &ch)
{
    QJsonObject o;
    o[u"id"]            = ch.id;
    o[u"name"]          = ch.name;
    o[u"stream_url"]    = ch.streamUrl;
    o[u"stream_type"]   = static_cast<int>(ch.streamType);
    o[u"source_id"]     = ch.sourceId;
    o[u"category_id"]   = ch.categoryId;
    o[u"category_name"] = ch.categoryName;
    o[u"logo_url"]      = ch.logoUrl;
    o[u"epg_id"]        = ch.epgChannelId;
    o[u"num"]           = ch.num;
    o[u"rating"]        = ch.rating;
    o[u"year"]          = ch.year;
    o[u"plot"]          = ch.plot;
    o[u"genre"]         = ch.genre;
    o[u"duration"]      = ch.duration;
    o[u"director"]      = ch.director;
    o[u"cast"]          = ch.cast;
    o[u"backdrop_url"]  = ch.backdropUrl;
    o[u"http_ua"]       = ch.httpUserAgent;
    o[u"http_ref"]      = ch.httpReferrer;
    return o;
}

static Channel channelFromJson(const QJsonObject &o)
{
    Channel ch;
    ch.id            = o[u"id"].toString();
    ch.name          = o[u"name"].toString();
    ch.streamUrl     = o[u"stream_url"].toString();
    ch.streamType    = static_cast<StreamType>(o[u"stream_type"].toInt());
    ch.sourceId      = o[u"source_id"].toString();
    ch.categoryId    = o[u"category_id"].toString();
    ch.categoryName  = o[u"category_name"].toString();
    ch.logoUrl       = o[u"logo_url"].toString();
    ch.epgChannelId  = o[u"epg_id"].toString();
    ch.num           = o[u"num"].toInt();
    ch.rating        = o[u"rating"].toString();
    ch.year          = o[u"year"].toString();
    ch.plot          = o[u"plot"].toString();
    ch.genre         = o[u"genre"].toString();
    ch.duration      = o[u"duration"].toString();
    ch.director      = o[u"director"].toString();
    ch.cast          = o[u"cast"].toString();
    ch.backdropUrl   = o[u"backdrop_url"].toString();
    ch.httpUserAgent = o[u"http_ua"].toString();
    ch.httpReferrer  = o[u"http_ref"].toString();
    return ch;
}

// Returns true and populates channels/epgUrl if a valid cache exists.
// When ttlHours == 0 ("Manual"), the disk cache stays valid until the user
// explicitly triggers Refresh Playlist.
static bool loadM3UDiskCache(const QString &sourceId, int ttlHours,
                             QList<Channel> &channels, QString &epgUrl)
{
    const QString path = m3uCachePath(sourceId);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return false;

    const QJsonObject root = doc.object();
    const qint64 savedAt = root[u"saved_at"].toInteger();
    if (ttlHours > 0 && (QDateTime::currentSecsSinceEpoch() - savedAt > static_cast<qint64>(ttlHours) * 3600))
        return false; // expired

    epgUrl = root[u"epg_url"].toString();
    const QJsonArray arr = root[u"channels"].toArray();
    channels.reserve(arr.size());
    for (const QJsonValue &v : arr)
        channels.append(channelFromJson(v.toObject()));

    return !channels.isEmpty();
}

static void saveM3UDiskCache(const QString &sourceId, const QList<Channel> &channels,
                             const QString &epgUrl)
{
    QJsonArray arr;
    for (const Channel &ch : channels)
        arr.append(channelToJson(ch));

    QJsonObject root;
    root[u"saved_at"] = QDateTime::currentSecsSinceEpoch();
    root[u"epg_url"]  = epgUrl;
    root[u"channels"] = arr;

    QSaveFile f(m3uCachePath(sourceId));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

// ─── Sorting helpers (Issue #2) ──────────────────────────────────────────────

static SortOrder nextSortOrder(SortOrder cur)
{
    switch (cur) {
    case SortOrder::Provider: return SortOrder::NameAsc;
    case SortOrder::NameAsc:  return SortOrder::NameDesc;
    case SortOrder::NameDesc: return SortOrder::Provider;
    }
    return SortOrder::Provider;
}

void MainWindow::updateSortButtons()
{
    const Source *src = currentSource();
    const SortOrder catOrder  = src ? src->categorySortOrder : SortOrder::Provider;
    const SortOrder chanOrder = src ? src->channelSortOrder  : SortOrder::Provider;

    auto labelFor = [this](SortOrder o) -> QString {
        switch (o) {
        case SortOrder::Provider: return t(QStringLiteral("sort_provider"));
        case SortOrder::NameAsc:  return QStringLiteral("A–Z");
        case SortOrder::NameDesc: return QStringLiteral("Z–A");
        }
        return t(QStringLiteral("sort_provider"));
    };

    if (m_catSortBtn) {
        m_catSortBtn->setText(labelFor(catOrder));
        m_catSortBtn->setToolTip(t(QStringLiteral("sort_categories_tooltip")));
        m_catSortBtn->setEnabled(src != nullptr);
    }
    if (m_chanSortBtn) {
        m_chanSortBtn->setText(labelFor(chanOrder));
        m_chanSortBtn->setToolTip(t(QStringLiteral("sort_channels_tooltip")));
        m_chanSortBtn->setEnabled(src != nullptr);
    }
}

void MainWindow::updateRefreshTooltip()
{
    if (!m_refreshSourceBtn) return;
    const Source *src = currentSource();
    if (!src) {
        m_refreshSourceBtn->setToolTip(t(QStringLiteral("refresh_playlist")));
        m_refreshSourceBtn->setEnabled(false);
        return;
    }
    m_refreshSourceBtn->setEnabled(true);
    const QString tsText = src->lastUpdated > 0
        ? QDateTime::fromSecsSinceEpoch(src->lastUpdated).toLocalTime()
              .toString(QStringLiteral("yyyy-MM-dd HH:mm"))
        : t(QStringLiteral("never_updated"));
    const QString keyStr = m_config.shortcuts.value(QStringLiteral("refresh_playlist"), QStringLiteral("F5"));
    m_refreshSourceBtn->setToolTip(
        QStringLiteral("%1 (%2)\n%3 %4")
            .arg(t(QStringLiteral("refresh_playlist")), keyStr,
                 t(QStringLiteral("last_updated_label")), tsText));
}

void MainWindow::onCycleCategorySort()
{
    Source *src = currentSource();
    if (!src) return;
    src->categorySortOrder = nextSortOrder(src->categorySortOrder);
    m_config.save();
    updateSortButtons();

    // Preserve currently selected category while re-sorting
    const QString selectedCatId = m_categoryList->currentIndex().isValid()
        ? m_categoryList->currentIndex().data(Qt::UserRole).toString()
        : m_config.lastCategoryId;
    m_config.lastCategoryId = selectedCatId;
    populateCategoryModel(m_rawCategories);
}

void MainWindow::onCycleChannelSort()
{
    Source *src = currentSource();
    if (!src) return;
    src->channelSortOrder = nextSortOrder(src->channelSortOrder);
    m_config.save();
    updateSortButtons();

    populateChannelModel(m_rawChannels);
}

// ─── Source Management ───────────────────────────────────────────────────────

void MainWindow::loadSourceList()
{
    m_sourceCombo->blockSignals(true);
    m_sourceCombo->clear();
    for (const Source &s : m_config.sources)
        m_sourceCombo->addItem(s.name, s.id);
    m_sourceCombo->blockSignals(false);

    if (m_config.statePersistence && m_config.lastStreamType >= 0 && m_config.lastStreamType < m_typeTab->count()) {
        m_typeTab->blockSignals(true);
        m_typeTab->setCurrentIndex(m_config.lastStreamType);
        m_streamType = static_cast<StreamType>(m_config.lastStreamType);
        m_typeTab->blockSignals(false);
    }

    int idx = m_config.statePersistence ? m_sourceCombo->findData(m_config.lastSourceId) : -1;
    if (idx < 0 && m_sourceCombo->count() > 0) idx = 0;
    if (idx >= 0) {
        if (m_sourceCombo->currentIndex() == idx)
            onSourceChanged(idx);
        else
            m_sourceCombo->setCurrentIndex(idx);
    } else {
        onSourceChanged(-1);
    }
    updateEmptyState();
    updateSortButtons();
    updateRefreshTooltip();
}

void MainWindow::invalidateCache()
{
    m_categoryCache.clear();
    m_channelCache.clear();
    m_m3uCache.clear();
}

void MainWindow::clearSourceCaches(const QString &sourceId, bool removeDiskCache)
{
    for (auto it = m_categoryCache.begin(); it != m_categoryCache.end(); ) {
        if (it.key().sourceId == sourceId) it = m_categoryCache.erase(it);
        else ++it;
    }
    for (auto it = m_channelCache.begin(); it != m_channelCache.end(); ) {
        if (it.key().sourceId == sourceId) it = m_channelCache.erase(it);
        else ++it;
    }
    m_m3uCache.remove(sourceId);
    m_m3uEpgUrls.remove(sourceId);
    if (removeDiskCache)
        removeM3UDiskCache(sourceId);
}

void MainWindow::finishManualRefresh(bool ok, const QString &err)
{
    if (!m_manualRefreshActive) return;
    m_manualRefreshActive = false;

    if (ok) {
        if (Source *src = currentSource()) {
            src->lastUpdated = QDateTime::currentSecsSinceEpoch();
            m_config.save();
            updateRefreshTooltip();
            const QString msg = t(QStringLiteral("playlist_refreshed")).arg(src->name);
            statusBar()->showMessage(msg, 4000);
            if (m_trayIcon && m_trayIcon->isVisible())
                m_trayIcon->showMessage(t(QStringLiteral("playlist_update")), msg,
                                        QSystemTrayIcon::Information, 3000);
        }
    } else {
        const QString msg = t(QStringLiteral("playlist_refresh_failed")) + err;
        statusBar()->showMessage(msg, 6000);
        if (m_trayIcon && m_trayIcon->isVisible())
            m_trayIcon->showMessage(t(QStringLiteral("playlist_update")), msg,
                                    QSystemTrayIcon::Warning, 4000);
    }
}

void MainWindow::onRefreshSource()
{
    Source *src = currentSource();
    if (!src) return;

    // Abort any in-flight M3U request before starting fresh download
    if (m_m3uNam) {
        m_m3uNam->deleteLater();
        m_m3uNam = nullptr;
    }
    m_loadingChannels = false;
    m_manualRefreshActive = true;

    statusBar()->showMessage(t(QStringLiteral("refreshing_playlist")).arg(src->name));

    // Purge ONLY the active source's RAM & disk caches
    clearSourceCaches(src->id, true);

    // Refresh EPG for this source
    if (!src->epgUrl.isEmpty())
        m_epg->load(src->epgUrl);
    else if (src->sourceType == SourceType::Xtream && m_client)
        m_epg->load(m_client->epgUrl());

    // Reload categories & channels for the active source
    loadCategories(src->id, m_streamType);
}

void MainWindow::onSourceChanged(int index)
{
    if (m_m3uNam) {
        m_m3uNam->deleteLater();
        m_m3uNam = nullptr;
    }

    if (m_catModel)  m_catModel->clear();
    if (m_chanModel) m_chanModel->clear();
    m_rawCategories.clear();
    m_rawChannels.clear();
    m_loadingChannels = false;
    m_manualRefreshActive = false;

    if (index < 0 || index >= m_config.sources.size()) {
        delete m_client; m_client = nullptr;
        m_epg->clear();
        updateSortButtons();
        updateRefreshTooltip();
        updateEmptyState();
        return;
    }

    const Source &src = m_config.sources[index];
    m_config.lastSourceId = src.id;
    updateSortButtons();
    updateRefreshTooltip();

    if (src.sourceType == SourceType::Xtream) {
        delete m_client;
        m_client = new XtreamClient(src, this);

        if (!src.epgUrl.isEmpty())
            m_epg->load(src.epgUrl);
        else if (!src.serverUrl.isEmpty())
            m_epg->load(m_client->epgUrl());
        else
            m_epg->clear();
    } else {
        delete m_client;
        m_client = nullptr;

        if (!src.epgUrl.isEmpty())
            m_epg->load(src.epgUrl);
        else
            m_epg->clear();
    }

    loadCategories(src.id, m_streamType);
}

void MainWindow::onAddSource()
{
    SourceDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        Source src = dlg.source();
        m_config.addSource(src);
        m_config.lastSourceId = src.id;
        loadSourceList();
    }
}

void MainWindow::onEditSource()
{
    const int idx = m_sourceCombo->currentIndex();
    if (idx < 0 || idx >= m_config.sources.size()) return;
    const Source before = m_config.sources[idx];
    SourceDialog dlg(before, this);
    if (dlg.exec() == QDialog::Accepted) {
        const Source updated = dlg.source();
        const bool urlChanged = (before.m3uUrl != updated.m3uUrl)
                             || (before.serverUrl != updated.serverUrl)
                             || (before.username != updated.username)
                             || (before.sourceType != updated.sourceType);
        m_config.updateSource(updated);
        clearSourceCaches(updated.id, urlChanged);
        m_config.lastSourceId = updated.id;
        loadSourceList();
    }
}

void MainWindow::onRemoveSource()
{
    const int idx = m_sourceCombo->currentIndex();
    if (idx < 0 || idx >= m_config.sources.size()) return;
    if (QMessageBox::question(this, t(QStringLiteral("delete_title")),
            t(QStringLiteral("delete_confirm")))
        != QMessageBox::Yes) return;

    const QString removedId = m_config.sources[idx].id;
    clearSourceCaches(removedId, true);

    if (m_currentChannel.sourceId == removedId) {
        if (m_mpv) m_mpv->stop();
        m_currentChannel = Channel{};
        m_playbackActive = false;
        updateSleepInhibit();
        if (m_emptyStatePage && !m_multiViewMode)
            m_playerStack->setCurrentWidget(m_emptyStatePage);
    }

    m_config.removeSource(removedId);
    loadSourceList();
}

void MainWindow::onOpenSettings()
{
    const QString previousLanguage = m_config.language;
    SettingsDialog dlg(m_config, this);
    if (dlg.exec() == QDialog::Accepted) {
        dlg.applyTo(m_config);
        applyTheme();
        setupShortcuts();

        // Apply updated MPV settings immediately to active player(s)
        applyMpvConfigTo(m_mpv);
        if (m_multiViewWidget) {
            for (int i = 0; i < 4; ++i)
                applyMpvConfigTo(m_multiViewWidget->player(i));
        }

        if (previousLanguage != m_config.language) {
            I18n::instance().setLanguage(m_config.language);
            retranslateUi();
            // Re-sort using new locale collation if currently sorted alphabetically
            populateCategoryModel(m_rawCategories);
            populateChannelModel(m_rawChannels);
            statusBar()->showMessage(t(QStringLiteral("language_updated")), 2500);
        }
        if (m_trayIcon) {
            m_trayIcon->setVisible(m_config.minimizeToTray);
        }
    }
}

// ─── Categories & Channels ───────────────────────────────────────────────────

void MainWindow::onStreamTypeChanged(int tab)
{
    m_streamType = static_cast<StreamType>(tab);
    m_config.lastStreamType = tab;
    const Source *src = currentSource();
    if (!src) return;
    loadCategories(src->id, m_streamType);
}

void MainWindow::populateCategoryModel(const QList<Category> &rawCats)
{
    m_rawCategories = rawCats;

    QList<Category> displayCats = rawCats;
    const Source *src = currentSource();
    if (src && src->categorySortOrder != SortOrder::Provider) {
        Sorting::sortCategories(displayCats, src->categorySortOrder, m_config.language);
    }

    m_catModel->clear();
    QList<QStandardItem*> items;
    auto *favItem = new QStandardItem(t(QStringLiteral("favorites")));
    favItem->setData(QStringLiteral("__FAVORITES__"), Qt::UserRole);
    favItem->setForeground(QBrush(QColor(m_theme.warning)));
    items.append(favItem);

    auto *allItem = new QStandardItem(t(QStringLiteral("all")));
    allItem->setData(QString{}, Qt::UserRole);
    items.append(allItem);

    for (const Category &c : displayCats) {
        auto *item = new QStandardItem(c.name);
        item->setData(c.id, Qt::UserRole);
        item->setToolTip(c.name);
        items.append(item);
    }
    m_catModel->appendColumn(items);

    if (m_catModel->rowCount() > 1) {
        int restoreIdx = 1; // default to "All"
        if (m_config.statePersistence && !m_config.lastCategoryId.isEmpty()) {
            for (int r = 0; r < m_catModel->rowCount(); ++r) {
                if (m_catModel->item(r)->data(Qt::UserRole).toString() == m_config.lastCategoryId) {
                    restoreIdx = r;
                    break;
                }
            }
        }
        m_categoryList->setCurrentIndex(m_catModel->index(restoreIdx, 0));
        loadChannels(m_catModel->item(restoreIdx)->data(Qt::UserRole).toString());
    }
}

void MainWindow::populateChannelModel(QList<Channel> channels)
{
    m_rawChannels = std::move(channels);

    QList<Channel> displayList = m_rawChannels;
    for (Channel &ch : displayList)
        ch.isFavorite = m_config.isFavorite(ch.streamUrl);

    const Source *src = currentSource();
    if (src && src->channelSortOrder != SortOrder::Provider) {
        Sorting::sortChannels(displayList, src->channelSortOrder, m_config.language);
    }

    m_chanModel->setChannels(std::move(displayList));
    applySearchFilter();
}

void MainWindow::loadCategories(const QString &sourceId, StreamType type)
{
    if (m_catModel)  m_catModel->clear();
    if (m_chanModel) m_chanModel->clear();
    m_rawCategories.clear();
    m_rawChannels.clear();

    const Source *src = m_config.getSource(sourceId);
    if (!src) return;

    if (src->sourceType == SourceType::M3U) {
        if (m_m3uCache.contains(src->id)) {
            // Preserve provider order of categories as they appear in the M3U playlist
            QSet<QString> seen;
            QList<Category> catList;
            const auto &channels = m_m3uCache.value(src->id);
            for (const Channel &ch : channels) {
                if (ch.streamType == type && !ch.categoryName.isEmpty() && !seen.contains(ch.categoryName)) {
                    seen.insert(ch.categoryName);
                    Category cat;
                    cat.id         = ch.categoryName;
                    cat.name       = ch.categoryName;
                    cat.streamType = type;
                    cat.sourceId   = src->id;
                    catList.append(std::move(cat));
                }
            }
            populateCategoryModel(catList);
        } else {
            // Not loaded yet — populate Favorites/All and trigger M3U load
            populateCategoryModel({});
        }
        return;
    }

    if (!m_client) return;

    const CacheKey key{sourceId, type, {}};
    if (m_categoryCache.contains(key)) {
        populateCategoryModel(m_categoryCache.value(key));
        return;
    }

    statusBar()->showMessage(t(QStringLiteral("loading_categories")));
    m_loadingProgress->setVisible(true);
    m_loadingProgress->setRange(0, 0);

    auto onDone = [this, key, sourceId](QList<Category> cats, QString err) {
        if (!currentSource() || currentSource()->id != sourceId)
            return;
        statusBar()->clearMessage();
        m_loadingProgress->setVisible(false);
        if (!err.isEmpty()) {
            statusBar()->showMessage(t(QStringLiteral("category_load_error")) + err, 6000);
            finishManualRefresh(false, err);
            return;
        }
        if (m_categoryCache.size() >= 50) m_categoryCache.clear();
        m_categoryCache.insert(key, cats);
        DEV_STAT("category_cache_keys", m_categoryCache.size());
        populateCategoryModel(cats);
    };

    switch (type) {
    case StreamType::Live:   m_client->getLiveCategories(onDone);   break;
    case StreamType::VOD:    m_client->getVodCategories(onDone);    break;
    case StreamType::Series: m_client->getSeriesCategories(onDone); break;
    }
}

void MainWindow::onCategorySelected(const QModelIndex &item)
{
    if (!item.isValid()) return;
    const QString catId = item.data(Qt::UserRole).toString();
    m_config.lastCategoryId = catId;
    loadChannels(catId);
}

void MainWindow::loadChannels(const QString &categoryId)
{
    if (m_chanModel) m_chanModel->clear();
    m_rawChannels.clear();

    const Source *srcPtr = currentSource();
    if (!srcPtr) return;
    const Source src = *srcPtr;

    auto finalize = [this](QList<Channel> channels) {
        populateChannelModel(std::move(channels));
        m_loadingChannels = false;
        m_loadingProgress->setVisible(false);
        statusBar()->clearMessage();
        finishManualRefresh(true);

        // Resume last channel on first load after startup
        if (m_config.statePersistence && m_resumePending && !m_config.lastChannelId.isEmpty()) {
            m_resumePending = false;
            const QString resumeId       = m_config.lastChannelId;
            const QString resumeSourceId = m_config.lastChannelSourceId;
            QTimer::singleShot(500, this, [this, resumeId, resumeSourceId]() {
                const int row = m_chanModel->findByIdAndSource(resumeId, resumeSourceId);
                if (row < 0) return;
                const Channel *ch = m_chanModel->channelAt(row);
                if (!ch || ch->streamType == StreamType::Series) return;

                const QModelIndex proxyIdx = m_proxyModel->mapFromSource(m_chanModel->index(row, 0));
                if (proxyIdx.isValid())
                    m_channelList->setCurrentIndex(proxyIdx);

                m_currentChannel = *ch;
                updateFavoriteButton(m_currentChannel);
                if (m_currentChannel.streamType == StreamType::Live)
                    updateEpgPanel(m_currentChannel);
                else
                    updateInfoPanel(m_currentChannel);
                playChannel(m_currentChannel);
            });
        }
    };

    // ── M3U source ──────────────────────────────────────────────────
    if (src.sourceType == SourceType::M3U) {
        if (m_m3uCache.contains(src.id)) {
            QList<Channel> filtered;
            const auto &all = m_m3uCache.value(src.id);
            for (const Channel &ch : all) {
                if (ch.streamType != m_streamType) continue;
                if (categoryId == QLatin1String("__FAVORITES__")) {
                    if (m_config.isFavorite(ch.streamUrl))
                        filtered.append(ch);
                } else if (categoryId.isEmpty() || ch.categoryName == categoryId) {
                    filtered.append(ch);
                }
            }
            finalize(std::move(filtered));
            return;
        }

        if (m_loadingChannels) return;
        m_loadingChannels = true;
        const int generation = ++m_m3uParseGeneration;

        // Check disk cache first (unless manual refresh already deleted it)
        {
            QList<Channel> cached;
            QString cachedEpgUrl;
            if (loadM3UDiskCache(src.id, src.autoUpdateIntervalHours, cached, cachedEpgUrl)) {
                m_m3uCache.insert(src.id, cached);
                if (!cachedEpgUrl.isEmpty())
                    m_m3uEpgUrls.insert(src.id, cachedEpgUrl);
                m_loadingChannels = false;
                if (!cachedEpgUrl.isEmpty() && src.epgUrl.isEmpty())
                    m_epg->load(cachedEpgUrl);
                loadCategories(src.id, m_streamType);
                return;
            }
        }

        statusBar()->showMessage(t(QStringLiteral("loading_m3u")));
        m_loadingProgress->setVisible(true);
        m_loadingProgress->setRange(0, 0);

        auto handleParsedM3U = [this, src, generation](M3UParser::Result result) {
            if (generation != m_m3uParseGeneration) {
                m_loadingChannels = false;
                return;
            }
            const bool isSameSource = (currentSource() && currentSource()->id == src.id);
            QList<Channel> all = std::move(result.channels);
            if (all.isEmpty()) {
                m_loadingChannels = false;
                if (isSameSource) {
                    m_loadingProgress->setVisible(false);
                    statusBar()->showMessage(t(QStringLiteral("m3u_empty")), 4000);
                    finishManualRefresh(false, t(QStringLiteral("m3u_empty")));
                }
                return;
            }

            m_m3uCache.insert(src.id, all);
            if (!result.epgUrl.isEmpty())
                m_m3uEpgUrls.insert(src.id, result.epgUrl);

            // Persist to disk cache and record lastUpdated timestamp
            saveM3UDiskCache(src.id, all, result.epgUrl);
            if (Source *liveSrc = m_config.getSource(src.id)) {
                liveSrc->lastUpdated = QDateTime::currentSecsSinceEpoch();
                m_config.save();
                if (isSameSource)
                    updateRefreshTooltip();
            }

            if (src.epgUrl.isEmpty() && !result.epgUrl.isEmpty())
                m_epg->load(result.epgUrl);

            m_loadingChannels = false;
            if (isSameSource) {
                m_loadingProgress->setVisible(false);
                loadCategories(src.id, m_streamType);
            }
        };

        // Support local M3U files (file:// URLs or filesystem paths)
        QString localPath;
        if (Security::isLocalM3UPath(src.m3uUrl, &localPath)) {
            auto *watcher = new QFutureWatcher<std::pair<QString, M3UParser::Result>>(this);
            connect(watcher, &QFutureWatcher<std::pair<QString, M3UParser::Result>>::finished,
                    this, [this, watcher, src, generation, handleParsedM3U]() {
                auto outcome = watcher->result();
                watcher->deleteLater();
                if (generation != m_m3uParseGeneration) {
                    m_loadingChannels = false;
                    return;
                }
                if (!outcome.first.isEmpty()) {
                    m_loadingChannels = false;
                    m_loadingProgress->setVisible(false);
                    statusBar()->showMessage(t(QStringLiteral("m3u_load_error")) + outcome.first, 6000);
                    finishManualRefresh(false, outcome.first);
                    return;
                }
                handleParsedM3U(std::move(outcome.second));
            });

            watcher->setFuture(QtConcurrent::run([localPath, srcId = src.id]() -> std::pair<QString, M3UParser::Result> {
                QFile f(localPath);
                if (!f.open(QIODevice::ReadOnly))
                    return {QStringLiteral("Cannot open file: ") + localPath, {}};
                constexpr qint64 kMaxM3UBytes = 100LL * 1024 * 1024;
                if (f.size() > kMaxM3UBytes)
                    return {QStringLiteral("File exceeds 100 MB limit"), {}};
                const QByteArray raw = f.read(kMaxM3UBytes + 1);
                if (raw.size() > kMaxM3UBytes)
                    return {QStringLiteral("File exceeds 100 MB limit"), {}};
                return {{}, M3UParser::parse(QString::fromUtf8(raw), srcId)};
            }));
            return;
        }

        // Remote HTTP(S) M3U download
        if (!Security::isSafeHttpUrl(src.m3uUrl)) {
            m_loadingChannels = false;
            m_loadingProgress->setVisible(false);
            const QString err = QStringLiteral("Invalid URL scheme");
            statusBar()->showMessage(t(QStringLiteral("m3u_load_error")) + err, 6000);
            finishManualRefresh(false, err);
            return;
        }

        const QString ua = QStringLiteral("Vibestreamer/%1").arg(
            QCoreApplication::applicationVersion().isEmpty()
                ? QStringLiteral("1.3.5")
                : QCoreApplication::applicationVersion());

        m_m3uNam = new QNetworkAccessManager(this);
        QNetworkRequest req{QUrl(src.m3uUrl)};
        req.setRawHeader("User-Agent", ua.toUtf8());
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(60000);
        QNetworkReply *reply = m_m3uNam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, src, generation, handleParsedM3U]() {
            if (!m_m3uNam || generation != m_m3uParseGeneration) {
                reply->deleteLater();
                return;
            }
            m_m3uNam->deleteLater();
            m_m3uNam = nullptr;

            if (reply->error() != QNetworkReply::NoError) {
                const QString err = reply->errorString();
                reply->deleteLater();
                m_loadingChannels = false;
                if (currentSource() && currentSource()->id == src.id) {
                    m_loadingProgress->setVisible(false);
                    statusBar()->showMessage(t(QStringLiteral("m3u_load_error")) + err, 5000);
                    finishManualRefresh(false, err);
                }
                return;
            }

            constexpr qint64 kMaxM3UBytes = 100LL * 1024 * 1024;
            const QByteArray raw = reply->read(kMaxM3UBytes + 1);
            reply->deleteLater();

            if (raw.size() > kMaxM3UBytes) {
                m_loadingChannels = false;
                m_loadingProgress->setVisible(false);
                const QString err = QStringLiteral("Response too large (>100 MB)");
                statusBar()->showMessage(t(QStringLiteral("m3u_load_error")) + err, 6000);
                finishManualRefresh(false, err);
                return;
            }

            auto *watcher = new QFutureWatcher<M3UParser::Result>(this);
            connect(watcher, &QFutureWatcher<M3UParser::Result>::finished, this,
                    [watcher, handleParsedM3U]() {
                M3UParser::Result result = watcher->result();
                watcher->deleteLater();
                handleParsedM3U(std::move(result));
            });

            watcher->setFuture(QtConcurrent::run([raw, srcId = src.id]() {
                return M3UParser::parse(QString::fromUtf8(raw), srcId);
            }));
        });
        return;
    }

    // ── Xtream source ───────────────────────────────────────────────
    if (!m_client) return;

    const CacheKey key{src.id, m_streamType, categoryId};
    if (m_channelCache.contains(key)) {
        finalize(m_channelCache.value(key));
        return;
    }

    if (m_loadingChannels) return;

    // Xtream Favorites: load all channels (or use cache) then filter
    if (categoryId == QLatin1String("__FAVORITES__")) {
        const CacheKey allKey{src.id, m_streamType, {}};
        if (m_channelCache.contains(allKey)) {
            QList<Channel> favs;
            for (const Channel &ch : m_channelCache.value(allKey))
                if (m_config.isFavorite(ch.streamUrl))
                    favs.append(ch);
            finalize(std::move(favs));
            return;
        }
        m_loadingChannels = true;
        m_loadingProgress->setVisible(true);
        m_loadingProgress->setRange(0, 0);
        statusBar()->showMessage(t(QStringLiteral("loading_favorites")));
        auto onAllDone = [this, finalize, allKey, srcId = src.id](QList<Channel> channels, QString err) {
            if (!currentSource() || currentSource()->id != srcId) return;
            m_loadingChannels = false;
            m_loadingProgress->setVisible(false);
            statusBar()->clearMessage();
            if (!err.isEmpty()) {
                statusBar()->showMessage(t(QStringLiteral("channel_load_error")) + err, 6000);
                finishManualRefresh(false, err);
                return;
            }
            if (m_channelCache.size() >= 50) m_channelCache.clear();
            m_channelCache.insert(allKey, channels);
            DEV_STAT("channel_cache_keys", m_channelCache.size());
            if (Source *liveSrc = m_config.getSource(srcId)) {
                liveSrc->lastUpdated = QDateTime::currentSecsSinceEpoch();
                m_config.save();
                updateRefreshTooltip();
            }
            QList<Channel> favs;
            for (const Channel &ch : channels)
                if (m_config.isFavorite(ch.streamUrl))
                    favs.append(ch);
            finalize(std::move(favs));
        };
        switch (m_streamType) {
        case StreamType::Live:   m_client->getLiveStreams({}, onAllDone); break;
        case StreamType::VOD:    m_client->getVodStreams({}, onAllDone);  break;
        case StreamType::Series: m_client->getSeries({}, onAllDone);      break;
        }
        return;
    }

    m_loadingChannels = true;
    m_loadingProgress->setVisible(true);
    m_loadingProgress->setRange(0, 0);
    statusBar()->showMessage(t(QStringLiteral("loading_channels")));

    auto onDone = [this, finalize, key, srcId = src.id](QList<Channel> channels, QString err) {
        if (!currentSource() || currentSource()->id != srcId) return;
        m_loadingChannels = false;
        m_loadingProgress->setVisible(false);
        statusBar()->clearMessage();
        if (!err.isEmpty()) {
            statusBar()->showMessage(t(QStringLiteral("channel_load_error")) + err, 6000);
            finishManualRefresh(false, err);
            return;
        }
        if (m_channelCache.size() >= 50) m_channelCache.clear();
        m_channelCache.insert(key, channels);
        DEV_STAT("channel_cache_keys", m_channelCache.size());
        if (Source *liveSrc = m_config.getSource(srcId)) {
            liveSrc->lastUpdated = QDateTime::currentSecsSinceEpoch();
            m_config.save();
            updateRefreshTooltip();
        }
        finalize(std::move(channels));
    };

    switch (m_streamType) {
    case StreamType::Live:   m_client->getLiveStreams(categoryId, onDone); break;
    case StreamType::VOD:    m_client->getVodStreams(categoryId, onDone);  break;
    case StreamType::Series: m_client->getSeries(categoryId, onDone);      break;
    }
}

void MainWindow::onChannelSelected(const QModelIndex &proxyIdx)
{
    if (!proxyIdx.isValid()) return;
    const QModelIndex srcIdx = m_proxyModel->mapToSource(proxyIdx);
    const Channel *ch = m_chanModel->channelAt(srcIdx.row());
    if (!ch) return;

    m_currentChannel = *ch;
    updateFavoriteButton(m_currentChannel);
    if (m_currentChannel.streamType == StreamType::Live)
        updateEpgPanel(m_currentChannel);
    else
        updateInfoPanel(m_currentChannel);
}

void MainWindow::onChannelDoubleClicked(const QModelIndex &proxyIdx)
{
    onChannelSelected(proxyIdx);
    if (m_currentChannel.streamUrl.isEmpty()) return;

    // Xtream Series items require fetching seasons & episodes first
    const Source *src = currentSource();
    if (src && src->sourceType == SourceType::Xtream
        && m_currentChannel.streamType == StreamType::Series
        && m_client) {
        openSeriesPicker(m_currentChannel);
        return;
    }

    playChannel(m_currentChannel);
}

void MainWindow::openSeriesPicker(const Channel &seriesCh)
{
    if (!m_client) return;
    statusBar()->showMessage(t(QStringLiteral("series_loading")));
    m_loadingProgress->setVisible(true);
    m_loadingProgress->setRange(0, 0);

    m_client->getSeriesInfo(seriesCh.id, [this, seriesCh](SeriesInfo info, QString err) {
        m_loadingProgress->setVisible(false);
        statusBar()->clearMessage();
        if (!err.isEmpty()) {
            statusBar()->showMessage(t(QStringLiteral("channel_load_error")) + err, 6000);
            return;
        }
        if (info.seasons.isEmpty()) {
            QMessageBox::information(this, seriesCh.name, t(QStringLiteral("series_no_episodes")));
            return;
        }
        if (info.name.isEmpty())   info.name   = seriesCh.name;
        if (info.plot.isEmpty())   info.plot   = seriesCh.plot;
        if (info.genre.isEmpty())  info.genre  = seriesCh.genre;
        if (info.rating.isEmpty()) info.rating = seriesCh.rating;
        if (info.year.isEmpty())   info.year   = seriesCh.year;

        SeriesDialog dlg(info, this);
        if (dlg.exec() == QDialog::Accepted && dlg.hasSelection()) {
            const SeriesEpisode ep = dlg.selectedEpisode();
            Channel epCh = seriesCh;
            epCh.id        = ep.id;
            epCh.streamUrl = ep.streamUrl;
            epCh.name      = QStringLiteral("%1 — S%2E%3 %4")
                .arg(seriesCh.name)
                .arg(ep.season, 2, 10, QLatin1Char('0'))
                .arg(ep.episodeNum, 2, 10, QLatin1Char('0'))
                .arg(ep.title);
            if (!ep.plot.isEmpty()) epCh.plot = ep.plot;
            m_currentChannel = epCh;
            updateInfoPanel(epCh);
            playChannel(epCh);
        }
    });
}

void MainWindow::playChannel(const Channel &ch)
{
    if (ch.streamUrl.isEmpty()) return;

    MpvWidget *mpv = activeMpv();
    if (!mpv) return;

    // Switch away from welcome/empty page when playback starts
    if (!m_multiViewMode && m_playerStack && m_mpv)
        m_playerStack->setCurrentWidget(m_mpv);

    // Stop any active recording before switching channels
    if (m_isRecording)
        onRecordStop();

    m_config.lastChannelId       = ch.id;
    m_config.lastChannelSourceId = ch.sourceId;

    applyMpvConfigTo(mpv);
    mpv->play(ch.streamUrl, ch.httpUserAgent, ch.httpReferrer);

    if (m_multiViewMode && m_multiViewWidget) {
        const int idx = m_multiViewWidget->activeIndex();
        m_multiViewChannels[idx] = ch;
        m_multiViewWidget->setCellTitle(idx, ch.name);
    }

    if (m_speedCombo)
        onSpeedChanged(m_speedCombo->currentIndex());

    setWindowTitle(ch.name + QStringLiteral(" — Vibestreamer"));
    statusBar()->showMessage(ch.name);
}

void MainWindow::onSearchTextChanged(const QString &)
{
    if (m_searchDebounceTimer)
        m_searchDebounceTimer->start();
    else
        applySearchFilter();
}

void MainWindow::applySearchFilter()
{
    if (m_proxyModel && m_searchEdit)
        m_proxyModel->setFuzzyPattern(m_searchEdit->text());
}

void MainWindow::onViewModeChanged(int index)
{
    m_config.viewMode = qBound(0, index, 1);
    m_config.save();

    if (index == 0) {
        m_channelList->setViewMode(QListView::ListMode);
        m_channelList->setResizeMode(QListView::Fixed);
        m_channelList->setWordWrap(false);
        m_channelList->setSpacing(1);
        m_channelList->setGridSize(QSize());
        m_channelList->setIconSize(QSize(26, 26));
    } else {
        m_channelList->setViewMode(QListView::IconMode);
        m_channelList->setResizeMode(QListView::Adjust);
        m_channelList->setWordWrap(true);
        m_channelList->setSpacing(4);
        m_channelList->setGridSize(QSize(132, 136));
        m_channelList->setIconSize(QSize(96, 62));
    }
    m_channelList->doItemsLayout();
}

void MainWindow::checkUpdateSchedules()
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    bool updated = false;

    for (int i = 0; i < m_config.sources.size(); ++i) {
        Source &src = m_config.sources[i];
        if (src.autoUpdateIntervalHours <= 0) continue; // Off (Manual)

        const qint64 intervalSecs = static_cast<qint64>(src.autoUpdateIntervalHours) * 3600;
        if (src.lastUpdated == 0 || (now - src.lastUpdated) >= intervalSecs) {
            src.lastUpdated = now;
            updated = true;

            // Purge ALL caches for this source including M3U disk cache
            clearSourceCaches(src.id, true);

            if (m_trayIcon && m_trayIcon->isVisible()) {
                m_trayIcon->showMessage(t(QStringLiteral("playlist_update")),
                                        src.name + t(QStringLiteral("source_refreshing")),
                                        QSystemTrayIcon::Information, 3000);
            }

            if (m_sourceCombo->currentIndex() == i) {
                refreshEpg();
                loadCategories(src.id, m_streamType);
                updateRefreshTooltip();
            }
        }
    }

    if (updated)
        m_config.save();
}
