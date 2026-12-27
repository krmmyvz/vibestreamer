#include "m3uparser.h"

#include <QLatin1String>
#include <QRegularExpression>
#include <QStringView>

// Extract a named attribute value from an #EXTINF / #EXTM3U line.
// Enforces a whitespace/delimiter boundary before the key and supports both
// double-quoted and single-quoted values so attributes inside another value
// cannot cause false matches.
static QStringView attr(QStringView line, QLatin1String key)
{
    int pos = 0;
    const int n = line.size();
    while (pos < n) {
        // Skip quoted strings while scanning for keys
        const QChar c = line[pos];
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            const QChar quote = c;
            ++pos;
            while (pos < n && line[pos] != quote) {
                if (line[pos] == QLatin1Char('\\') && pos + 1 < n)
                    ++pos;
                ++pos;
            }
            ++pos;
            continue;
        }

        // Check if `key` matches here on a clean boundary
        if (pos + key.size() < n
            && (pos == 0 || line[pos - 1].isSpace() || line[pos - 1] == QLatin1Char(':'))
            && line.mid(pos, key.size()).compare(key, Qt::CaseInsensitive) == 0) {
            int p = pos + key.size();
            while (p < n && line[p].isSpace()) ++p;
            if (p < n && line[p] == QLatin1Char('=')) {
                ++p;
                while (p < n && line[p].isSpace()) ++p;
                if (p < n && (line[p] == QLatin1Char('"') || line[p] == QLatin1Char('\''))) {
                    const QChar quote = line[p++];
                    const int valStart = p;
                    while (p < n && line[p] != quote) {
                        if (line[p] == QLatin1Char('\\') && p + 1 < n)
                            ++p;
                        ++p;
                    }
                    return line.mid(valStart, p - valStart);
                } else {
                    // Unquoted value until next whitespace or comma
                    const int valStart = p;
                    while (p < n && !line[p].isSpace() && line[p] != QLatin1Char(','))
                        ++p;
                    return line.mid(valStart, p - valStart);
                }
            }
        }
        ++pos;
    }
    return {};
}

// Find the comma separating #EXTINF metadata/attributes from the channel display title.
// Ignores commas inside quoted attribute values (e.g. group-title="News, Sports").
static int findExtinfTitleComma(QStringView line)
{
    bool inQuote = false;
    QChar quoteChar;
    int lastComma = -1;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (inQuote) {
            if (c == QLatin1Char('\\') && i + 1 < line.size()) {
                ++i;
            } else if (c == quoteChar) {
                inQuote = false;
            }
        } else {
            if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                inQuote = true;
                quoteChar = c;
            } else if (c == QLatin1Char(',')) {
                // First comma outside quotes in #EXTINF:<dur> [attrs],<title>
                return i;
            }
        }
    }
    return lastComma;
}

static StreamType detectStreamType(const QString &categoryName,
                                   const QString &name,
                                   const QString &streamUrl)
{
    if (categoryName.contains(QLatin1String("series"), Qt::CaseInsensitive) ||
        categoryName.contains(QLatin1String("dizi"),   Qt::CaseInsensitive) ||
        categoryName.contains(QLatin1String("série"),  Qt::CaseInsensitive) ||
        categoryName.contains(QLatin1String("serien"), Qt::CaseInsensitive) ||
        streamUrl.contains(QLatin1String("/series/"),  Qt::CaseInsensitive)) {
        return StreamType::Series;
    }

    static const QRegularExpression kEpisodeRe(
        QStringLiteral("\\bS\\d{1,2}\\s*E\\d{1,3}\\b"),
        QRegularExpression::CaseInsensitiveOption);
    if (kEpisodeRe.match(name).hasMatch())
        return StreamType::Series;

    if (categoryName.contains(QLatin1String("movie"),   Qt::CaseInsensitive) ||
        categoryName.contains(QLatin1String("film"),    Qt::CaseInsensitive) ||
        categoryName.contains(QLatin1String("sinema"),  Qt::CaseInsensitive) ||
        categoryName.contains(QLatin1String("cinema"),  Qt::CaseInsensitive) ||
        categoryName.contains(QLatin1String("pelicula"),Qt::CaseInsensitive) ||
        categoryName.contains(QLatin1String("vod"),     Qt::CaseInsensitive) ||
        streamUrl.contains(QLatin1String("/movie/"),    Qt::CaseInsensitive) ||
        streamUrl.endsWith(QLatin1String(".mp4"),       Qt::CaseInsensitive) ||
        streamUrl.endsWith(QLatin1String(".mkv"),       Qt::CaseInsensitive) ||
        streamUrl.endsWith(QLatin1String(".avi"),       Qt::CaseInsensitive)) {
        return StreamType::VOD;
    }

    return StreamType::Live;
}

