#pragma once

#include <QFrame>
#include <QLabel>
#include <QToolButton>
#include <QWidget>

class MpvWidget;

class MultiViewWidget : public QWidget {
    Q_OBJECT
public:
    explicit MultiViewWidget(QWidget *parent = nullptr);

    MpvWidget* player(int i) const;
    MpvWidget* activePlayer() const;
    int        activeIndex() const { return m_activeIndex; }
    void       setActiveIndex(int i);

    void setCellTitle(int i, const QString &title);
    void setThemeColors(const QString &accentHex, const QString &inactiveBorder);

signals:
    void activeChanged(int newIndex, int oldIndex);
    void cellCloseRequested(int index);
    void cellDoubleClicked(int index);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void updateHighlight();
    void repositionOverlay(int i);

    MpvWidget   *m_players[4]{};
    QFrame      *m_frames[4]{};
    QWidget     *m_overlays[4]{};
    QLabel      *m_titleLabels[4]{};
    QToolButton *m_closeBtns[4]{};
    int          m_activeIndex = 0;
    QString      m_accentColor = QStringLiteral("#BB86FC");
    QString      m_inactiveBorder = QStringLiteral("#333333");
};
