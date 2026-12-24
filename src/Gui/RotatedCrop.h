/* SPDX-FileCopyrightText: 2024 PaulSN88
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include <QImage>
#include <QPainter>
#include <QPoint>
#include <QRectF>
#include <QTransform>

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
    out.fill(Qt::black);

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