M3UParser::Result M3UParser::parse(const QString &text, const QString &sourceId)
{
    Result res;
    res.channels.reserve(4096);

    Channel pending;
    bool hasPending = false;
    int  idx        = 0;

    QStringView textV(text);
    int start = 0;
    const int length = textV.size();

    while (start < length) {
        int end = textV.indexOf(QLatin1Char('\n'), start);
        if (end < 0)
            end = length;

        QStringView line = textV.mid(start, end - start).trimmed();
        start = end + 1;

        if (line.isEmpty()) continue;

        if (line.startsWith(QLatin1String("#EXTM3U"), Qt::CaseInsensitive)) {
            res.epgUrl = attr(line, QLatin1String("url-tvg")).toString();
            if (res.epgUrl.isEmpty())
                res.epgUrl = attr(line, QLatin1String("x-tvg-url")).toString();
            continue;
        }

        if (line.startsWith(QLatin1String("#EXTINF:"), Qt::CaseInsensitive)) {
            pending = Channel{};
            hasPending = true;

            const int commaPos = findExtinfTitleComma(line);
            QStringView attrSection = commaPos != -1 ? line.left(commaPos) : line;
            if (commaPos != -1) {
                pending.name = line.mid(commaPos + 1).trimmed().toString();
            }

            pending.sourceId     = sourceId;
            pending.id           = QString::number(++idx);
            pending.logoUrl      = attr(attrSection, QLatin1String("tvg-logo")).toString();
            pending.epgChannelId = attr(attrSection, QLatin1String("tvg-id")).toString();
            pending.categoryName = attr(attrSection, QLatin1String("group-title")).toString();

            const QStringView tvgName = attr(attrSection, QLatin1String("tvg-name"));
            if (pending.name.isEmpty() && !tvgName.isEmpty())
                pending.name = tvgName.toString();
            if (pending.epgChannelId.isEmpty() && !tvgName.isEmpty())
                pending.epgChannelId = tvgName.toString();

        } else if (hasPending && line.startsWith(QLatin1String("#EXTGRP:"), Qt::CaseInsensitive)) {
            const QString grp = line.mid(8).trimmed().toString();
            if (pending.categoryName.isEmpty() && !grp.isEmpty())
                pending.categoryName = grp;

        } else if (hasPending && line.startsWith(QLatin1String("#EXTVLCOPT:"), Qt::CaseInsensitive)) {
            const QStringView opt = line.mid(11).trimmed();
            if (opt.startsWith(QLatin1String("http-user-agent="), Qt::CaseInsensitive)) {
                pending.httpUserAgent = opt.mid(16).trimmed().toString();
            } else if (opt.startsWith(QLatin1String("http-referrer="), Qt::CaseInsensitive)) {
                pending.httpReferrer = opt.mid(14).trimmed().toString();
            }

        } else if (hasPending && !line.startsWith(QLatin1Char('#'))) {
            pending.streamUrl  = line.toString();
            pending.streamType = detectStreamType(pending.categoryName, pending.name, pending.streamUrl);
            res.channels.append(std::move(pending));
            hasPending = false;
        }
    }

    return res;
}
