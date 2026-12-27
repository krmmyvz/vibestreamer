#include "mainwindow.h"
#include "channeldelegate.h"
#include "icons.h"
#include "mpvwidget.h"
#include "multiviewwidget.h"
#include "theme.h"

#include <QApplication>
#include <QFrame>
#include <QStyleFactory>

void MainWindow::applyTheme()
{
    m_theme = Theme::colors(m_config);
    qApp->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    qApp->setStyleSheet(Theme::style(m_config));

    if (m_controlBar)
        applyInlineStyles();
}

void MainWindow::applyInlineStyles()
{
    // Sidebar
    if (m_sidebar)
        m_sidebar->setStyleSheet(QStringLiteral(
            "QWidget#sidebar { background: qlineargradient(x1:0,y1:0,x2:0,y2:1,"
            "stop:0 %1, stop:1 %2); "
            "border-right: 1px solid %3; }")
            .arg(m_theme.sidebarGradStart, m_theme.sidebarGradEnd, m_theme.sidebarBorder));

    // Sidebar section headers (fixes invisible CHANNELS header in Light theme)
    const QString headerStyle = QStringLiteral(
        "color: %1; font-size: 10px; font-weight: bold; "
        "text-transform: uppercase; letter-spacing: 0.5px; padding: 2px 4px;")
        .arg(m_theme.textDimmed);
    if (m_categoryHeaderLabel)
        m_categoryHeaderLabel->setStyleSheet(headerStyle);
    if (m_channelHeaderLabel)
        m_channelHeaderLabel->setStyleSheet(headerStyle);

    // Loading progress bar
    if (m_loadingProgress) {
        m_loadingProgress->setStyleSheet(QStringLiteral(
            "QProgressBar { background: transparent; border: none; } "
            "QProgressBar::chunk { background-color: %1; }").arg(m_theme.success));
    }

    // Channel item delegate accent
    if (m_channelDelegate)
        m_channelDelegate->setAccentColor(QColor(m_theme.accent));

    // MultiView active / inactive frame borders
    if (m_multiViewWidget)
        m_multiViewWidget->setThemeColors(m_theme.accent, m_theme.border);

    // Control bar
    if (m_controlBar) {
        m_controlBar->setStyleSheet(QStringLiteral(
            "QWidget#controlBar { background: %1; border-top: 1px solid %2; }")
            .arg(m_theme.bgSurface, m_theme.borderSubtle));

        const QString btnStyle = QStringLiteral(
            "QToolButton { border-radius: 4px; padding: 0px; border: none; background: transparent; }"
            "QToolButton:hover { background: %1; }"
            "QToolButton:pressed { background: %2; }"
            "QToolButton:checked { background: %3; }")
            .arg(m_theme.hoverBg, m_theme.pressedBg, m_theme.accentSelectedBg);

        auto applyBtnStyle = [&](QToolButton* btn) {
            if (btn) btn->setStyleSheet(btnStyle);
        };
        applyBtnStyle(m_prevChBtn);
        applyBtnStyle(m_skipBackBtn);
        applyBtnStyle(m_playPauseBtn);
        applyBtnStyle(m_skipFwdBtn);
        applyBtnStyle(m_recordBtn);
        applyBtnStyle(m_recordPauseBtn);
        applyBtnStyle(m_recordStopBtn);
        applyBtnStyle(m_nextChBtn);
        applyBtnStyle(m_volIcon);
        applyBtnStyle(m_audioBtn);
        applyBtnStyle(m_subBtn);
        applyBtnStyle(m_infoBtn);
        applyBtnStyle(m_favoriteBtn);
        applyBtnStyle(m_multiViewBtn);
        applyBtnStyle(m_epgToggleBtn);
        applyBtnStyle(m_pipBtn);
        applyBtnStyle(m_fullscreenBtn);

        for (auto *frame : m_controlBar->findChildren<QFrame *>()) {
            if (frame->frameShape() == QFrame::VLine) {
                frame->setStyleSheet(QStringLiteral("background: %1;").arg(m_theme.separator));
            }
        }
    }

    // Time / live labels
    if (m_timeLabel)
        m_timeLabel->setStyleSheet(QStringLiteral(
            "color: %1; font-size: 11px; min-width: 90px; font-weight: 500;").arg(m_theme.textSecondary));
    if (m_liveLabel)
        m_liveLabel->setStyleSheet(QStringLiteral(
            "color: %1; font-size: 10px; font-weight: bold; "
            "background: %2; border-radius: 3px; padding: 2px 7px;")
            .arg(m_theme.error, m_theme.errorAlpha));

    // EPG labels & progress bar
    if (m_epgCurrentLabel)
        m_epgCurrentLabel->setStyleSheet(QStringLiteral(
            "color: %1; font-weight: 600; font-size: 13px;").arg(m_theme.textPrimary));
    if (m_epgNextLabel)
        m_epgNextLabel->setStyleSheet(QStringLiteral(
            "color: %1; font-size: 12px;").arg(m_theme.textSecondary));
    if (m_epgProgress)
        m_epgProgress->setStyleSheet(QStringLiteral(
            "QProgressBar { background: %1; border: none; } "
            "QProgressBar::chunk { background-color: %2; }")
            .arg(m_theme.epgProgressBg, m_theme.epgProgressChunk));

    // Empty state page
    if (m_emptyStateTitle)
        m_emptyStateTitle->setStyleSheet(QStringLiteral(
            "color: %1; font-size: 20px; font-weight: 700;").arg(m_theme.textPrimary));
    if (m_emptyStateSub)
        m_emptyStateSub->setStyleSheet(QStringLiteral(
            "color: %1; font-size: 13px;").arg(m_theme.textSecondary));

    // Icons
    if (m_playPauseBtn) {
        MpvWidget *mpv = activeMpv();
        const bool paused = mpv ? mpv->isPaused() : true;
        m_playPauseBtn->setIcon(paused
            ? Icons::play(m_theme.iconAccent) : Icons::pause(m_theme.iconAccent));
    }
    if (m_favoriteBtn)
        m_favoriteBtn->setIcon(m_currentChannel.isFavorite
            ? Icons::starFilled(m_theme.iconFavActive)
            : Icons::starOutline(m_theme.iconDefault));

    if (m_prevChBtn)    m_prevChBtn->setIcon(Icons::skipPrevious(m_theme.iconDefault));
    if (m_skipBackBtn)  m_skipBackBtn->setIcon(Icons::rewind(m_theme.iconDefault));
    if (m_skipFwdBtn)   m_skipFwdBtn->setIcon(Icons::fastForward(m_theme.iconDefault));
    if (m_nextChBtn)    m_nextChBtn->setIcon(Icons::skipNext(m_theme.iconDefault));

    const bool isRecording = m_isRecording && !m_recordFilePath.isEmpty();
    if (m_recordBtn) {
        if (isRecording) {
            m_recordBtn->setIcon(m_recordPaused
                ? Icons::record(m_theme.iconRecord) : Icons::record(m_theme.iconError));
            if (!m_recordPaused) {
                m_recordBtn->setStyleSheet(QStringLiteral(
                    "QToolButton { background: %1; border-radius: 4px; border: none; padding: 0px; }")
                    .arg(m_theme.errorAlpha));
            }
        } else {
            m_recordBtn->setIcon(Icons::record(m_theme.iconRecord));
        }
    }
    if (m_recordPauseBtn) m_recordPauseBtn->setIcon(m_recordPaused ? Icons::play(m_theme.iconAccent) : Icons::pause(m_theme.iconDefault));
    if (m_recordStopBtn)  m_recordStopBtn->setIcon(Icons::stop(m_theme.iconError));

    if (m_audioBtn)       m_audioBtn->setIcon(Icons::audioTrack(m_theme.iconDefault));
    if (m_subBtn)         m_subBtn->setIcon(Icons::closedCaption(m_theme.iconDefault));
    if (m_infoBtn)        m_infoBtn->setIcon(Icons::info(m_theme.iconDefault));

    if (m_multiViewBtn)   m_multiViewBtn->setIcon(Icons::gridView(m_theme.iconDefault));
    if (m_epgToggleBtn)   m_epgToggleBtn->setIcon(Icons::tvGuide(m_theme.iconDefault));
    if (m_pipBtn)         m_pipBtn->setIcon(Icons::pictureInPicture(m_theme.iconDefault));
    if (m_fullscreenBtn)  m_fullscreenBtn->setIcon(isFullScreen()
        ? Icons::fullscreenExit(m_theme.iconDefault)
        : Icons::fullscreen(m_theme.iconDefault));

    if (m_volumeSlider)
        updateVolumeIcon(m_volumeSlider->value());

    // Source action buttons — explicit padding: 0px prevents global QToolButton
    // padding (6px 12px) from collapsing 30x30 icon buttons to 6px dots!
    const QString srcBtnStyle = QStringLiteral(
        "QToolButton { border: none; border-radius: 4px; padding: 0px; background: transparent; }"
        "QToolButton:hover { background: %1; }"
        "QToolButton:pressed { background: %2; }").arg(m_theme.hoverBg, m_theme.pressedBg);

    if (m_refreshSourceBtn) {
        m_refreshSourceBtn->setStyleSheet(srcBtnStyle);
        m_refreshSourceBtn->setIcon(Icons::refresh(m_theme.iconAccent));
    }
    if (m_addSourceBtn) {
        m_addSourceBtn->setStyleSheet(srcBtnStyle);
        m_addSourceBtn->setIcon(Icons::add(m_theme.iconSuccess));
    }
    if (m_editSourceBtn) {
        m_editSourceBtn->setStyleSheet(srcBtnStyle);
        m_editSourceBtn->setIcon(Icons::edit(m_theme.iconDefault));
    }
    if (m_delSourceBtn) {
        m_delSourceBtn->setStyleSheet(srcBtnStyle);
        m_delSourceBtn->setIcon(Icons::trash(m_theme.iconError));
    }

    // Sort buttons in sidebar
    const QString sortBtnStyle = QStringLiteral(
        "QToolButton { border: 1px solid %1; border-radius: 5px; padding: 3px 8px; "
        "font-size: 11px; font-weight: 600; color: %2; background: transparent; }"
        "QToolButton:hover { background: %3; color: %4; border-color: %5; }")
        .arg(m_theme.border, m_theme.textSecondary, m_theme.hoverBg, m_theme.textPrimary, m_theme.accent);
    if (m_catSortBtn) {
        m_catSortBtn->setStyleSheet(sortBtnStyle);
        m_catSortBtn->setIcon(Icons::sort(m_theme.iconDefault));
    }
    if (m_chanSortBtn) {
        m_chanSortBtn->setStyleSheet(sortBtnStyle);
        m_chanSortBtn->setIcon(Icons::sort(m_theme.iconDefault));
    }
}

void MainWindow::updateStyle()
{
    applyTheme();
}
