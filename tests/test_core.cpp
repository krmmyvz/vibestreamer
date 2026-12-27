#include <QtTest>

#include "config.h"
#include "epgmanager.h"
#include "fuzzyproxymodel.h"
#include "m3uparser.h"
#include "security.h"
#include "sorting.h"

#include <QDir>
#include <QFile>
#include <QStandardItemModel>
#include <QTemporaryDir>

#include <zlib.h>

static QByteArray gzipCompress(const QByteArray &raw)
{
    z_stream strm{};
    if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return {};
    strm.next_in  = reinterpret_cast<Bytef *>(const_cast<char *>(raw.data()));
    strm.avail_in = static_cast<uInt>(raw.size());

    QByteArray out;
    char buf[4096];
    int ret = Z_OK;
    do {
        strm.next_out  = reinterpret_cast<Bytef *>(buf);
        strm.avail_out = sizeof(buf);
        ret = deflate(&strm, Z_FINISH);
        out.append(buf, static_cast<int>(sizeof(buf) - strm.avail_out));
    } while (ret == Z_OK);
    deflateEnd(&strm);
    return out;
}

class CoreTests : public QObject {
    Q_OBJECT

private slots:
    void testM3UQuotedCommaAndDirectives()
    {
        const QString m3u = QStringLiteral(
            "#EXTM3U url-tvg=\"https://example.com/epg.xml.gz\"\n"
            "#EXTINF:-1 tvg-id=\"ch1\" tvg-name=\"Ch1\" tvg-logo=\"https://img/1.png\" group-title=\"News, Sports\",TRT 1 HD\n"
            "#EXTVLCOPT:http-user-agent=CustomUA/1.0\n"
            "#EXTVLCOPT:http-referrer=https://ref.example.com/\n"
            "https://stream.example.com/live/1.m3u8\n"
            "#EXTINF:-1 tvg-id=\"ch2\",Cinema Classic\n"
            "#EXTGRP:Movies\n"
            "https://stream.example.com/movie/42.mp4\n"
            "#EXTINF:-1 group-title=\"Drama\",Show Name S01E02\n"
            "https://stream.example.com/series/99.mkv\n"
        );

        const auto res = M3UParser::parse(m3u, QStringLiteral("src1"));
        QCOMPARE(res.epgUrl, QStringLiteral("https://example.com/epg.xml.gz"));
        QCOMPARE(res.channels.size(), 3);

        // Comma inside group-title="News, Sports" must NOT break channel title!
        QCOMPARE(res.channels[0].name, QStringLiteral("TRT 1 HD"));
        QCOMPARE(res.channels[0].categoryName, QStringLiteral("News, Sports"));
        QCOMPARE(res.channels[0].httpUserAgent, QStringLiteral("CustomUA/1.0"));
        QCOMPARE(res.channels[0].httpReferrer, QStringLiteral("https://ref.example.com/"));
        QCOMPARE(res.channels[0].streamType, StreamType::Live);

        // #EXTGRP fallback + VOD detection
        QCOMPARE(res.channels[1].categoryName, QStringLiteral("Movies"));
        QCOMPARE(res.channels[1].streamType, StreamType::VOD);

        // S01E02 Series detection
        QCOMPARE(res.channels[2].streamType, StreamType::Series);
    }

