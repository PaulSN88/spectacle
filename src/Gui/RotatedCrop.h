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
    // зоны вне источника (повёрнутая рамка за краем экрана) — белые, как бумага:
    // прозрачные вьюверы рисуют чёрным
    out.fill(Qt::white);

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

// Автообрезка однотонного фона (тень/стол за документом), попавшего в рамку
// вместе с повёрнутым кропом. Фон = среднее по четырём углам; контент — пиксели,
// контрастные фону. Если контраста нет — кроп возвращается как есть.
// offsetOut = левый-верхний угол остатка (для сдвига векторов аннотаций).
inline QImage trimBackground(const QImage &img, QPoint *offsetOut)
{
    *offsetOut = QPoint(0, 0);
    const int w = img.width();
    const int h = img.height();
    if (w < 40 || h < 40) {
        return img;
    }
    auto patchAvg = [&img, w, h](int x, int y, QRgb &avg) {
        int r = 0, g = 0, b = 0, n = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const QRgb c = img.pixel(qBound(0, x + dx, w - 1), qBound(0, y + dy, h - 1));
                if (qAlpha(c) < 128) {
                    continue; // прозрачные углы (за краем экрана) — не контент
                }
                r += qRed(c); g += qGreen(c); b += qBlue(c); ++n;
            }
        }
        avg = n ? qRgba(r / n, g / n, b / n, 255) : qRgba(255, 255, 255, 255);
    };
    // фон: от каждого угла внутрь по диагонали до первого непрозрачного
    // пикселя (после выравнивания углы холста прозрачные — наивный угол врёт)
    auto cornerBg = [&img, w, h, &patchAvg](int sx, int sy, QRgb &avg) {
        const int dx = sx == 0 ? 1 : -1;
        const int dy = sy == 0 ? 1 : -1;
        for (int step = 0; step < qMax(w, h) / 2; ++step) {
            const int x = sx + dx * step;
            const int y = sy + dy * step;
            if (x < 0 || x >= w || y < 0 || y >= h) {
                break;
            }
            if (qAlpha(img.pixel(x, y)) < 128) {
                continue;
            }
            patchAvg(x, y, avg);
            return;
        }
        avg = qRgba(255, 255, 255, 255);
    };
    QRgb tl, tr, bl, br;
    cornerBg(0, 0, tl);
    cornerBg(w - 1, 0, tr);
    cornerBg(0, h - 1, bl);
    cornerBg(w - 1, h - 1, br);
    const QRgb bg = qRgba((qRed(tl) + qRed(tr) + qRed(bl) + qRed(br)) / 4,
                          (qGreen(tl) + qGreen(tr) + qGreen(bl) + qGreen(br)) / 4,
                          (qBlue(tl) + qBlue(tr) + qBlue(bl) + qBlue(br)) / 4, 255);
    const int threshold = 72; // суммарный per-channel разрыв с фоном
    int minX = w, minY = h, maxX = -1, maxY = -1;
    for (int y = 0; y < h; y += 2) {
        for (int x = 0; x < w; x += 2) {
            const QRgb c = img.pixel(x, y);
            if (qAlpha(c) < 128) {
                continue;
            }
            if (qAbs(qRed(c) - qRed(bg)) + qAbs(qGreen(c) - qGreen(bg))
                + qAbs(qBlue(c) - qBlue(bg)) <= threshold) {
                continue;
            }
            if (x < minX) minX = x;
            if (x > maxX) maxX = x;
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
        }
    }
    if (maxX < 0) {
        return img; // весь кроп — фон
    }
    const QRect bbox(minX, minY, maxX - minX + 1, maxY - minY + 1);
    QImage out = img.copy(bbox);
    out.setDevicePixelRatio(img.devicePixelRatio());
    *offsetOut = bbox.topLeft();
    return out;
}

