#include "mainwindow.h"
#include "channellistmodel.h"
#include "icons.h"
#include "localization.h"
#include "xtreamclient.h"

#include <QDateTime>
#include <QStatusBar>

void MainWindow::updateInfoPanel(const Channel &ch)
{
    if (m_epgPanel && !isFullScreen() && !m_pipMode)
        m_epgPanel->setVisible(m_config.showEpg);
    m_epgProgress->setVisible(false);
    m_epgCurrentLabel->setStyleSheet(QStringLiteral(
        "color: %1; font-weight: 600; font-size: 13px;").arg(m_theme.textPrimary));

    QString header = ch.name;
    if (!ch.year.isEmpty())
        header += QStringLiteral(" (") + ch.year + QStringLiteral(")");
    if (!ch.rating.isEmpty())
        header += QStringLiteral("  ★ ") + ch.rating;
    if (!ch.genre.isEmpty())
        header += QStringLiteral("  · ") + ch.genre;
    m_epgCurrentLabel->setText(header);
    m_epgNextLabel->setText(ch.plot.isEmpty() ? QString{} : ch.plot.left(220));
}

void MainWindow::updateEpgPanel(const Channel &ch)
{
    if (m_epgPanel && !isFullScreen() && !m_pipMode)
        m_epgPanel->setVisible(m_config.showEpg);
    const EpgProgram cur  = m_epg->currentProgram(ch.epgChannelId);
    const EpgProgram next = m_epg->nextProgram(ch.epgChannelId);

    if (cur.title.isEmpty()) {
        m_epgCurrentLabel->setText(t(QStringLiteral("no_epg_data")));
        m_epgCurrentLabel->setStyleSheet(QStringLiteral(
            "color: %1; font-weight: 500; font-size: 12px; font-style: italic;").arg(m_theme.textDimmed));
        m_epgProgress->setValue(0);
        m_epgProgress->setVisible(false);
    } else {
        const qint64 now     = QDateTime::currentSecsSinceEpoch();
        const qint64 dur     = cur.stopTs - cur.startTs;
        const qint64 elapsed = now - cur.startTs;
        const int pct = dur > 0 ? qBound(0, static_cast<int>(elapsed * 100 / dur), 100) : 0;
        const QString endTime = QDateTime::fromSecsSinceEpoch(cur.stopTs)
                                    .toString(QStringLiteral("HH:mm"));
        m_epgCurrentLabel->setStyleSheet(QStringLiteral(
            "color: %1; font-weight: 600; font-size: 13px;").arg(m_theme.textPrimary));
        m_epgCurrentLabel->setText(cur.title + QStringLiteral("  (→ ") + endTime + QStringLiteral(")"));
        m_epgProgress->setVisible(true);
        m_epgProgress->setValue(pct);
    }

    m_epgNextLabel->setText(next.title.isEmpty()
        ? QString{}
        : t(QStringLiteral("next_prefix")) + next.title);
}

void MainWindow::refreshEpg()
{
    const Source *src = currentSource();
    if (!src) return;

    if (!src->epgUrl.isEmpty()) {
        m_epg->load(src->epgUrl);
    } else if (m_client) {
        m_epg->load(m_client->epgUrl());
    } else if (m_m3uEpgUrls.contains(src->id)) {
        m_epg->load(m_m3uEpgUrls.value(src->id));
    }
}

void MainWindow::onToggleEpg()
{
    m_config.showEpg = !m_config.showEpg;
    m_config.save();
    m_epgPanel->setVisible(m_config.showEpg);
}

void MainWindow::updateFavoriteButton(const Channel &ch)
{
    if (!m_favoriteBtn) return;
    m_favoriteBtn->setIcon(ch.isFavorite
        ? Icons::starFilled(m_theme.iconFavActive)
        : Icons::starOutline(m_theme.iconDefault));
}

void MainWindow::updateChannelListEpg()
{
    if (m_streamType != StreamType::Live) return;
    if (!m_channelList || !m_chanModel || m_chanModel->rowCount() == 0) return;

    // ChannelListModel resolves EPG on demand during paint — repainting only
    // visible rows in the viewport is O(visible rows) instead of O(total channels).
    m_channelList->viewport()->update();
}

void MainWindow::onToggleFavorite()
{
    if (m_currentChannel.streamUrl.isEmpty()) return;
    const bool isFav = m_config.toggleFavorite(m_currentChannel.streamUrl);
    m_currentChannel.isFavorite = isFav;

    // Keep raw channel list in sync for re-sorting
    for (Channel &ch : m_rawChannels) {
        if (ch.streamUrl == m_currentChannel.streamUrl)
            ch.isFavorite = isFav;
    }

    const bool viewingFavorites = m_categoryList->currentIndex().isValid()
        && m_categoryList->currentIndex().data(Qt::UserRole).toString() == QLatin1String("__FAVORITES__");

    m_chanModel->setFavoriteByStreamUrl(m_currentChannel.streamUrl, isFav, viewingFavorites);
    updateFavoriteButton(m_currentChannel);
}
