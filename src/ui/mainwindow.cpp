#include "mainwindow.h"
#include "localization.h"
#include "mpvwidget.h"
#include "multiviewwidget.h"
#include "security.h"
#include "sleepinhibitor.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTextEdit>
#include <QTimer>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_epg(new EpgManager(this))
    , m_sleepInhibitor(new SleepInhibitor(this))
{
    I18n::instance().setLanguage(m_config.language);
    applyLayoutDirection();

    setWindowTitle(QStringLiteral("Vibestreamer"));
    resize(m_config.windowWidth, m_config.windowHeight);

    applyTheme();
    setupUI();
    setupMenuBar();
    setupShortcuts();

    m_loadingProgress->setVisible(false);

    // Restore persisted view mode (List vs Grid)
    if (m_viewModeCombo && m_config.viewMode >= 0 && m_config.viewMode < m_viewModeCombo->count()) {
        m_viewModeCombo->setCurrentIndex(m_config.viewMode);
    }

    loadSourceList();

    connect(m_epg, &EpgManager::loaded, this, [this]() {
        if (!m_currentChannel.epgChannelId.isEmpty() && m_currentChannel.streamType == StreamType::Live)
            updateEpgPanel(m_currentChannel);
        updateChannelListEpg();
    });
    connect(m_epg, &EpgManager::loadError, this, [this](const QString &err) {
        statusBar()->showMessage(t(QStringLiteral("epg_load_error")) + err, 6000);
    });

    // Refresh XMLTV over network every 4 hours (instead of every 5 minutes — avoids
    // bandwidth abuse and IPTV provider rate-limits). UI progress bars still update every 60s.
    auto *epgTimer = new QTimer(this);
    epgTimer->setInterval(4 * 60 * 60 * 1000);
    connect(epgTimer, &QTimer::timeout, this, &MainWindow::refreshEpg);
    epgTimer->start();

    // Refresh visible EPG progress bars in channel list every 60 seconds (O(visible rows))
    m_epgListTimer = new QTimer(this);
    m_epgListTimer->setInterval(60 * 1000);
    connect(m_epgListTimer, &QTimer::timeout, this, &MainWindow::updateChannelListEpg);
    m_epgListTimer->start();

    // Auto-update playlists check every 10 minutes
    m_autoUpdateTimer = new QTimer(this);
    m_autoUpdateTimer->setInterval(10 * 60 * 1000);
    connect(m_autoUpdateTimer, &QTimer::timeout, this, &MainWindow::checkUpdateSchedules);
    m_autoUpdateTimer->start();

    // Fullscreen OSD auto-hide timer
    m_fsHideTimer = new QTimer(this);
    m_fsHideTimer->setSingleShot(true);
    m_fsHideTimer->setInterval(3000);
    connect(m_fsHideTimer, &QTimer::timeout, this, [this]() {
        if (isFullScreen() && !m_pipMode)
            setFullscreenControlsVisible(false);
    });

    // Initial schedule check shortly after startup
    QTimer::singleShot(5000, this, &MainWindow::checkUpdateSchedules);
}

MainWindow::~MainWindow() = default;

QString MainWindow::t(const QString &key) const
{
    return I18n::instance().get(key);
}

void MainWindow::applyLayoutDirection()
{
    const bool isRtl = (m_config.language == QLatin1String("ar"));
    qApp->setLayoutDirection(isRtl ? Qt::RightToLeft : Qt::LeftToRight);
}

bool MainWindow::isTextInputFocused() const
{
    QWidget *fw = QApplication::focusWidget();
    if (!fw) return false;
    if (qobject_cast<QLineEdit*>(fw)
        || qobject_cast<QTextEdit*>(fw)
        || qobject_cast<QPlainTextEdit*>(fw)
        || qobject_cast<QAbstractSpinBox*>(fw)
        || qobject_cast<QKeySequenceEdit*>(fw)) {
        return true;
    }
    if (auto *cb = qobject_cast<QComboBox*>(fw))
        return cb->isEditable();
    return false;
}

Source *MainWindow::currentSource()
{
    if (!m_sourceCombo) return nullptr;
    const int idx = m_sourceCombo->currentIndex();
    if (idx < 0 || idx >= m_config.sources.size()) return nullptr;
    return &m_config.sources[idx];
}

const Source *MainWindow::currentSource() const
{
    if (!m_sourceCombo) return nullptr;
    const int idx = m_sourceCombo->currentIndex();
    if (idx < 0 || idx >= m_config.sources.size()) return nullptr;
    return &m_config.sources[idx];
}

MpvWidget* MainWindow::activeMpv() const
{
    if (m_multiViewMode && m_multiViewWidget)
        return m_multiViewWidget->activePlayer();
    return m_mpv;
}

