#pragma once

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QUrl>

namespace Security {

// Accept only http:// and https:// URLs for remote network requests.
inline bool isSafeHttpUrl(const QString &url)
{
    const QString s = url.trimmed();
    return s.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
        || s.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive);
}

// Detect whether a user-supplied M3U location is a local file (file:// URL or filesystem path).
// If true and resolvedPath != nullptr, writes the local filesystem path.
inline bool isLocalM3UPath(const QString &urlOrPath, QString *resolvedPath = nullptr)
{
    const QString trimmed = urlOrPath.trimmed();
    if (trimmed.isEmpty())
        return false;

    if (trimmed.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        const QUrl u(trimmed);
        if (u.isLocalFile()) {
            if (resolvedPath) *resolvedPath = u.toLocalFile();
            return true;
        }
        return false;
    }

    // Reject other URL schemes (ftp://, rtsp://, etc.)
    static const QRegularExpression kSchemeRe(QStringLiteral("^[a-zA-Z][a-zA-Z0-9+.-]*://"));
    if (kSchemeRe.match(trimmed).hasMatch())
        return false;

    // Treat absolute/relative path on disk (or ~/...) as local path
    QString candidate = trimmed;
    if (candidate.startsWith(QStringLiteral("~/")))
        candidate = QDir::homePath() + candidate.mid(1);
    if (QFileInfo::exists(candidate)) {
        if (resolvedPath) *resolvedPath = QFileInfo(candidate).absoluteFilePath();
        return true;
    }
    return false;
}

// Single source of truth for safe mpv properties users may override via Extra MPV Args.
// Dangerous ones (stream-record, screenshot-dir, config, script, etc.) are excluded.
inline bool isSafeMpvProperty(const QString &name)
{
    static const QSet<QString> kAllowed = {
        QStringLiteral("hwdec"),
        QStringLiteral("deband"),
        QStringLiteral("scale"),
        QStringLiteral("cscale"),
        QStringLiteral("dscale"),
        QStringLiteral("dither-depth"),
        QStringLiteral("correct-downscaling"),
        QStringLiteral("linear-downscaling"),
        QStringLiteral("sigmoid-upscaling"),
        QStringLiteral("interpolation"),
        QStringLiteral("video-sync"),
        QStringLiteral("framedrop"),
        QStringLiteral("audio-channels"),
        QStringLiteral("demuxer-max-bytes"),
        QStringLiteral("cache"),
        QStringLiteral("cache-secs"),
        QStringLiteral("network-timeout"),
        QStringLiteral("volume-max"),
        QStringLiteral("af"),
        QStringLiteral("vf"),
        QStringLiteral("deinterlace"),
        QStringLiteral("blend-subtitles"),
        QStringLiteral("sub-scale"),
        QStringLiteral("sub-bold"),
        QStringLiteral("sub-font"),
        QStringLiteral("sub-color"),
    };
    return kAllowed.contains(name);
}

// Verify that `dirPath` (resolving symlinks on its deepest existing ancestor) lies
// strictly inside the user's home directory, preventing sibling-prefix bypasses
// such as /Users/kerem_evil matching /Users/kerem.
inline bool isPathWithinHome(const QString &dirPath)
{
    if (dirPath.trimmed().isEmpty())
        return false;

    const QString homeCanon = QFileInfo(QDir::homePath()).canonicalFilePath();
    if (homeCanon.isEmpty())
        return false;

    // Walk up until we find an existing directory whose canonical path can be resolved
    QString clean = QDir::cleanPath(QDir(dirPath).absolutePath());
    QStringList tail;
    QFileInfo fi(clean);
    while (!fi.exists()) {
        const QString parent = fi.dir().absolutePath();
        if (parent == fi.filePath())
            return false;
        tail.prepend(fi.fileName());
        fi = QFileInfo(parent);
    }

    QString resolved = fi.canonicalFilePath();
    if (resolved.isEmpty())
        return false;
    for (const QString &seg : tail)
        resolved = QDir::cleanPath(resolved + QLatin1Char('/') + seg);

    if (resolved == homeCanon)
        return true;

    const QString homeWithSlash = homeCanon.endsWith(QLatin1Char('/'))
        ? homeCanon
        : homeCanon + QLatin1Char('/');
    return resolved.startsWith(homeWithSlash);
}

// Mask credentials embedded in stream URLs before showing them in UI dialogs or logs.
inline QString maskCredentialsInUrl(const QString &rawUrl)
{
    if (rawUrl.isEmpty())
        return rawUrl;

    QUrl u(rawUrl);
    if (!u.isValid())
        return rawUrl;

    // Mask userinfo (http://user:pass@host/...)
    if (!u.userName().isEmpty())
        u.setUserName(QStringLiteral("***"));
    if (!u.password().isEmpty())
        u.setPassword(QStringLiteral("***"));

    // Mask Xtream path segments: /(live|movie|series)/<user>/<pass>/<id>...
    QString path = u.path();
    static const QRegularExpression kXtreamPathRe(
        QStringLiteral("^/(live|movie|series)/([^/]+)/([^/]+)(/.*)?$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = kXtreamPathRe.match(path);
    if (m.hasMatch()) {
        path = QStringLiteral("/%1/***/***%2").arg(m.captured(1), m.captured(4));
        u.setPath(path);
    }

    // Mask username/password query params if present
    QString result = u.toString();
    static const QRegularExpression kQueryCredRe(
        QStringLiteral("([?&](?:username|password|user|pass|token)=)([^&]+)"),
        QRegularExpression::CaseInsensitiveOption);
    result.replace(kQueryCredRe, QStringLiteral("\\1***"));
    return result;
}

} // namespace Security
