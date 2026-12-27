#include "mainwindow.h"
#include "icons.h"
#include "localization.h"
#include "mpvwidget.h"
#include "multiviewwidget.h"

#include <QDebug>
#include <QMenuBar>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>

void MainWindow::onOpenMultiView()
{
    if (!m_mpv) return;

    if (!m_multiViewMode) {
        // ── Enter MultiView ──
        if (m_isRecording)
            onRecordStop();

        m_multiViewMode = true;

        if (!m_multiViewWidget) {
            m_multiViewWidget = new MultiViewWidget(this);
            m_multiViewWidget->setThemeColors(m_theme.accent, m_theme.border);
            m_playerStack->addWidget(m_multiViewWidget);

            for (int i = 0; i < 4; ++i) {
                MpvWidget *p = m_multiViewWidget->player(i);
                // Uses whitelisted Security::isSafeMpvProperty()
                applyMpvConfigTo(p);

                // Keep per-player cache compact for 4 concurrent streams
                p->setMpvProperty(QStringLiteral("cache-secs"),        QStringLiteral("5"));
                p->setMpvProperty(QStringLiteral("demuxer-max-bytes"), QStringLiteral("10MiB"));

                // Auto-retry with exponential backoff (preserved across active cell switches
                // because disconnectActiveMpvSignals only removes tracked UI connections!)
                connect(p, &MpvWidget::errorOccurred, this, [this, i](const QString &err) {
                    if (!m_multiViewMode || !m_multiViewWidget) return;
                    const Channel ch = m_multiViewChannels[i];
                    if (ch.streamUrl.isEmpty()) return;

                    const int delay = m_multiViewRetryDelay[i];
                    qWarning() << "[MultiView] player" << i << "error:" << err
                               << "— retrying in" << delay << "s";
                    m_multiViewRetryDelay[i] = qMin(delay * 2, 30);

                    QTimer::singleShot(delay * 1000, this, [this, i, ch]() {
                        if (m_multiViewMode && m_multiViewWidget
                                && m_multiViewChannels[i].streamUrl == ch.streamUrl) {
                            m_multiViewWidget->player(i)->play(
                                ch.streamUrl, ch.httpUserAgent, ch.httpReferrer);
                        }
                    });
                });

                connect(p, &MpvWidget::playbackStarted, this, [this, i]() {
                    m_multiViewRetryDelay[i] = 2;
                });
            }

            connect(m_multiViewWidget, &MultiViewWidget::activeChanged,
                    this, &MainWindow::onMultiViewActiveChanged);
            connect(m_multiViewWidget, &MultiViewWidget::cellCloseRequested,
                    this, [this](int idx) {
                if (idx < 0 || idx > 3 || !m_multiViewWidget) return;
                m_multiViewWidget->player(idx)->stop();
                m_multiViewChannels[idx] = Channel{};
                m_multiViewWidget->setCellTitle(idx, QString());
            });
            connect(m_multiViewWidget, &MultiViewWidget::cellDoubleClicked,
                    this, [this](int /*idx*/) {
                toggleFullScreen();
            });
        }

        // Disconnect single-player UI signals AND stop m_mpv so it does NOT play
        // hidden duplicate audio or burn a second provider connection!
        disconnectActiveMpvSignals();
        m_mpv->stop();
        onBufferingChanged(false);

        m_playerStack->setCurrentWidget(m_multiViewWidget);

        // Transfer current channel to cell 0
        if (!m_currentChannel.streamUrl.isEmpty()) {
            m_multiViewRetryDelay[0] = 2;
            m_multiViewWidget->player(0)->play(
                m_currentChannel.streamUrl,
                m_currentChannel.httpUserAgent,
                m_currentChannel.httpReferrer);
            m_multiViewChannels[0] = m_currentChannel;
            m_multiViewWidget->setCellTitle(0, m_currentChannel.name);
        }

        connectActiveMpvSignals();
        m_multiViewWidget->activePlayer()->setVolume(m_volumeSlider->value());
        m_multiViewBtn->setChecked(true);

    } else {
        // ── Exit MultiView ──
        if (m_isRecording)
            onRecordStop();

        const int activeIdx = m_multiViewWidget->activeIndex();
        const Channel activeChannel = m_multiViewChannels[activeIdx];

        disconnectActiveMpvSignals();

        for (int i = 0; i < 4; ++i) {
            m_multiViewWidget->player(i)->stop();
            m_multiViewChannels[i] = Channel{};
            m_multiViewWidget->setCellTitle(i, QString());
        }

        m_multiViewMode = false;

        if (!activeChannel.streamUrl.isEmpty()) {
            m_playerStack->setCurrentWidget(m_mpv);
            m_currentChannel = activeChannel;
            m_mpv->play(activeChannel.streamUrl, activeChannel.httpUserAgent, activeChannel.httpReferrer);
            setWindowTitle(activeChannel.name + QStringLiteral(" — Vibestreamer"));
            statusBar()->showMessage(activeChannel.name);
            updateFavoriteButton(activeChannel);
            if (activeChannel.streamType == StreamType::Live)
                updateEpgPanel(activeChannel);
            else
                updateInfoPanel(activeChannel);
        } else if (m_emptyStatePage) {
            m_playerStack->setCurrentWidget(m_emptyStatePage);
        } else {
            m_playerStack->setCurrentWidget(m_mpv);
        }

        connectActiveMpvSignals();
        m_mpv->setVolume(m_volumeSlider->value());
        m_multiViewBtn->setChecked(false);
    }
}

