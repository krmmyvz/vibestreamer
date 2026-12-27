#pragma once

#include "epgmanager.h"
#include "imagecache.h"
#include "models.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QHash>
#include <QIcon>
#include <QList>

// Custom data roles for ChannelListModel & ChannelItemDelegate
static constexpr int ChannelStreamUrlRole   = Qt::UserRole;
static constexpr int ChannelNameRole        = Qt::UserRole + 1;
static constexpr int ChannelEpgProgressRole = Qt::UserRole + 2; // int 0-100
static constexpr int ChannelEpgTitleRole    = Qt::UserRole + 3; // QString
static constexpr int ChannelFavoriteRole    = Qt::UserRole + 4; // bool
static constexpr int ChannelIndexRole       = Qt::UserRole + 5; // int (source row)

// Lightweight virtual model backed directly by QList<Channel>.
// - Zero QStandardItem allocations (handles 50,000+ channels in < 2 ms).
// - Lazy-loads channel logos strictly for visible rows painted by QListView.
// - Resolves current EPG program on demand during paint (no O(N) model updates).
class ChannelListModel : public QAbstractListModel {
    Q_OBJECT
public:
    explicit ChannelListModel(EpgManager *epg = nullptr, QObject *parent = nullptr)
        : QAbstractListModel(parent)
        , m_epg(epg)
    {
        connect(&ImageCache::instance(), &ImageCache::imageLoaded,
                this, &ChannelListModel::onImageLoaded);
    }

    void setChannels(QList<Channel> channels)
    {
        ImageCache::instance().clearQueue();
        beginResetModel();
        m_channels = std::move(channels);
        m_logoUrlToRows.clear();
        m_logoUrlToRows.reserve(m_channels.size());
        for (int i = 0; i < m_channels.size(); ++i) {
            if (!m_channels[i].logoUrl.isEmpty())
                m_logoUrlToRows[m_channels[i].logoUrl].append(i);
        }
        endResetModel();
    }

    void clear()
    {
        if (m_channels.isEmpty()) return;
        ImageCache::instance().clearQueue();
        beginResetModel();
        m_channels.clear();
        m_logoUrlToRows.clear();
        endResetModel();
    }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        if (parent.isValid()) return 0;
        return m_channels.size();
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid()) return {};
        const int row = index.row();
        if (row < 0 || row >= m_channels.size()) return {};
        const Channel &ch = m_channels[row];

        switch (role) {
        case Qt::DisplayRole: {
            const QString prefix = ch.isFavorite ? QStringLiteral("★ ") : QString{};
            const QString numStr = ch.num > 0
                ? QString::number(ch.num) + QStringLiteral(". ")
                : QString::number(row + 1) + QStringLiteral(". ");
            return prefix + numStr + ch.name;
        }
        case Qt::ToolTipRole:
            return ch.plot.isEmpty() ? ch.name : ch.plot.left(240);
        case Qt::DecorationRole: {
            if (ch.logoUrl.isEmpty()) return {};
            bool ok = false;
            const QPixmap pix = ImageCache::instance().get(ch.logoUrl, &ok);
            return ok ? QIcon(pix) : QVariant{};
        }
        case ChannelStreamUrlRole:
            return ch.streamUrl;
        case ChannelNameRole:
            return ch.name;
        case ChannelFavoriteRole:
            return ch.isFavorite;
        case ChannelIndexRole:
            return row;
        case ChannelEpgTitleRole: {
            if (!m_epg || ch.streamType != StreamType::Live || ch.epgChannelId.isEmpty())
                return {};
            const EpgProgram cur = m_epg->currentProgram(ch.epgChannelId);
            return cur.title;
        }
        case ChannelEpgProgressRole: {
            if (!m_epg || ch.streamType != StreamType::Live || ch.epgChannelId.isEmpty())
                return {};
            const EpgProgram cur = m_epg->currentProgram(ch.epgChannelId);
            if (cur.title.isEmpty()) return {};
            const qint64 dur = cur.stopTs - cur.startTs;
            if (dur <= 0) return 0;
            const qint64 now = QDateTime::currentSecsSinceEpoch();
            return qBound(0, static_cast<int>((now - cur.startTs) * 100 / dur), 100);
        }
        default:
            return {};
        }
    }

    const Channel *channelAt(int row) const
    {
        if (row < 0 || row >= m_channels.size())
            return nullptr;
        return &m_channels[row];
    }

    const QList<Channel> &channels() const { return m_channels; }

    int findByIdAndSource(const QString &id, const QString &sourceId) const
    {
        for (int i = 0; i < m_channels.size(); ++i) {
            if (m_channels[i].id == id && m_channels[i].sourceId == sourceId)
                return i;
        }
        return -1;
    }

    void setFavoriteByStreamUrl(const QString &streamUrl, bool isFav, bool removeWhenUnfav = false)
    {
        for (int i = 0; i < m_channels.size(); ++i) {
            if (m_channels[i].streamUrl == streamUrl) {
                if (!isFav && removeWhenUnfav) {
                    beginRemoveRows(QModelIndex(), i, i);
                    m_channels.removeAt(i);
                    endRemoveRows();
                    rebuildLogoIndex();
                    return;
                }
                m_channels[i].isFavorite = isFav;
                const QModelIndex idx = index(i, 0);
                emit dataChanged(idx, idx, {Qt::DisplayRole, ChannelFavoriteRole});
            }
        }
    }

private slots:
    void onImageLoaded(const QString &url, const QPixmap &)
    {
        const auto it = m_logoUrlToRows.constFind(url);
        if (it == m_logoUrlToRows.constEnd()) return;
        for (int row : it.value()) {
            if (row >= 0 && row < m_channels.size()) {
                const QModelIndex idx = index(row, 0);
                emit dataChanged(idx, idx, {Qt::DecorationRole});
            }
        }
    }

private:
    void rebuildLogoIndex()
    {
        m_logoUrlToRows.clear();
        for (int i = 0; i < m_channels.size(); ++i) {
            if (!m_channels[i].logoUrl.isEmpty())
                m_logoUrlToRows[m_channels[i].logoUrl].append(i);
        }
    }

    EpgManager                 *m_epg = nullptr;
    QList<Channel>              m_channels;
    QHash<QString, QList<int>>  m_logoUrlToRows;
};
