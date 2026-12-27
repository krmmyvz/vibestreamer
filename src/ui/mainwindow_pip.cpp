#include "mainwindow.h"
#include "localization.h"
#include "mpvwidget.h"

#include <QCursor>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QScreen>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>
#include <QWindow>

void MainWindow::onTogglePip()
{
    if (m_pipMode) {
        // ── Exit PiP ──
        m_pipMode = false;

        if (m_pipOverlay) {
            m_pipOverlay->removeEventFilter(this);
            m_pipOverlay->deleteLater();
            m_pipOverlay = nullptr;
        }
        m_pipChannelLabel = nullptr;

        setMinimumSize(m_savedMinSize);
        setMaximumSize(m_savedMaxSize);

        setWindowFlags(m_savedWindowFlags);
        show();

        m_sidebar->setVisible(true);
        menuBar()->setVisible(true);
        statusBar()->setVisible(true);
        m_controlBar->setVisible(true);
        m_epgPanel->setVisible(m_config.showEpg);
        setGeometry(m_savedGeometry);
        if (!m_savedSplitterSizes.isEmpty())
            m_mainSplitter->setSizes(m_savedSplitterSizes);

        setCursor(Qt::ArrowCursor);
    } else {
        MpvWidget *mpv = activeMpv();
        if (!mpv) return;

        // Cleanly exit fullscreen first so saved geometry/flags stay intact
        if (isFullScreen())
            toggleFullScreen();

        // ── Enter PiP ──
        m_pipMode = true;
        m_savedGeometry = geometry();
        m_savedSplitterSizes = m_mainSplitter->sizes();
        m_savedWindowFlags = windowFlags();
        m_savedMinSize = minimumSize();
        m_savedMaxSize = maximumSize();

        m_sidebar->setVisible(false);
        menuBar()->setVisible(false);
        statusBar()->setVisible(false);
        m_controlBar->setVisible(false);
        m_epgPanel->setVisible(false);

        setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);

        const int vw = mpv->videoWidth();
        const int vh = mpv->videoHeight();
        double aspect = 16.0 / 9.0;
        if (vw > 0 && vh > 0)
            aspect = static_cast<double>(vw) / vh;

        const int pipW = 400;
        const int pipH = qMax(120, static_cast<int>(pipW / aspect));

        setMinimumSize(200, qMax(112, static_cast<int>(200 / aspect)));
        setMaximumSize(800, qMax(450, static_cast<int>(800 / aspect)));

        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        setGeometry(screen.right() - pipW - 20, screen.bottom() - pipH - 20, pipW, pipH);

        show();
        raise();
        activateWindow();

        // Create overlay at TOP of player panel
        m_pipOverlay = new QWidget(m_playerPanel);
        m_pipOverlay->setStyleSheet(QStringLiteral(
            "background: %1; border-radius: 0px;").arg(m_theme.bgSurfaceAlpha));
        m_pipOverlay->setAttribute(Qt::WA_TransparentForMouseEvents, false);
        m_pipOverlay->installEventFilter(this);

        auto *tbLay = new QHBoxLayout(m_pipOverlay);
        tbLay->setContentsMargins(8, 5, 8, 5);

        const QString ovBtnStyle = QStringLiteral(
            "QToolButton { color: rgba(255,255,255,0.88); font-size: 11px; font-weight: bold; "
            "padding: 3px 10px; border: none; background: rgba(255,255,255,0.12); border-radius: 4px; }"
            "QToolButton:hover { color: #fff; background: rgba(255,255,255,0.24); }");

        auto *backBtn = new QToolButton;
        backBtn->setText(t(QStringLiteral("back")));
        backBtn->setCursor(Qt::PointingHandCursor);
        backBtn->setStyleSheet(ovBtnStyle);
        connect(backBtn, &QToolButton::clicked, this, &MainWindow::onTogglePip);

        auto *closeBtn = new QToolButton;
        closeBtn->setText(QStringLiteral("✕"));
        closeBtn->setCursor(Qt::PointingHandCursor);
        closeBtn->setStyleSheet(QStringLiteral(
            "QToolButton { color: %1; font-size: 13px; font-weight: bold; "
            "padding: 3px 10px; border: none; background: rgba(255,255,255,0.12); border-radius: 4px; }"
            "QToolButton:hover { color: #fff; background: %2; }")
            .arg(m_theme.error, m_theme.errorAlpha));
        connect(closeBtn, &QToolButton::clicked, this, [this]() {
            onTogglePip();
            if (auto *m = activeMpv()) m->stop();
        });

        m_pipChannelLabel = new QLabel(m_currentChannel.name);
        m_pipChannelLabel->setStyleSheet(QStringLiteral(
            "color: rgba(255,255,255,0.85); font-size: 11px; background: transparent;"));
        m_pipChannelLabel->setAlignment(Qt::AlignCenter);

        tbLay->addWidget(backBtn);
        tbLay->addWidget(m_pipChannelLabel, 1);
        tbLay->addWidget(closeBtn);

        m_pipOverlay->setFixedHeight(34);
        m_pipOverlay->setVisible(false);
        repositionOverlays();
    }
}

void MainWindow::repositionOverlays()
{
    if (!m_playerPanel) return;
    if (m_pipMode && m_pipOverlay) {
        m_pipOverlay->setGeometry(0, 0, m_playerPanel->width(), 34);
        m_pipOverlay->raise();
    }
    if (m_bufferingOverlay && m_bufferingOverlay->isVisible()) {
        m_bufferingOverlay->adjustSize();
        const int x = (m_playerPanel->width() - m_bufferingOverlay->width()) / 2;
        const int y = 20;
        m_bufferingOverlay->move(qMax(8, x), y);
        m_bufferingOverlay->raise();
    }
}

