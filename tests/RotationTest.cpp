/* SPDX-FileCopyrightText: 2024 PaulSN88
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "Gui/RotatedCrop.h"
#include "Gui/Selection.h"
#include "Gui/SelectionEditor.h"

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
    void testOutsideSourceTransparent();
    void testGeometryHelpers();
    void testSelectionRotation();
    void testTrimBackground();
    void testStraightenContent();

private:
    // Синтетический «документ»: сетка + псевдотекст + цветные маркеры по углам rect.
    // scaleF — масштаб содержимого (dpr): 1 или 2; rect и angle — в логических координатах.
    static QImage makeSource(const QRectF &rect, qreal angleDeg = 0.0, int scaleF = 1);
};

// Заглушки методов SelectionEditor, на которые ссылаются Selection.cpp
// и moc_SelectionEditor.cpp (SelectionEditor.cpp в этот тест не линкуется).
qreal SelectionEditor::devicePixelRatio() const { return 1; }
int SelectionEditor::width() const { return 1920; }
int SelectionEditor::height() const { return 1080; }
Selection *SelectionEditor::selection() const { return nullptr; }
QRect SelectionEditor::screensRect() const { return QRect(); }
SelectionEditor::MouseLocation SelectionEditor::dragLocation() const { return MouseLocation::None; }
QRectF SelectionEditor::handlesRect() const { return QRectF(); }
QVariantList SelectionEditor::handlePoints() const { return {}; }
QPointF SelectionEditor::rotateHandlePosition() const { return QPointF(); }
bool SelectionEditor::magnifierAllowed() const { return false; }
QPointF SelectionEditor::mousePosition() const { return QPointF(); }
bool SelectionEditor::acceptSelection(ExportManager::Actions) { return false; }
void SelectionEditor::setScreenImages(const QVector<CanvasImage> &) {}
bool SelectionEditor::eventFilter(QObject *, QEvent *) { return false; }

// Фиктивный полный тип для ~unique_ptr: настоящий SelectionEditorPrivate
// определён в SelectionEditor.cpp, который сюда не входит.
class SelectionEditorPrivate {};
SelectionEditor::~SelectionEditor() = default;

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

void RotationTest::testOutsideSourceTransparent()
{
    // рамка, выходящая за край источника: uncovered-углы прозрачные, центр — нет
    const QRectF rect(1250, 900, 600, 400); // правый нижний угол за пределами 1600x1200
    QImage src = makeSource(rect, 30.0);
    const QImage out = RotatedCrop::cropRect(src, rect, 30.0, 1.0);
    QCOMPARE(out.size(), QSize(600, 400));
    QVERIFY2(out.pixelColor(out.width() - 3, out.height() - 3) == QColor(Qt::white),
             qPrintable(QStringLiteral("BR-угол должен быть белым, получен %1")
                        .arg(out.pixelColor(out.width() - 3, out.height() - 3).name())));
    QVERIFY(out.pixelColor(out.width() / 2, out.height() / 2).alpha() > 0);
}

void RotationTest::testGeometryHelpers()
{
    // normalizeAngle
    QCOMPARE(RotatedCrop::normalizeAngle(377.0), 17.0);
    QCOMPARE(RotatedCrop::normalizeAngle(-17.0), 343.0);
    QCOMPARE(RotatedCrop::normalizeAngle(0.0), 0.0);
    QCOMPARE(RotatedCrop::normalizeAngle(720.5), 0.5);

    // rotateAround: 90° по часовой (Y вниз): (1,0) -> (0,1)
    const QPointF r = RotatedCrop::rotateAround(QPointF(1, 0), QPointF(0, 0), 90);
    QVERIFY(qFuzzyIsNull(r.x()));
    QVERIFY(qFuzzyCompare(r.y(), 1.0));
    // центр — неподвижен: точка, вращаемая вокруг самой себя, не меняется
    const QPointF r2 = RotatedCrop::rotateAround(QPointF(1, 0), QPointF(1, 0), 45);
    QVERIFY(qFuzzyCompare(r2.x(), 1.0));
    QVERIFY(qFuzzyIsNull(r2.y()));

    // boundingBox: при 0° — та же рамка; при 90° — повёрнутые границы
    QCOMPARE(RotatedCrop::boundingBox(QRectF(0, 0, 100, 50), 0.0), QRectF(0, 0, 100, 50));
    const QRectF box = RotatedCrop::boundingBox(QRectF(0, 0, 100, 50), 90);
    QVERIFY(qAbs(box.left() - 25.0) < 1e-6 && qAbs(box.top() + 25.0) < 1e-6);
    QVERIFY(qAbs(box.width() - 50.0) < 1e-6 && qAbs(box.height() - 100.0) < 1e-6);

    // draggedRotation: схватили маркер сверху центра, увели вправо -> +90°
    const qreal a = RotatedCrop::draggedRotation(10.0, QPointF(0, 0), QPointF(0, -10), QPointF(10, 0));
    QVERIFY(qFuzzyCompare(a, 100.0));
    // обратно -> исходный угол
    const qreal b = RotatedCrop::draggedRotation(a, QPointF(0, 0), QPointF(10, 0), QPointF(0, -10));
    QVERIFY(qFuzzyCompare(b, 10.0));

    // annotationOffset: инварианты аффинного отображения векторов аннотаций
    const QSizeF s(100, 50);
    QVERIFY(RotatedCrop::annotationOffset(s, 0) == QPointF(0, 0));
    const QPointF k = RotatedCrop::annotationOffset(s, 90);
    QVERIFY2(qAbs(k.x() - 25.0) < 1e-6 && qAbs(k.y() - 75.0) < 1e-6,
             qPrintable(QStringLiteral("K=(%1,%2), ожидали (25,75)").arg(k.x()).arg(k.y())));
    // центр кропа -> центр результата
    const QPointF centerOut = RotatedCrop::rotateAround(QPointF(s.width() / 2, s.height() / 2), QPointF(0, 0), -90) + k;
    QVERIFY(qAbs(centerOut.x() - 50.0) < 1e-6 && qAbs(centerOut.y() - 25.0) < 1e-6);
}

void RotationTest::testSelectionRotation()
{
    Selection sel(nullptr);
    sel.setRect(0, 0, 100, 50);

    // нормализация при записи
    sel.setRotation(377);
    QVERIFY(qFuzzyCompare(sel.rotation(), 17.0));
    sel.setRotation(-17);
    QVERIFY(qFuzzyCompare(sel.rotation(), 343.0));

    // углы при 90°: TL(75,−25), TR(75,75), BR(25,75), BL(25,−25)
    sel.setRotation(90);
    const QVector<QPointF> c = sel.corners();
    QCOMPARE(c.size(), 4);
    const qreal expected[4][2] = {{75, -25}, {75, 75}, {25, 75}, {25, -25}};
    for (int i = 0; i < 4; ++i) {
        QVERIFY2(qFuzzyCompare(c[i].x(), expected[i][0]) && qFuzzyCompare(c[i].y(), expected[i][1]),
                 qPrintable(QStringLiteral("угол %1: (%2,%3)").arg(i).arg(c[i].x()).arg(c[i].y())));
    }

    // contains: точка внутри повёрнутой рамки, но вне прямой -> true; вне -> false
    QVERIFY(sel.contains(QPointF(70, -10)));  // внутри повёрнутого
    QVERIFY(!sel.contains(QPointF(10, -10))); // вне прямой рамки и повёрнутой
    QVERIFY(sel.contains(QPointF(50, 25)));   // центр

    // при 0° contains — штатный
    sel.setRotation(0);
    QVERIFY(sel.contains(QPointF(50, 25)));
    QVERIFY(!sel.contains(QPointF(150, 25)));
}

void RotationTest::testTrimBackground()
{
    // тёмный фон со светлым документом внутри — клинья должны отрезаться
    QImage img(200, 100, QImage::Format_ARGB32);
    img.fill(qRgb(30, 28, 26));
    QPainter p(&img);
    p.fillRect(QRect(40, 20, 120, 60), Qt::white);
    p.end();
    QPoint off;
    const QImage out = RotatedCrop::trimBackground(img, &off);
    QVERIFY2(qAbs(out.width() - 120) <= 4 && qAbs(out.height() - 60) <= 4,
             qPrintable(QStringLiteral("размер после обрезки %1x%2").arg(out.width()).arg(out.height())));
    QVERIFY2(off.x() >= 36 && off.x() <= 44 && off.y() >= 16 && off.y() <= 24,
             qPrintable(QStringLiteral("offset (%1,%2)").arg(off.x()).arg(off.y())));
    // однотонный кроп (контента нет) — без изменений
    QImage plain(80, 60, QImage::Format_ARGB32);
    plain.fill(Qt::white);
    QPoint off2;
    const QImage out2 = RotatedCrop::trimBackground(plain, &off2);
    QCOMPARE(out2.size(), plain.size());
    QVERIFY(off2.isNull());
}

void RotationTest::testStraightenContent()
{
    // повёрнутый светлый лист на тёмном фоне: straighten + trim = ровный лист
    QImage img(200, 140, QImage::Format_ARGB32);
    img.fill(qRgb(30, 28, 26));
    QPainter p(&img);
    p.translate(100, 70);
    p.rotate(10);
    p.fillRect(QRect(-60, -30, 120, 60), Qt::white);
    p.end();
    QPoint off;
    const QImage trimmed = RotatedCrop::trimBackground(RotatedCrop::straightenContent(img), &off);
    QVERIFY2(qAbs(trimmed.width() - 120) <= 5 && qAbs(trimmed.height() - 60) <= 5,
             qPrintable(QStringLiteral("после выравнивания %1x%2").arg(trimmed.width()).arg(trimmed.height())));
    // без наклона straighten не трогает
    QImage flat(120, 60, QImage::Format_ARGB32);
    flat.fill(Qt::white);
    const QImage same = RotatedCrop::straightenContent(flat);
    QCOMPARE(same.size(), flat.size());
}

QTEST_MAIN(RotationTest)
#include "RotationTest.moc"