void MainWindow::applyMpvConfigTo(MpvWidget *mpv)
{
    if (!mpv) return;
    if (!m_config.mpvHwDecode.isEmpty())
        mpv->setMpvProperty(QStringLiteral("hwdec"), m_config.mpvHwDecode);

    if (!m_config.mpvExtraArgs.isEmpty()) {
        const QStringList parts = m_config.mpvExtraArgs.split(
            QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            const int eq = part.indexOf(QLatin1Char('='));
            if (eq > 0) {
                const QString key = part.left(eq).trimmed();
                if (Security::isSafeMpvProperty(key))
                    mpv->setMpvProperty(key, part.mid(eq + 1));
            }
        }
    }
}

void MainWindow::disconnectActiveMpvSignals()
{
    for (const auto &conn : m_activeMpvConnections)
        QObject::disconnect(conn);
    m_activeMpvConnections.clear();
}

void MainWindow::connectActiveMpvSignals()
{
    disconnectActiveMpvSignals();
    MpvWidget *mpv = activeMpv();
    if (!mpv) return;

    m_activeMpvConnections.append(
        connect(mpv, &MpvWidget::positionChanged, this, &MainWindow::onPositionChanged));
    m_activeMpvConnections.append(
        connect(mpv, &MpvWidget::durationChanged, this, &MainWindow::onDurationChanged));
    m_activeMpvConnections.append(
        connect(mpv, &MpvWidget::pauseChanged, this, &MainWindow::onPauseChanged));
    m_activeMpvConnections.append(
        connect(mpv, &MpvWidget::bufferingChanged, this, &MainWindow::onBufferingChanged));
    m_activeMpvConnections.append(
        connect(mpv, &MpvWidget::volumeChanged, this, [this](int vol) {
            if (m_volumeSlider && m_volumeSlider->value() != vol) {
                m_volumeSlider->blockSignals(true);
                m_volumeSlider->setValue(vol);
                m_volumeSlider->blockSignals(false);
            }
            updateVolumeIcon(vol);
        }));
    m_activeMpvConnections.append(
        connect(mpv, &MpvWidget::playbackStarted, this, [this]() {
            m_playbackActive = true;
            updateSleepInhibit();
        }));
    m_activeMpvConnections.append(
        connect(mpv, &MpvWidget::playbackFinished, this, [this]() {
            m_playbackActive = false;
            onBufferingChanged(false);
            updateSleepInhibit();
        }));
    m_activeMpvConnections.append(
        connect(mpv, &MpvWidget::errorOccurred, this, [this, mpv](const QString &msg) {
            mpv->stop();
            m_playbackActive = false;
            onBufferingChanged(false);
            updateSleepInhibit();
            statusBar()->showMessage(t(QStringLiteral("playback_error")) + msg, 8000);
        }));
}

void MainWindow::updateSleepInhibit()
{
    if (!m_sleepInhibitor)
        return;
    MpvWidget *mpv = activeMpv();
    const bool paused = mpv ? mpv->isPaused() : true;
    const bool active = m_playbackActive && mpv && !paused;
    m_sleepInhibitor->setInhibited(active, m_currentChannel.name);
}

QString MainWindow::formatTime(double secs) const
{
    if (secs <= 0) return QStringLiteral("0:00");
    const int s = static_cast<int>(secs);
    const int h = s / 3600;
    const int m = (s % 3600) / 60;
    const int ss = s % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3")
               .arg(h).arg(m, 2, 10, QLatin1Char('0'))
               .arg(ss, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m)
           .arg(ss, 2, 10, QLatin1Char('0'));
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    // If in PiP mode, exit PiP instead of closing the app
    if (m_pipMode && !m_forceQuit) {
        onTogglePip();
        e->ignore();
        return;
    }

    // Honor "Minimize to tray on close" setting unless explicitly quitting via menu/tray
    if (!m_forceQuit && m_config.minimizeToTray && m_trayIcon && m_trayIcon->isVisible()) {
        hide();
        e->ignore();
        return;
    }

    // Stop any active recording before closing
    if (m_isRecording)
        onRecordStop();

    // Release any sleep/screen-lock inhibition
    if (m_sleepInhibitor)
        m_sleepInhibitor->setInhibited(false);

    if (!isFullScreen()) {
        m_config.windowWidth  = width();
        m_config.windowHeight = height();
    }
    m_config.flushSave();
    e->accept();
}

void MainWindow::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) {
        if (isFullScreen()) {
            toggleFullScreen();
            return;
        }
        if (m_pipMode) {
            onTogglePip();
            return;
        }
    }
    QMainWindow::keyPressEvent(e);
}
