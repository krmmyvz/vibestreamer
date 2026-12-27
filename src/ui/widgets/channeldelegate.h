#pragma once
#include "channellistmodel.h"

#include <QApplication>
#include <QListView>
#include <QPainter>
#include <QStyledItemDelegate>

// ChannelItemDelegate — draws an EPG progress bar + program title below the
// channel name in ListMode, and cleanly renders icon + wrapped title in Grid/IconMode.
class ChannelItemDelegate : public QStyledItemDelegate {
public:
    explicit ChannelItemDelegate(QObject *parent = nullptr)
        : QStyledItemDelegate(parent) {}

    void setAccentColor(const QColor &accent) { m_accent = accent; }

    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override
    {
        if (isGridMode(option))
            return QSize(128, 132);

        QSize s = QStyledItemDelegate::sizeHint(option, index);
        s.setHeight(qMax(s.height(), 36));
        if (!index.data(ChannelEpgTitleRole).toString().isEmpty())
            s.setHeight(s.height() + 18);
        return s;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        if (isGridMode(option)) {
            paintGridItem(painter, option, index);
            return;
        }

        const QString epgTitle = index.data(ChannelEpgTitleRole).toString();
        if (epgTitle.isEmpty()) {
            QStyleOptionViewItem opt = option;
            initStyleOption(&opt, index);
            opt.textElideMode = Qt::ElideRight;
            QStyledItemDelegate::paint(painter, opt, index);
            return;
        }

        // Draw channel name & logo in upper portion
        QStyleOptionViewItem nameOpt = option;
        initStyleOption(&nameOpt, index);
        nameOpt.textElideMode = Qt::ElideRight;
        nameOpt.rect.setBottom(option.rect.bottom() - 18);
        QStyledItemDelegate::paint(painter, nameOpt, index);

        painter->save();
        painter->setClipRect(option.rect);

        const int progress = index.data(ChannelEpgProgressRole).toInt();
        const bool selected = (option.state & QStyle::State_Selected);

        QColor textColor = selected
            ? option.palette.highlightedText().color()
            : option.palette.text().color();
        QColor barBg = textColor;
        barBg.setAlpha(45);
        const QColor barFg = m_accent.isValid() ? m_accent : option.palette.highlight().color();

        const int margin = 12;
        const QRect textRect(option.rect.left() + margin,
                             option.rect.bottom() - 20,
                             option.rect.width() - margin * 2, 13);
        QFont f = painter->font();
        f.setPointSizeF(qMax(8.0, f.pointSizeF() * 0.80));
        painter->setFont(f);
        QColor dimText = textColor;
        dimText.setAlpha(selected ? 210 : 155);
        painter->setPen(dimText);
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
            painter->fontMetrics().elidedText(epgTitle, Qt::ElideRight, textRect.width()));

        const QRect barRect(option.rect.left() + margin,
                            option.rect.bottom() - 5,
                            option.rect.width() - margin * 2, 3);
        painter->fillRect(barRect, barBg);
        if (progress > 0) {
            const int fillW = barRect.width() * qBound(0, progress, 100) / 100;
            painter->fillRect(QRect(barRect.left(), barRect.top(), fillW, barRect.height()), barFg);
        }

        painter->restore();
    }

private:
    static bool isGridMode(const QStyleOptionViewItem &option)
    {
        if (const auto *lv = qobject_cast<const QListView *>(option.widget))
            return lv->viewMode() == QListView::IconMode;
        return false;
    }

    void paintGridItem(QPainter *painter, const QStyleOptionViewItem &option,
                       const QModelIndex &index) const
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);

        const QRect card = option.rect.adjusted(3, 3, -3, -3);
        const bool selected = (option.state & QStyle::State_Selected);
        const bool hovered  = (option.state & QStyle::State_MouseOver);

        QColor bg = option.palette.base().color();
        if (selected) {
            bg = m_accent.isValid() ? m_accent : option.palette.highlight().color();
            bg.setAlpha(55);
        } else if (hovered) {
            bg = option.palette.text().color();
            bg.setAlpha(20);
        } else {
            bg = option.palette.text().color();
            bg.setAlpha(10);
        }

        painter->setPen(selected && m_accent.isValid() ? QPen(m_accent, 1.5) : Qt::NoPen);
        painter->setBrush(bg);
        painter->drawRoundedRect(card, 8, 8);

        // Icon centered in upper area
        const QRect iconRect(card.left() + 12, card.top() + 10, card.width() - 24, 62);
        const QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        if (!icon.isNull()) {
            const QPixmap pm = icon.pixmap(iconRect.size());
            if (!pm.isNull()) {
                const QSize scaled = pm.size().scaled(iconRect.size(), Qt::KeepAspectRatio);
                const QRect target(iconRect.center().x() - scaled.width() / 2,
                                   iconRect.center().y() - scaled.height() / 2,
                                   scaled.width(), scaled.height());
                painter->drawPixmap(target, pm);
            }
        }

        // Channel title (up to 2 lines, cleanly elided)
        const QString title = index.data(ChannelNameRole).toString();
        const bool isFav = index.data(ChannelFavoriteRole).toBool();
        const QString label = (isFav ? QStringLiteral("★ ") : QString{}) + title;
        const QRect textRect(card.left() + 6, iconRect.bottom() + 6,
                             card.width() - 12, card.bottom() - iconRect.bottom() - 14);
        QFont f = painter->font();
        f.setPointSizeF(qMax(8.5, f.pointSizeF() * 0.85));
        if (selected) f.setBold(true);
        painter->setFont(f);
        painter->setPen(option.palette.text().color());
        painter->drawText(textRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, label);

        // Optional thin EPG progress bar along bottom edge of card
        const QString epgTitle = index.data(ChannelEpgTitleRole).toString();
        if (!epgTitle.isEmpty()) {
            const int progress = index.data(ChannelEpgProgressRole).toInt();
            const QRect barRect(card.left() + 8, card.bottom() - 6, card.width() - 16, 3);
            QColor barBg = option.palette.text().color();
            barBg.setAlpha(40);
            painter->fillRect(barRect, barBg);
            if (progress > 0) {
                const QColor barFg = m_accent.isValid() ? m_accent : option.palette.highlight().color();
                painter->fillRect(QRect(barRect.left(), barRect.top(),
                                        barRect.width() * qBound(0, progress, 100) / 100, 3), barFg);
            }
        }

        painter->restore();
    }

    QColor m_accent{QStringLiteral("#BB86FC")};
};
