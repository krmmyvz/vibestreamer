#pragma once

#include "models.h"

#include <QCollator>
#include <QLocale>
#include <QRegularExpression>
#include <QString>

#include <algorithm>

namespace Sorting {

// Produce a locale-sortable key from a category or channel display name by stripping
// leading decorative symbols/emoji and optional leading numeric prefixes (e.g. "01. ",
// "1033 - ", "★ ", "📺 "). Falls back to the trimmed original string if stripping empties it.
inline QString sortKey(const QString &name)
{
    QString s = name.trimmed();
    if (s.isEmpty())
        return s;

    // Strip leading emoji, dingbats, variation selectors, zero-width joiners, and bullets
    int pos = 0;
    while (pos < s.size()) {
        const QChar ch = s.at(pos);
        if (ch.isSpace()) {
            ++pos;
            continue;
        }
        if (ch.isHighSurrogate() && pos + 1 < s.size() && s.at(pos + 1).isLowSurrogate()) {
            const uint cp = QChar::surrogateToUcs4(ch, s.at(pos + 1));
            // Emoji blocks & supplementary symbols (U+1F000..U+1FAFF, U+1F1E6..U+1F1FF flags)
            if (cp >= 0x1F000 && cp <= 0x1FAFF) {
                pos += 2;
                continue;
            }
            break;
        }
        const ushort u = ch.unicode();
        // Variation selectors (FE0E/FE0F), ZWJ (200D), keycap (20E3), Misc Symbols / Dingbats (2600..27BF),
        // General punctuation bullets (•, ★, ☆, etc.)
        if (u == 0x200D || u == 0xFE0E || u == 0xFE0F || u == 0x20E3
            || (u >= 0x2600 && u <= 0x27BF)
            || ch.category() == QChar::Symbol_Other) {
            ++pos;
            continue;
        }
        break;
    }

    QString cleaned = s.mid(pos).trimmed();

    // Strip leading numeric index prefix like "01. ", "1033 - ", "04) ", "12: ", "5 | "
    static const QRegularExpression kLeadingNumRe(
        QStringLiteral("^\\d{1,5}\\s*[.\\-:|)\\]]\\s*"));
    const QRegularExpressionMatch numMatch = kLeadingNumRe.match(cleaned);
    if (numMatch.hasMatch()) {
        const QString afterNum = cleaned.mid(numMatch.capturedLength()).trimmed();
        if (!afterNum.isEmpty())
            cleaned = afterNum;
    }

    return cleaned.isEmpty() ? s : cleaned;
}

inline QCollator makeCollator(const QString &languageCode)
{
    QLocale loc = languageCode.isEmpty() ? QLocale::system() : QLocale(languageCode);
    QCollator collator(loc);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    collator.setIgnorePunctuation(false);
    return collator;
}

inline void sortCategories(QList<Category> &categories,
                           SortOrder order,
                           const QString &languageCode)
{
    if (order == SortOrder::Provider || categories.size() <= 1)
        return;

    const QCollator collator = makeCollator(languageCode);

    struct Entry {
        Category cat;
        QString key;
    };
    QList<Entry> entries;
    entries.reserve(categories.size());
    for (Category &c : categories) {
        Entry e;
        e.key = sortKey(c.name);
        e.cat = std::move(c);
        entries.append(std::move(e));
    }

    std::stable_sort(entries.begin(), entries.end(), [&](const Entry &a, const Entry &b) {
        const int cmp = collator.compare(a.key, b.key);
        if (cmp != 0)
            return order == SortOrder::NameAsc ? (cmp < 0) : (cmp > 0);
        const int rawCmp = collator.compare(a.cat.name, b.cat.name);
        return order == SortOrder::NameAsc ? (rawCmp < 0) : (rawCmp > 0);
    });

    categories.clear();
    categories.reserve(entries.size());
    for (Entry &e : entries)
        categories.append(std::move(e.cat));
}

inline void sortChannels(QList<Channel> &channels,
                         SortOrder order,
                         const QString &languageCode)
{
    if (order == SortOrder::Provider || channels.size() <= 1)
        return;

    const QCollator collator = makeCollator(languageCode);

    struct Entry {
        Channel ch;
        QString key;
    };
    QList<Entry> entries;
    entries.reserve(channels.size());
    for (Channel &c : channels) {
        Entry e;
        e.key = sortKey(c.name);
        e.ch = std::move(c);
        entries.append(std::move(e));
    }

    std::stable_sort(entries.begin(), entries.end(), [&](const Entry &a, const Entry &b) {
        const int cmp = collator.compare(a.key, b.key);
        if (cmp != 0)
            return order == SortOrder::NameAsc ? (cmp < 0) : (cmp > 0);
        const int rawCmp = collator.compare(a.ch.name, b.ch.name);
        return order == SortOrder::NameAsc ? (rawCmp < 0) : (rawCmp > 0);
    });

    channels.clear();
    channels.reserve(entries.size());
    for (Entry &e : entries)
        channels.append(std::move(e.ch));
}

} // namespace Sorting
