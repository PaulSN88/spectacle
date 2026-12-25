/* SPDX-FileCopyrightText: 2024 PaulSN88
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include <QImage>
#include <QPainter>
#include <QPoint>
#include <QRectF>
#include <QTransform>
#include <QVector>

#include <QtMath>
#include <cmath>

/**
 * Вырезка повёрнутой прямоугольной области из снимка экрана.
 *
 * coordSystem: `rect` задаётся в логических координатах источника (той же,
 * в которой работает Selection), `angleDeg` — поворот рамки в градусах
 * (знак как у QTransform::rotate: положительный — по часовой стрелке).
 *
 * Результат — горизонтальное изображение размером rect.size() * dpr,
 * получаемое ОДНИМ ресемплингом: мировой трансформацией QPainter'а
 * отображаются пиксели результата в пиксели исходника.
 */
namespace RotatedCrop {

// Нормализация угла в [0, 360).
inline qreal normalizeAngle(qreal degrees)
{
    qreal d = std::fmod(degrees, 360.0);
    if (d < 0) {
        d += 360.0;
    }
    return d;
}

// Поворот точки вокруг центра на deg градусов (соглашение QTransform::rotate:
// положительный угол — по часовой стрелке в системе координат с осью Y вниз).
inline QPointF rotateAround(const QPointF &p, const QPointF &center, qreal deg)
{
    const qreal a = qDegreesToRadians(deg);
    const qreal dx = p.x() - center.x();
    const qreal dy = p.y() - center.y();
    return QPointF(center.x() + std::cos(a) * dx - std::sin(a) * dy,
                   center.y() + std::sin(a) * dx + std::cos(a) * dy);
}

// Охватывающий прямоугольник повёрнутой рамки (для ограничения пределами экрана).
inline QRectF boundingBox(const QRectF &rect, qreal angleDeg)
{
    if (qFuzzyIsNull(angleDeg)) {
        return rect;
    }
    const QPointF c = rect.center();
    const QVector<QPointF> corners = {
        rotateAround(QPointF(rect.left(), rect.top()), c, angleDeg),
        rotateAround(QPointF(rect.right(), rect.top()), c, angleDeg),
        rotateAround(QPointF(rect.right(), rect.bottom()), c, angleDeg),
        rotateAround(QPointF(rect.left(), rect.bottom()), c, angleDeg),
    };
    qreal minX = corners[0].x(), maxX = minX;
    qreal minY = corners[0].y(), maxY = minY;
    for (const QPointF &p : corners) {
        minX = qMin(minX, p.x());
        maxX = qMax(maxX, p.x());
        minY = qMin(minY, p.y());
        maxY = qMax(maxY, p.y());
    }
    return QRectF(minX, minY, maxX - minX, maxY - minY);
}

// Новый угол при перетаскивании маркера вращения:
// grabPoint — где маркер был в момент нажатия, mousePoint — текущая позиция.
inline qreal draggedRotation(qreal startRotation, const QPointF &center,
                             const QPointF &grabPoint, const QPointF &mousePoint)
{
    const qreal phi0 = std::atan2(grabPoint.y() - center.y(), grabPoint.x() - center.x());
    const qreal phi1 = std::atan2(mousePoint.y() - center.y(), mousePoint.x() - center.x());
    return normalizeAngle(startRotation + qRadiansToDegrees(phi1 - phi0));
}

// Смещение K для векторов аннотаций после cropCanvas(rect, angle):
// координаты вектора q (origin — верхний левый угол кропа) -> координаты
// выровненного изображения o = R(-angle)·q + K. При 0° смещение нулевое.
inline QPointF annotationOffset(const QSizeF &canvasSize, qreal angleDeg)
{
    if (qFuzzyIsNull(angleDeg)) {
        return {};
    }
    const QPointF half(canvasSize.width() / 2, canvasSize.height() / 2);
    return rotateAround(-half, QPointF(0, 0), -angleDeg) + half;
}

inline QImage cropRect(const QImage &source, const QRectF &rect, qreal angleDeg, qreal dpr)
{
    if (rect.width() <= 0 || rect.height() <= 0 || source.isNull()) {
        return {};
    }

    const qreal s = source.devicePixelRatio();
    const qreal k = dpr / s; // масштаб «пиксель результата -> пиксель исходника»

    // 0° без изменения масштаба — штатная точная копия (1 пиксель в 1 пиксель,
    // как в обычном прямоугольном захвате: без ресемплинга и без сглаживания).
    if (qFuzzyIsNull(angleDeg) && qFuzzyCompare(k, 1.0)) {
        const QRect px(qRound(rect.x() * s), qRound(rect.y() * s),
                       qRound(rect.width() * s), qRound(rect.height() * s));
        QImage out = source.copy(px);
        out.setDevicePixelRatio(dpr);
        return out;
    }

    const int outW = std::lround(rect.width() * dpr);
    const int outH = std::lround(rect.height() * dpr);
    QImage out(outW, outH, QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(dpr);
    // areas not covered by the source (rotated frame sticking out beyond the
    // screen) stay transparent instead of black — nicer when pasted into docs
    out.fill(Qt::transparent);

    // worldTransform T: пиксель результата d -> пиксель исходника u:
    //   u = C + R(angle) * (d - D/2) / k,
    // где C — центр выделения в пикселях исходника, D — размер результата
    // в пикселях, k = dpr результата / dpr исходника.
    // <=> T(q) = k * R(-angle) * (q - C) + D/2
    const QPointF centerPx = rect.center() * s;

    QTransform t;
    t.translate(outW / 2.0, outH / 2.0);
    t.scale(k, k);
    t.rotate(-angleDeg);
    t.translate(-centerPx.x(), -centerPx.y());

    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setWorldTransform(t);

    QImage sourcePixels = source;
    sourcePixels.setDevicePixelRatio(1); // рисуем в.native-пикселях
    p.drawImage(0, 0, sourcePixels);
    p.end();

    return out;
}

} // namespace RotatedCrop