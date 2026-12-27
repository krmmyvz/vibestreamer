#pragma once
#include <QSortFilterProxyModel>

// FuzzyProxyModel — subsequence matching for channel search.
// "bbc" matches "BBC World News", "bbc_one", "BBCNEWS" etc.
// All characters of the query must appear in order in the channel name.
class FuzzyProxyModel : public QSortFilterProxyModel {
public:
    explicit FuzzyProxyModel(QObject *parent = nullptr)
        : QSortFilterProxyModel(parent) {}

    void setMatchRole(int role) { m_matchRole = role; }

    void setFuzzyPattern(const QString &pattern)
    {
        const QString lower = pattern.trimmed().toLower();
        if (m_pattern == lower) return;
        m_pattern = lower;
        // Qt 6.13 deprecates invalidateFilter() in favour of begin/endFilterChange()
        // (available since 6.11). Older Qt used by CI (6.2 / 6.7) keeps invalidateFilter().
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
        beginFilterChange();
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
        invalidateFilter();
#endif
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override
    {
        if (m_pattern.isEmpty()) return true;

        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        QString text = sourceModel()->data(idx, m_matchRole).toString();
        if (text.isEmpty() && m_matchRole != Qt::DisplayRole)
            text = sourceModel()->data(idx, Qt::DisplayRole).toString();
        text = text.toLower();

        // Subsequence check: every char of pattern must appear in order in text
        int pi = 0;
        for (int ti = 0; ti < text.size() && pi < m_pattern.size(); ++ti) {
            if (text[ti] == m_pattern[pi]) ++pi;
        }
        return pi == m_pattern.size();
    }

private:
    QString m_pattern;
    int     m_matchRole = Qt::DisplayRole;
};