    void testEpgTimeAndPruningAndZipBombGuard()
    {
        // +0300 and +03:00 and Z must parse identically for UTC equivalent
        const qint64 t1 = EpgManager::parseXmltvTime(QStringLiteral("20260501150000 +0300"));
        const qint64 t2 = EpgManager::parseXmltvTime(QStringLiteral("20260501150000 +03:00"));
        const qint64 t3 = EpgManager::parseXmltvTime(QStringLiteral("20260501120000 Z"));
        QCOMPARE(t1, t2);
        QCOMPARE(t1, t3);

        // Expired program pruning
        const QByteArray xml =
            "<tv>"
            "<channel id=\"c1\"><display-name>Channel One</display-name></channel>"
            "<programme channel=\"c1\" start=\"20200101100000 +0000\" stop=\"20200101110000 +0000\"><title>Old</title></programme>"
            "<programme channel=\"c1\" start=\"20300101100000 +0000\" stop=\"20300101110000 +0000\"><title>Future</title></programme>"
            "</tv>";
        const qint64 cutoff = EpgManager::parseXmltvTime(QStringLiteral("20250101000000 +0000"));
        const auto parsed = EpgManager::parseXmltv(xml, cutoff);
        QCOMPARE(parsed.data.value(QStringLiteral("c1")).size(), 1);
        QCOMPARE(parsed.data.value(QStringLiteral("c1")).first().title, QStringLiteral("Future"));

        // Zip-bomb decompression limit guard
        const QByteArray payload(100000, 'A');
        const QByteArray gz = gzipCompress(payload);
        bool ok = true;
        const QByteArray okOut = EpgManager::gzipDecompress(gz, 200000, &ok);
        QVERIFY(ok);
        QCOMPARE(okOut.size(), payload.size());

        bool bombOk = true;
        const QByteArray bombOut = EpgManager::gzipDecompress(gz, 1024, &bombOk);
        QVERIFY(!bombOk);
        QVERIFY(bombOut.isEmpty());
    }

