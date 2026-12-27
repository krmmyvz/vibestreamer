#include "multiviewwidget.h"
#include "mpvwidget.h"

#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>

MultiViewWidget::MultiViewWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(3);

    for (int i = 0; i < 4; ++i) {
        m_frames[i] = new QFrame(this);
        m_frames[i]->setFrameShape(QFrame::Box);

        auto *lay = new QVBoxLayout(m_frames[i]);
        lay->setContentsMargins(2, 2, 2, 2);
        lay->setSpacing(0);

        m_players[i] = new MpvWidget(m_frames[i]);
        m_players[i]->setVolume(0); // muted by default; active player unmuted by MainWindow
        lay->addWidget(m_players[i]);

        // Subtle top bar overlay showing screen number / channel title + clear button
        m_overlays[i] = new QWidget(m_frames[i]);
        m_overlays[i]->setStyleSheet(QStringLiteral(
            "background: rgba(0, 0, 0, 0.58); border-radius: 0px;"));
        auto *ovLay = new QHBoxLayout(m_overlays[i]);
        ovLay->setContentsMargins(8, 2, 6, 2);
        ovLay->setSpacing(6);

        m_titleLabels[i] = new QLabel(QStringLiteral("#%1").arg(i + 1), m_overlays[i]);
        m_titleLabels[i]->setStyleSheet(QStringLiteral(
            "color: rgba(255,255,255,0.92); font-size: 11px; font-weight: 600; background: transparent;"));
        ovLay->addWidget(m_titleLabels[i], 1);

        m_closeBtns[i] = new QToolButton(m_overlays[i]);
        m_closeBtns[i]->setText(QStringLiteral("✕"));
        m_closeBtns[i]->setFixedSize(20, 20);
        m_closeBtns[i]->setCursor(Qt::PointingHandCursor);
        m_closeBtns[i]->setStyleSheet(QStringLiteral(
            "QToolButton { color: rgba(255,255,255,0.75); border: none; background: transparent; padding: 0px; font-size: 11px; }"
            "QToolButton:hover { color: #ff5555; background: rgba(255,255,255,0.12); border-radius: 3px; }"));
        m_closeBtns[i]->setVisible(false);
        connect(m_closeBtns[i], &QToolButton::clicked, this, [this, i]() {
            emit cellCloseRequested(i);
        });
        ovLay->addWidget(m_closeBtns[i]);

        m_overlays[i]->setFixedHeight(26);
        m_overlays[i]->raise();

        connect(m_players[i], &MpvWidget::doubleClicked, this, [this, i]() {
            setActiveIndex(i);
            emit cellDoubleClicked(i);
        });

        m_frames[i]->installEventFilter(this);
        m_players[i]->installEventFilter(this);

        grid->addWidget(m_frames[i], i / 2, i % 2);
        grid->setRowStretch(i / 2, 1);
        grid->setColumnStretch(i % 2, 1);
    }

    updateHighlight();
}

MpvWidget* MultiViewWidget::player(int i) const
{
    if (i < 0 || i > 3) return nullptr;
    return m_players[i];
}

MpvWidget* MultiViewWidget::activePlayer() const
{
    return m_players[m_activeIndex];
}

void MultiViewWidget::setActiveIndex(int i)
{
    if (i < 0 || i > 3 || i == m_activeIndex) return;
    const int old = m_activeIndex;
    m_activeIndex = i;
    updateHighlight();
    emit activeChanged(i, old);
}

void MultiViewWidget::setCellTitle(int i, const QString &title)
{
    if (i < 0 || i > 3 || !m_titleLabels[i]) return;
    if (title.isEmpty()) {
        m_titleLabels[i]->setText(QStringLiteral("#%1").arg(i + 1));
        m_closeBtns[i]->setVisible(false);
    } else {
        m_titleLabels[i]->setText(QStringLiteral("#%1  %2").arg(i + 1).arg(title));
        m_closeBtns[i]->setVisible(true);
    }
}

void MultiViewWidget::setThemeColors(const QString &accentHex, const QString &inactiveBorder)
{
    m_accentColor = accentHex.isEmpty() ? QStringLiteral("#BB86FC") : accentHex;
    m_inactiveBorder = inactiveBorder.isEmpty() ? QStringLiteral("#333333") : inactiveBorder;
    updateHighlight();
}

void MultiViewWidget::updateHighlight()
{
    for (int i = 0; i < 4; ++i) {
        if (i == m_activeIndex) {
            m_frames[i]->setStyleSheet(
                QStringLiteral("QFrame { border: 2px solid %1; }").arg(m_accentColor));
        } else {
            m_frames[i]->setStyleSheet(
                QStringLiteral("QFrame { border: 2px solid %1; }").arg(m_inactiveBorder));
        }
    }
}

void MultiViewWidget::repositionOverlay(int i)
{
    if (!m_frames[i] || !m_overlays[i]) return;
    m_overlays[i]->setGeometry(2, 2, qMax(0, m_frames[i]->width() - 4), 26);
    m_overlays[i]->raise();
}

bool MultiViewWidget::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        for (int i = 0; i < 4; ++i) {
            if (obj == m_players[i] || obj == m_frames[i]) {
                setActiveIndex(i);
                break;
            }
        }
    } else if (event->type() == QEvent::Resize) {
        for (int i = 0; i < 4; ++i) {
            if (obj == m_frames[i]) {
                repositionOverlay(i);
                break;
            }
        }
    }
    return false;
}