void MainWindow::onMultiViewActiveChanged(int newIndex, int oldIndex)
{
    if (!m_multiViewWidget) return;
    disconnectActiveMpvSignals();
    m_multiViewWidget->player(oldIndex)->setVolume(0);

    connectActiveMpvSignals();
    m_multiViewWidget->activePlayer()->setVolume(m_volumeSlider->value());

    onPauseChanged(m_multiViewWidget->activePlayer()->isPaused());

    // Sync active cell metadata to title bar, EPG panel, and favorite button
    const Channel &ch = m_multiViewChannels[newIndex];
    if (!ch.streamUrl.isEmpty()) {
        m_currentChannel = ch;
        setWindowTitle(ch.name + QStringLiteral(" — Vibestreamer"));
        updateFavoriteButton(ch);
        if (ch.streamType == StreamType::Live)
            updateEpgPanel(ch);
        else
            updateInfoPanel(ch);
    }
}

void MainWindow::setFullscreenControlsVisible(bool visible)
{
    if (m_controlBar)
        m_controlBar->setVisible(visible);
    if (m_epgPanel)
        m_epgPanel->setVisible(visible && m_config.showEpg);
    if (m_mpv)
        m_mpv->setCursor(visible ? Qt::ArrowCursor : Qt::BlankCursor);
}

void MainWindow::toggleFullScreen()
{
    if (m_pipMode)
        onTogglePip();

    if (isFullScreen()) {
        if (m_fsHideTimer) m_fsHideTimer->stop();
        showNormal();
        m_sidebar->setVisible(true);
        menuBar()->setVisible(true);
        statusBar()->setVisible(true);
        setFullscreenControlsVisible(true);
        if (m_fullscreenBtn)
            m_fullscreenBtn->setIcon(Icons::fullscreen(m_theme.iconDefault));
        if (!m_savedSplitterSizes.isEmpty())
            m_mainSplitter->setSizes(m_savedSplitterSizes);
    } else {
        m_savedSplitterSizes = m_mainSplitter->sizes();
        m_sidebar->setVisible(false);
        menuBar()->setVisible(false);
        statusBar()->setVisible(false);
        showFullScreen();
        if (m_fullscreenBtn)
            m_fullscreenBtn->setIcon(Icons::fullscreenExit(m_theme.iconDefault));
        setFullscreenControlsVisible(true);
        if (m_fsHideTimer) m_fsHideTimer->start();
    }
}