// Выравнивание наклона контента: если лист/документ внутри кропа повёрнут
// относительно горизонта (рамку подогнать не успели), ищем угол, при котором
// bbox контента заполнен плотнее всего, и доворачиваем кроп на него вокруг
// центра. Возвращает изображение того же размера с прозрачными углами.
inline QImage straightenContent(const QImage &img, qreal *outDeg = nullptr)
{
    const int w = img.width();
    const int h = img.height();
    if (w < 40 || h < 40) {
        return img;
    }
    auto patchAvg = [&img, w, h](int x, int y, QRgb &avg) {
        int r = 0, g = 0, b = 0, n = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const QRgb c = img.pixel(qBound(0, x + dx, w - 1), qBound(0, y + dy, h - 1));
                if (qAlpha(c) < 128) {
                    continue;
                }
                r += qRed(c); g += qGreen(c); b += qBlue(c); ++n;
            }
        }
        avg = n ? qRgba(r / n, g / n, b / n, 255) : qRgba(255, 255, 255, 255);
    };
    QRgb tl, tr, bl, br;
    patchAvg(0, 0, tl);
    patchAvg(w - 1, 0, tr);
    patchAvg(0, h - 1, bl);
    patchAvg(w - 1, h - 1, br);
    const QRgb bg = qRgba((qRed(tl) + qRed(tr) + qRed(bl) + qRed(br)) / 4,
                          (qGreen(tl) + qGreen(tr) + qGreen(bl) + qGreen(br)) / 4,
                          (qBlue(tl) + qBlue(tr) + qBlue(bl) + qBlue(br)) / 4, 255);
    const int threshold = 72;
    // сетка контента с шагом 2 (в координатах пикселей)
    QVector<QPointF> pts;
    for (int y = 0; y < h; y += 2) {
        for (int x = 0; x < w; x += 2) {
            const QRgb c = img.pixel(x, y);
            if (qAlpha(c) < 128) {
                continue;
            }
            if (qAbs(qRed(c) - qRed(bg)) + qAbs(qGreen(c) - qGreen(bg))
                + qAbs(qBlue(c) - qBlue(bg)) <= threshold) {
                continue;
            }
            pts.append(QPointF(x, y));
        }
    }
    if (pts.size() < 50) {
        return img;
    }
    const QPointF c(w / 2.0, h / 2.0);
    // fill(δ) = плотность bbox контента после поворота на δ; максимум = наклон листа
    const auto fillAt = [&pts, c](qreal deg) {
        const qreal a = qDegreesToRadians(deg);
        const qreal ca = std::cos(a), sa = std::sin(a);
        qreal minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
        for (const QPointF &p : pts) {
            const QPointF d = p - c;
            const QPointF q(d.x() * ca - d.y() * sa + c.x(), d.x() * sa + d.y() * ca + c.y());
            if (q.x() < minX) minX = q.x();
            if (q.x() > maxX) maxX = q.x();
            if (q.y() < minY) minY = q.y();
            if (q.y() > maxY) maxY = q.y();
        }
        const qreal area = std::max(1.0, (maxX - minX) * (maxY - minY));
        return pts.size() / area;
    };
    qreal bestDeg = 0;
    qreal bestFill = fillAt(0);
    for (qreal deg = -30; deg <= 30; deg += 1) {
        const qreal f = fillAt(deg);
        if (f > bestFill) {
            bestFill = f;
            bestDeg = deg;
        }
    }
    for (qreal deg = bestDeg - 1; deg <= bestDeg + 1; deg += 0.25) {
        const qreal f = fillAt(deg);
        if (f > bestFill) {
            bestFill = f;
            bestDeg = deg;
        }
    }
    if (qFuzzyIsNull(bestDeg) || std::abs(bestDeg) < 0.4) {
        return img;
    }
    if (outDeg) {
        *outDeg = bestDeg;
    }
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(img.devicePixelRatio());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.translate(c);
    p.rotate(bestDeg);
    p.translate(-c);
    p.drawImage(0, 0, img);
    p.end();
    return out;
}

// Прозрачные пиксели (после выравнивания) — на белый: часть вьюверов
// рисуют альфу чёрным и «клинья» возвращаются в результат.
inline QImage flattenWhite(const QImage &img)
{
    bool hasAlpha = false;
    for (int y = 0; y < img.height() && !hasAlpha; y += 3) {
        for (int x = 0; x < img.width(); x += 3) {
            if (qAlpha(img.pixel(x, y)) < 255) {
                hasAlpha = true;
                break;
            }
        }
    }
    if (!hasAlpha) {
        return img;
    }
    QImage out(img.size(), QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(img.devicePixelRatio());
    out.fill(Qt::white);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(0, 0, img);
    p.end();
    return out;
}

} // namespace RotatedCrop