    void testSecurityHelpers()
    {
        QVERIFY(Security::isSafeHttpUrl(QStringLiteral("https://example.com/a.m3u")));
        QVERIFY(Security::isSafeHttpUrl(QStringLiteral("http://127.0.0.1:8080")));
        QVERIFY(!Security::isSafeHttpUrl(QStringLiteral("file:///etc/passwd")));
        QVERIFY(!Security::isSafeHttpUrl(QStringLiteral("ftp://example.com")));

        // Local M3U detection
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString filePath = tmp.filePath(QStringLiteral("list.m3u"));
        QFile f(filePath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#EXTM3U\n");
        f.close();

        QString resolved;
        QVERIFY(Security::isLocalM3UPath(QUrl::fromLocalFile(filePath).toString(), &resolved));
        QCOMPARE(resolved, filePath);
        QVERIFY(Security::isLocalM3UPath(filePath, &resolved));
        QVERIFY(!Security::isLocalM3UPath(QStringLiteral("https://example.com/a.m3u")));

        // MPV property whitelist
        QVERIFY(Security::isSafeMpvProperty(QStringLiteral("hwdec")));
        QVERIFY(!Security::isSafeMpvProperty(QStringLiteral("stream-record")));
        QVERIFY(!Security::isSafeMpvProperty(QStringLiteral("script")));

        // Home directory prefix bypass check
        const QString home = QDir::homePath();
        QVERIFY(Security::isPathWithinHome(home + QStringLiteral("/Movies")));
        QVERIFY(!Security::isPathWithinHome(home + QStringLiteral("_evil/dir")));
        QVERIFY(!Security::isPathWithinHome(QStringLiteral("/etc")));

        // Credential masking
        const QString maskedXtream = Security::maskCredentialsInUrl(
            QStringLiteral("http://tv.example.com:8080/live/alice/secret123/456.ts"));
        QVERIFY(!maskedXtream.contains(QStringLiteral("alice")));
        QVERIFY(!maskedXtream.contains(QStringLiteral("secret123")));
        QVERIFY(maskedXtream.contains(QStringLiteral("/live/***/***/456.ts")));

        const QString maskedQuery = Security::maskCredentialsInUrl(
            QStringLiteral("https://tv.example.com/xmltv.php?username=bob&password=pw!"));
        QVERIFY(!maskedQuery.contains(QStringLiteral("bob")));
        QVERIFY(!maskedQuery.contains(QStringLiteral("pw!")));
    }

    void testLocaleAwareSorting()
    {
        QCOMPARE(Sorting::sortKey(QStringLiteral("01. BBC News")), QStringLiteral("BBC News"));
        QCOMPARE(Sorting::sortKey(QStringLiteral("1033 - CNN")), QStringLiteral("CNN"));
        QCOMPARE(Sorting::sortKey(QStringLiteral("⭐ Spor")), QStringLiteral("Spor"));

        QList<Category> cats = {
            {QStringLiteral("1"), QStringLiteral("Zebra"),     StreamType::Live, {}, 0},
            {QStringLiteral("2"), QStringLiteral("01. Alpha"), StreamType::Live, {}, 0},
            {QStringLiteral("3"), QStringLiteral("Beta"),      StreamType::Live, {}, 0},
        };

        // Provider order leaves untouched
        QList<Category> providerCopy = cats;
        Sorting::sortCategories(providerCopy, SortOrder::Provider, QStringLiteral("en"));
        QCOMPARE(providerCopy[0].id, QStringLiteral("1"));
        QCOMPARE(providerCopy[1].id, QStringLiteral("2"));

        // A-Z ignores leading numeric prefix "01. "
        QList<Category> ascCopy = cats;
        Sorting::sortCategories(ascCopy, SortOrder::NameAsc, QStringLiteral("en"));
        QCOMPARE(ascCopy[0].name, QStringLiteral("01. Alpha"));
        QCOMPARE(ascCopy[1].name, QStringLiteral("Beta"));
        QCOMPARE(ascCopy[2].name, QStringLiteral("Zebra"));

        // Z-A
        QList<Category> descCopy = cats;
        Sorting::sortCategories(descCopy, SortOrder::NameDesc, QStringLiteral("en"));
        QCOMPARE(descCopy[0].name, QStringLiteral("Zebra"));
        QCOMPARE(descCopy[2].name, QStringLiteral("01. Alpha"));
    }

    void testConfigPersistenceAndCredentialFreeFavorites()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString cfgPath = tmp.filePath(QStringLiteral("config.json"));

        {
            Config cfg(cfgPath);
            QCOMPARE(cfg.shortcuts.value(QStringLiteral("refresh_playlist")), QStringLiteral("F5"));

            Source s;
            s.name = QStringLiteral("Demo");
            s.sourceType = SourceType::Xtream;
            s.serverUrl = QStringLiteral("http://example.com");
            s.categorySortOrder = SortOrder::NameAsc;
            s.channelSortOrder  = SortOrder::NameDesc;
            s.lastUpdated = 1700000000;
            cfg.addSource(s);

            const QString secretUrl = QStringLiteral("http://tv.example.com/live/myuser/mypass/77.ts");
            QVERIFY(cfg.toggleFavorite(secretUrl));
            QVERIFY(cfg.isFavorite(secretUrl));
            cfg.flushSave();
        }

        // Verify raw config.json does NOT contain plaintext stream credentials in favorites
        QFile rawFile(cfgPath);
        QVERIFY(rawFile.open(QIODevice::ReadOnly));
        const QByteArray jsonBytes = rawFile.readAll();
        QVERIFY(!jsonBytes.contains("myuser/mypass"));
        QVERIFY(jsonBytes.contains("sha256:"));

        // Reload and verify all new fields round-trip
        Config reloaded(cfgPath);
        QCOMPARE(reloaded.sources.size(), 1);
        QCOMPARE(reloaded.sources[0].categorySortOrder, SortOrder::NameAsc);
        QCOMPARE(reloaded.sources[0].channelSortOrder, SortOrder::NameDesc);
        QCOMPARE(reloaded.sources[0].lastUpdated, qint64(1700000000));
        QVERIFY(reloaded.isFavorite(QStringLiteral("http://tv.example.com/live/myuser/mypass/77.ts")));
    }

    void testFuzzyProxyModel()
    {
        QStandardItemModel src;
        auto *i1 = new QStandardItem(QStringLiteral("1033. BBC World News"));
        i1->setData(QStringLiteral("BBC World News"), Qt::UserRole + 1);
        auto *i2 = new QStandardItem(QStringLiteral("1034. TRT Haber"));
        i2->setData(QStringLiteral("TRT Haber"), Qt::UserRole + 1);
        src.appendRow(i1);
        src.appendRow(i2);

        FuzzyProxyModel proxy;
        proxy.setMatchRole(Qt::UserRole + 1);
        proxy.setSourceModel(&src);

        proxy.setFuzzyPattern(QStringLiteral("BWN"));
        QCOMPARE(proxy.rowCount(), 1);
        QCOMPARE(proxy.data(proxy.index(0, 0), Qt::UserRole + 1).toString(),
                 QStringLiteral("BBC World News"));

        // Must NOT match channel number "1033" when matching on ChannelNameRole
        proxy.setFuzzyPattern(QStringLiteral("1033"));
        QCOMPARE(proxy.rowCount(), 0);
    }
};

QTEST_MAIN(CoreTests)
#include "test_core.moc"
