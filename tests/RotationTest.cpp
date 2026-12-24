/* SPDX-FileCopyrightText: 2024 PaulSN88
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "Gui/RotatedCrop.h"

#include <QColor>
#include <QPainter>
#include <QtTest>

class RotationTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testOutputSize();
    void testZeroAngleMatchesPlainCopy();
    void testCornerMarkersAndAngles();
    void testAngleNormalization();
    void testDevicePixelRatio2();
    void testEmptyRect();

private:
    // Синтетический «документ»: сетка + псевдотекст + цветные маркеры по углам rect.
    // scaleF — масштаб содержимого (dpr): 1 или 2; rect и angle — в логических координатах.
    static QImage makeSource(const QRectF &rect, qreal angleDeg = 0.0, int scaleF = 1);
};

QImage RotationTest::makeSource(const QRectF &rect, qreal angleDeg, int scaleF)
{
    const int W = 1600 * scaleF, H = 1200 * scaleF;
    QImage img(W, H, QImage::Format_ARGB32);
    img.setDevicePixelRatio(scaleF);
    img.fill(Qt::white);
    QPainter p(&img);

    // сетка 40 лог. px (painter рисует в логических координатах при заданном dpr)
    const int LW = 1600, LH = 1200;
    p.setPen(QColor(200, 200, 200));
    for (int x = 0; x <= LW; x += 40) p.drawLine(x, 0, x, LH);
    for (int y = 0; y <= LH; y += 40) p.drawLine(0, y, LW, y);

    // псевдотекст: строки мелких «букв» (чёрные прямоугольники 8x14)
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    for (int y = 60; y < LH - 60; y += 28) {
        int x = 60;
        int seed = y * 31 + 7;
        while (x < LW - 80) {
            seed = (seed * 1103515245 + 12345) & 0x7fffffff;
            const int w = 6 + (seed % 3) * 4; // 6/10/14 — разные «ширины букв»
            p.drawRect(x, y, w, 14);
            x += w + 4;
        }
    }

    // маркеры по углам выделения (ровно в вершинах повёрнутого rect)
    const qreal s = 24; // половина стороны маркера
    struct M { Qt::Corner c; QColor col; };
    const M marks[] = {
        {Qt::TopLeftCorner,     QColor(255, 40, 40)},
        {Qt::TopRightCorner,    QColor(40, 200, 40)},
        {Qt::BottomRightCorner, QColor(40, 80, 255)},
        {Qt::BottomLeftCorner,  QColor(255, 200, 0)},
    };
    for (const M &m : marks) {
        QPointF local;
        switch (m.c) {
        case Qt::TopLeftCorner:     local = {rect.left(), rect.top()}; break;
        case Qt::TopRightCorner:    local = {rect.right(), rect.top()}; break;
        case Qt::BottomRightCorner: local = {rect.right(), rect.bottom()}; break;
        default:                    local = {rect.left(), rect.bottom()}; break;
        }
        // поворот вокруг центра rect — как у рамки выделения
        const QPointF c = rect.center();
        const qreal a = qDegreesToRadians(angleDeg);
        const QPointF r = c + QPointF(std::cos(a) * (local.x() - c.x()) - std::sin(a) * (local.y() - c.y()),
                               std::sin(a) * (local.x() - c.x()) + std::cos(a) * (local.y() - c.y()));
        p.setBrush(m.col);
        p.drawRect(QRectF(r.x() - s, r.y() - s, 2 * s, 2 * s));
    }
    p.end();
    return img;
}

void RotationTest::testOutputSize()
{
    const QRectF rect(100, 80, 600, 400);
    const QImage src = makeSource(rect);
    for (qreal dpr : {1.0, 1.5, 2.0}) {
        for (qreal angle : {0.0, 17.0, -30.0, 90.0, 180.0, 359.5}) {
            const QImage out = RotatedCrop::cropRect(src, rect, angle, dpr);
            QCOMPARE(out.size(), QSize(std::lround(600 * dpr), std::lround(400 * dpr)));
            QCOMPARE(out.devicePixelRatio(), dpr);
        }
    }
}

void RotationTest::testZeroAngleMatchesPlainCopy()
{
    const QRectF rect(120, 90, 500, 300);
    QImage src = makeSource(rect);
    src.setDevicePixelRatio(2);
    const QRect plain(std::lround(rect.x() * 2), std::lround(rect.y() * 2),
                      std::lround(rect.width() * 2), std::lround(rect.height() * 2));
    const QImage expected = src.copy(plain);
    QImage expectedImg = expected;
    expectedImg.setDevicePixelRatio(2);

    const QImage out = RotatedCrop::cropRect(src, rect, 0.0, 2.0);
    QCOMPARE(out.size(), expectedImg.size());
    // тождественное преобразование: посемплировать должно совпадать
    int diff = 0;
    for (int y = 0; y < out.height(); y += 7) {
        for (int x = 0; x < out.width(); x += 7) {
            if (out.pixelColor(x, y) != expectedImg.pixelColor(x, y)) diff++;
        }
    }
    QVERIFY2(diff == 0, qPrintable(QStringLiteral("%1 отличных пикселей при 0°").arg(diff)));
}

void RotationTest::testCornerMarkersAndAngles()
{
    const QRectF rect(500, 400, 600, 400);
    for (qreal angle : {0.0, 17.0, -30.0, 90.0, 180.0, 270.0}) {
        QImage src = makeSource(rect, angle);
        const QImage out = RotatedCrop::cropRect(src, rect, angle, 1.0);
        QVERIFY(!out.isNull());

        // доминирующий цвет вблизи каждого угла результата
        auto dominant = [&out](int x, int y) { return out.pixelColor(x, y); };
        const QColor tl = dominant(5, 5);
        const QColor tr = dominant(out.width() - 6, 5);
        const QColor br = dominant(out.width() - 6, out.height() - 6);
        const QColor bl = dominant(5, out.height() - 6);
        // маркеры: TL красный, TR зелёный, BR синий, BL жёлтый
        QVERIFY2(tl.red() > tl.blue() + 60, qPrintable(QStringLiteral("angle %1: TL не красный %2").arg(angle).arg(tl.name())));
        QVERIFY2(tr.green() > tr.red() + 60 && tr.green() > tr.blue() + 60, qPrintable(QStringLiteral("angle %1: TR не зелёный %2").arg(angle).arg(tr.name())));
        QVERIFY2(br.blue() > br.red() + 60 && br.blue() > br.green() + 40, qPrintable(QStringLiteral("angle %1: BR не синий %2").arg(angle).arg(br.name())));
        QVERIFY2(bl.red() > bl.blue() + 60 && bl.green() > bl.blue() + 60, qPrintable(QStringLiteral("angle %1: BL не жёлтый %2").arg(angle).arg(bl.name())));
    }
}

void RotationTest::testAngleNormalization()
{
    const QRectF rect(500, 400, 600, 400);
    QImage src = makeSource(rect, 17.0);
    const QImage a = RotatedCrop::cropRect(src, rect, 17.0, 1.0);
    const QImage b = RotatedCrop::cropRect(src, rect, 377.0, 1.0);  // 377 = 17 + 360
    const QImage c = RotatedCrop::cropRect(src, rect, -343.0, 1.0); // -343 = 17 - 360
    QCOMPARE(a, b);
    QCOMPARE(a, c);
}

void RotationTest::testDevicePixelRatio2()
{
    const QRectF rect(300, 250, 600, 400);
    QImage src = makeSource(rect, 17.0, 2);
    const QImage out = RotatedCrop::cropRect(src, rect, 17.0, 2.0);
    QCOMPARE(out.size(), QSize(1200, 800));
    const QColor tl = out.pixelColor(6, 6);
    QVERIFY2(tl.red() > tl.blue() + 60, qPrintable(QStringLiteral("dpr2: TL не красный %1").arg(tl.name())));
}

void RotationTest::testEmptyRect()
{
    QImage src = makeSource(QRectF(500, 400, 600, 400));
    QVERIFY(RotatedCrop::cropRect(src, QRectF(), 10, 1).isNull());
    QVERIFY(RotatedCrop::cropRect(src, QRectF(0, 0, -5, 10), 10, 1).isNull());
    QVERIFY(RotatedCrop::cropRect(QImage(), QRectF(0, 0, 10, 10), 10, 1).isNull());
}

QTEST_MAIN(RotationTest)
#include "RotationTest.moc"