#pragma once
#include "models.h"
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <memory>

class QTimer;

class Config {
public:
    explicit Config(const QString &overridePath = QString());
    ~Config();

    void addSource(Source source);
    void removeSource(const QString &sourceId);
    void updateSource(const Source &source);
    Source *getSource(const QString &sourceId);

    // save() uses a real trailing-edge 300 ms debounce timer when a Qt event loop exists,
    // and flushes synchronously in ~Config() if dirty. Use flushSave() for immediate writes.
    void save();
    void flushSave();

    // Credential-free favorite keys (SHA-256 hash of streamUrl, while remaining
    // backward-compatible with legacy plaintext streamUrl entries on read).
    static QString favoriteKey(const QString &streamUrl);
    bool toggleFavorite(const QString &streamUrl);
    bool isFavorite(const QString &streamUrl) const;

    // Persisted state
    QList<Source> sources;
    QStringList   favorites;
    QString       lastSourceId;
    QString       lastChannelId;       // replaces lastChannelUrl — no credentials stored
    QString       lastChannelSourceId;
    QString       lastChannelUrl;      // legacy read-only; not written to disk anymore
    QString       lastCategoryId;
    int           lastStreamType = 0;  // 0=Live 1=VOD 2=Series
    int           viewMode       = 0;  // 0=List 1=Grid
    QStringList   searchHistory;
    QMap<QString, QString> shortcuts;
    int           volume        = 100;
    bool          statePersistence = true;
    int           windowWidth   = 1280;
    int           windowHeight  = 720;
    bool          showEpg       = true;
    bool          minimizeToTray = false;
    QString       language      = QStringLiteral("en");
    QString       recordPath;
    int           themeMode     = 0; // 0: Dark, 1: Light
    QString       accentColor   = QStringLiteral("#BB86FC");

    QString       mpvHwDecode   = QStringLiteral("auto-safe");
    QString       mpvExtraArgs;

private:
    void load();
    void doSave();
    QString configFilePath() const;

    QString m_overridePath;
    QSet<QString> m_favoriteSet;
    bool m_dirty = false;
    std::unique_ptr<QTimer> m_saveTimer;
};
