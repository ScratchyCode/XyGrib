#include <QCryptographicHash>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <bzlib.h>
#include <cmath>

#include "EarCut.h"
#include "MapDataFiles.h"
#include "tst_mapdata.h"

namespace {

QByteArray bz2Compress (const QByteArray& data)
{
    unsigned int size = data.size () + data.size ()/100 + 700;
    QByteArray packed (size, Qt::Uninitialized);
    if (BZ2_bzBuffToBuffCompress (packed.data (), &size,
                const_cast<char*>(data.constData ()), data.size (), 9, 0, 0) != BZ_OK)
        return QByteArray ();
    packed.resize (size);
    return packed;
}

// Not a repeated pattern: every part of the packed file matters.
QByteArray sampleContents ()
{
    QByteArray data;
    quint32 x = 12345;
    for (int i = 0; i < 300000; i++) {
        x = x*1664525u + 1013904223u;
        data.append (char (x >> 24));
    }
    return data;
}

struct Sample
{
    QByteArray contents = sampleContents ();
    QByteArray packed = bz2Compress (contents);
    QByteArray digest = QCryptographicHash::hash
                            (packed, QCryptographicHash::Sha256).toHex ();
    MapDataFile file {"sample.b", packed.size (), contents.size (),
                      digest.constData (), 0};
};

double ringArea (const std::vector<double>& r)
{
    double a = 0;
    const size_t n = r.size ()/2;
    for (size_t i = 0, j = n-1; i < n; j = i++)
        a += r[2*j]*r[2*i+1] - r[2*i]*r[2*j+1];
    return std::fabs (a)/2;
}

double trianglesArea (const std::vector<double>& r, const std::vector<uint32_t>& t)
{
    double a = 0;
    for (size_t k = 0; k+2 < t.size (); k += 3) {
        const double *p = &r[2*t[k]], *q = &r[2*t[k+1]], *s = &r[2*t[k+2]];
        a += std::fabs ((q[0]-p[0])*(s[1]-p[1]) - (s[0]-p[0])*(q[1]-p[1]))/2;
    }
    return a;
}

} // namespace

//-------------------------------------------------------------------------------
void TestMapData::fileTableIsComplete ()
{
    QCOMPARE (mapDataFiles ().size (), size_t (10));
    static const QRegularExpression sha ("^[0-9a-f]{64}$");
    for (const MapDataFile& f : mapDataFiles ()) {
        QVERIFY2 (sha.match (f.sha256).hasMatch (), f.name);
        QVERIFY2 (f.packedSize > 0 && f.size > f.packedSize, f.name);
        QVERIFY2 (f.tier == 0 || f.tier == 1, f.name);
    }
}

void TestMapData::unpacksAGoodFile ()
{
    const Sample s;
    QString error;
    QCOMPARE (unpackMapDataFile (s.file, s.packed, &error), s.contents);
    QVERIFY (error.isEmpty ());
}

void TestMapData::refusesDamagedFiles_data ()
{
    QTest::addColumn<QByteArray> ("packed");
    const Sample s;
    QByteArray changed = s.packed;
    changed[changed.size ()/2] = char (changed[changed.size ()/2] ^ 1);

    QTest::newRow ("empty") << QByteArray ();
    QTest::newRow ("connection lost half way") << s.packed.left (s.packed.size ()/2);
    QTest::newRow ("last byte missing") << s.packed.chopped (1);
    QTest::newRow ("one bit changed") << changed;
    QTest::newRow ("web page instead of the file")
            << QByteArray ("<html>Service unavailable</html>");
    QTest::newRow ("another valid file") << bz2Compress ("another file");
}

void TestMapData::refusesDamagedFiles ()
{
    QFETCH (QByteArray, packed);
    const Sample s;
    QString error;
    QVERIFY (unpackMapDataFile (s.file, packed, &error).isEmpty ());
    QVERIFY (! error.isEmpty ());
}

void TestMapData::failedInstallKeepsTheOldFile ()
{
    QTemporaryDir dir;
    const QString path = dir.filePath ("maps/sample.b");
    QString error;
    QVERIFY2 (installMapDataFile (path, "old", &error), qPrintable (error));
    QVERIFY2 (installMapDataFile (path, "new contents", &error), qPrintable (error));
    QFile f (path);
    QVERIFY (f.open (QIODevice::ReadOnly));
    QCOMPARE (f.readAll (), QByteArray ("new contents"));

    // A directory cannot be made under a file.
    error.clear ();
    QVERIFY (! installMapDataFile (path + "/x.b", "data", &error));
    QVERIFY (! error.isEmpty ());
    QVERIFY (f.seek (0));
    QCOMPARE (f.readAll (), QByteArray ("new contents"));
}

//-------------------------------------------------------------------------------
void TestMapData::fillsTheWholeRing_data ()
{
    QTest::addColumn<QList<double>> ("ring");

    QTest::newRow ("square") << QList<double> {0,0, 4,0, 4,4, 0,4};
    QTest::newRow ("concave") << QList<double> {0,0, 6,0, 6,6, 3,1, 0,6};
    QTest::newRow ("closing point repeated")
            << QList<double> {0,0, 4,0, 4,4, 0,4, 0,0, 0,0, 0,0};
    QTest::newRow ("points on a straight side")
            << QList<double> {0,0, 1,0, 2,0, 4,0, 4,4, 4,2, 0,4};

    // Antarctica: a coast from 0 to 360 closed through the pole. The ring
    // ends with repeated points, which used to leave a slit at longitude 0.
    QList<double> antarctica;
    for (int lon = 0; lon <= 360; lon += 2)
        antarctica << lon << -70 + 5*std::sin (lon*0.21) + 2*std::sin (lon*1.3);
    antarctica << 360 << -90 << 0 << -90;
    antarctica << antarctica[0] << antarctica[1] << antarctica[0] << antarctica[1];
    QTest::newRow ("Antarctica") << antarctica;
}

void TestMapData::fillsTheWholeRing ()
{
    QFETCH (QList<double>, ring);
    const std::vector<double> r (ring.begin (), ring.end ());
    const std::vector<uint32_t> t = EarCut::clip (r);
    QVERIFY (! t.empty ());
    QCOMPARE (t.size () % 3, size_t (0));
    const double area = ringArea (r);
    QVERIFY2 (std::fabs (trianglesArea (r, t) - area) < 1e-6*area,
              qPrintable (QString ("filled %1 of %2")
                            .arg (trianglesArea (r, t)).arg (area)));
}

QTEST_GUILESS_MAIN (TestMapData)
