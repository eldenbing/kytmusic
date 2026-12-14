#include "cache/ArtworkCache.h"

#include <QImage>
#include <QTemporaryFile>
#include <QTest>

using namespace KytMusic;

class TestArtworkCache : public QObject
{
    Q_OBJECT

private slots:
    void testDecodeScaledImageDownscalesLargePngWithoutUpscalingSmall()
    {
        QTemporaryFile largeFile(QStringLiteral("kytmusic_large_XXXXXX.png"));
        QVERIFY(largeFile.open());
        QImage large(800, 800, QImage::Format_RGBA8888);
        large.fill(Qt::darkCyan);
        QVERIFY(large.save(&largeFile, "PNG"));
        largeFile.close();

        const QImage downscaled = ArtworkCache::decodeScaledImage(largeFile.fileName(), QSize(128, 128));
        QVERIFY(!downscaled.isNull());
        QCOMPARE(downscaled.size(), QSize(128, 128));

        QTemporaryFile smallFile(QStringLiteral("kytmusic_small_XXXXXX.png"));
        QVERIFY(smallFile.open());
        QImage small(48, 48, QImage::Format_RGBA8888);
        small.fill(Qt::darkMagenta);
        QVERIFY(small.save(&smallFile, "PNG"));
        smallFile.close();

        const QImage notUpscaled = ArtworkCache::decodeScaledImage(smallFile.fileName(), QSize(128, 128));
        QVERIFY(!notUpscaled.isNull());
        QCOMPARE(notUpscaled.size(), QSize(48, 48));
    }

    void testUpgradeArtworkUrlTiers()
    {
        const QString small = QStringLiteral("https://lh3.googleusercontent.com/abc123=w120-h120-l90-rj");
        QCOMPARE(ArtworkCache::upgradeArtworkUrl(small, 180),
                 QStringLiteral("https://lh3.googleusercontent.com/abc123=w180-h180-l90-rj"));
        QCOMPARE(ArtworkCache::upgradeArtworkUrl(small, 320),
                 QStringLiteral("https://lh3.googleusercontent.com/abc123=w320-h320-l90-rj"));
        QCOMPARE(ArtworkCache::upgradeArtworkUrl(small, 544),
                 QStringLiteral("https://lh3.googleusercontent.com/abc123=w544-h544-l90-rj"));
        QCOMPARE(ArtworkCache::upgradeArtworkUrl(small, 800),
                 QStringLiteral("https://lh3.googleusercontent.com/abc123=w800-h800-l90-rj"));
        QCOMPARE(ArtworkCache::upgradeArtworkUrl(small, 1200),
                 QStringLiteral("https://lh3.googleusercontent.com/abc123=w1200-h1200-l90-rj"));

        const QString alreadyLarge = QStringLiteral("https://lh3.googleusercontent.com/abc123=w544-h544-l90-rj");
        QCOMPARE(ArtworkCache::upgradeArtworkUrl(alreadyLarge, 320), alreadyLarge);

        const QString nonGoogle = QStringLiteral("https://i.ytimg.com/vi/abc123/hqdefault.jpg");
        QCOMPARE(ArtworkCache::upgradeArtworkUrl(nonGoogle, 1200), nonGoogle);
    }
};

QTEST_MAIN(TestArtworkCache)
#include "test_artwork_cache.moc"