// ─── Event filter (PiP drag/resize/hover + Fullscreen auto-hide OSD) ─────────

static const int kResizeMargin = 8;

static Qt::Edges hitTestEdges(int winW, int winH, const QPoint &localPos)
{
    Qt::Edges edges;
    if (localPos.x() <= kResizeMargin)          edges |= Qt::LeftEdge;
    if (localPos.x() >= winW - kResizeMargin)   edges |= Qt::RightEdge;
    if (localPos.y() <= kResizeMargin)           edges |= Qt::TopEdge;
    if (localPos.y() >= winH - kResizeMargin)    edges |= Qt::BottomEdge;
    return edges;
}

static Qt::CursorShape cursorForEdges(Qt::Edges edges)
{
    if ((edges & Qt::LeftEdge) && (edges & Qt::TopEdge))     return Qt::SizeFDiagCursor;
    if ((edges & Qt::RightEdge) && (edges & Qt::BottomEdge)) return Qt::SizeFDiagCursor;
    if ((edges & Qt::LeftEdge) && (edges & Qt::BottomEdge))  return Qt::SizeBDiagCursor;
    if ((edges & Qt::RightEdge) && (edges & Qt::TopEdge))    return Qt::SizeBDiagCursor;
    if (edges & (Qt::LeftEdge | Qt::RightEdge))              return Qt::SizeHorCursor;
    if (edges & (Qt::TopEdge | Qt::BottomEdge))              return Qt::SizeVerCursor;
    return Qt::ArrowCursor;
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    // Fullscreen OSD auto-show on mouse movement
    if (isFullScreen() && !m_pipMode && event->type() == QEvent::MouseMove) {
        if (m_controlBar && !m_controlBar->isVisible())
            setFullscreenControlsVisible(true);
        if (m_fsHideTimer)
            m_fsHideTimer->start();
    }

    if (!m_pipMode)
        return QMainWindow::eventFilter(obj, event);

    // Don't hijack button clicks on the PiP overlay toolbar itself
    if (obj == m_pipOverlay) {
        if (event->type() == QEvent::Leave && !m_pipDragging && !m_pipResizing) {
            const QPoint localCursor = mapFromGlobal(QCursor::pos());
            if (!rect().contains(localCursor))
                m_pipOverlay->setVisible(false);
        }
        return QMainWindow::eventFilter(obj, event);
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() != Qt::LeftButton)
            return QMainWindow::eventFilter(obj, event);

        const QPoint localPos = static_cast<QWidget *>(obj)->mapTo(this, me->pos());
        const Qt::Edges edges = hitTestEdges(width(), height(), localPos);

        QWindow *wh = windowHandle();
        if (edges) {
            if (wh && wh->startSystemResize(edges))
                return true;
            m_pipResizing = true;
            m_pipDragging = false;
            m_pipResizeEdges = edges;
            m_pipResizeOrigin = me->globalPosition().toPoint();
            m_pipResizeGeom = geometry();
            return true;
        } else {
            if (wh && wh->startSystemMove())
                return true;
            m_pipDragging = true;
            m_pipResizing = false;
            m_pipDragPos = me->globalPosition().toPoint() - frameGeometry().topLeft();
            return true;
        }
    }

    if (event->type() == QEvent::MouseMove) {
        auto *me = static_cast<QMouseEvent *>(event);

        if (m_pipResizing) {
            const QPoint gp = me->globalPosition().toPoint();
            const QPoint delta = gp - m_pipResizeOrigin;
            QRect g = m_pipResizeGeom;
            if (m_pipResizeEdges & Qt::LeftEdge)   g.setLeft(g.left() + delta.x());
            if (m_pipResizeEdges & Qt::RightEdge)  g.setRight(g.right() + delta.x());
            if (m_pipResizeEdges & Qt::TopEdge)    g.setTop(g.top() + delta.y());
            if (m_pipResizeEdges & Qt::BottomEdge) g.setBottom(g.bottom() + delta.y());
            g.setWidth(qBound(minimumWidth(), g.width(), maximumWidth()));
            g.setHeight(qBound(minimumHeight(), g.height(), maximumHeight()));
            setGeometry(g);
            return true;
        }

        if (m_pipDragging) {
            move(me->globalPosition().toPoint() - m_pipDragPos);
            return true;
        }

        const QPoint localPos = static_cast<QWidget *>(obj)->mapTo(this, me->pos());
        setCursor(cursorForEdges(hitTestEdges(width(), height(), localPos)));
        if (m_pipOverlay && !m_pipOverlay->isVisible())
            m_pipOverlay->setVisible(true);
        return false;
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && (m_pipDragging || m_pipResizing)) {
            m_pipDragging = false;
            m_pipResizing = false;
            return true;
        }
    }

    // Show overlay on enter; hide ONLY when cursor truly leaves the PiP window
    // (so moving the mouse up onto m_pipOverlay never flickers or hides it!)
    if (event->type() == QEvent::Enter) {
        if (m_pipOverlay) {
            m_pipOverlay->setVisible(true);
            m_pipOverlay->raise();
        }
    } else if (event->type() == QEvent::Leave) {
        if (m_pipOverlay && !m_pipDragging && !m_pipResizing) {
            const QPoint localCursor = mapFromGlobal(QCursor::pos());
            if (!rect().contains(localCursor))
                m_pipOverlay->setVisible(false);
        }
    }

    return QMainWindow::eventFilter(obj, event);
}

void MainWindow::resizeEvent(QResizeEvent *e)
{
    QMainWindow::resizeEvent(e);
    repositionOverlays();
}
