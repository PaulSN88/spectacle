/*
 *  SPDX-FileCopyrightText: 2018 Ambareesh "Amby" Balaji <ambareeshbalaji@gmail.com>
 *  SPDX-FileCopyrightText: 2022 Noah Davis <noahadvs@gmail.com>
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "SelectionEditor.h"

#include "Annotations/AnnotationDocument.h"
#include "RotatedCrop.h"
#include "SpectacleCore.h"
#include "settings.h"
#include "spectacle_gui_debug.h"

#include <KLocalizedString>
#include <KWindowSystem>

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmapCache>
#include <QQuickWindow>
#include <QScreen>
#include <QWheelEvent>
#include <QtMath>
#include <qnamespace.h>

class SelectionEditorSingleton
{
public:
    SelectionEditor self;
};

Q_GLOBAL_STATIC(SelectionEditorSingleton, privateSelectionEditorSelf)

static constexpr int s_handleRadiusMouse = 9;
static constexpr int s_handleRadiusTouch = 12;
static constexpr qreal s_increaseDragAreaFactor = 2.0;
static constexpr int s_minSpacingBetweenHandles = 20;
static constexpr int s_borderDragAreaSize = 10;
// зазор между верхней средней ручкой и маркером вращения
static constexpr qreal s_rotateHandleGap = 14;
// шаг поворота колесом: обычный и точный (Shift)
static constexpr qreal s_rotateWheelStep = 1.0;
static constexpr qreal s_rotateWheelFineStep = 0.2;

static constexpr int s_magnifierLargeStep = 15;

static constexpr inline bool isPointInsideCircle(const QPointF &circleCenter, qreal radius, const QPointF &point) noexcept
{
    return (std::pow(point.x() - circleCenter.x(), 2) + std::pow(point.y() - circleCenter.y(), 2) <= std::pow(radius, 2)) ? true : false;
}

static constexpr inline bool inRange(qreal low, qreal high, qreal value) noexcept
{
    return value >= low && value <= high;
}

static constexpr inline bool withinThreshold(qreal offset, qreal threshold) noexcept
{
    return std::fabs(offset) <= threshold;
}

// SelectionEditorPrivate =====================

using MouseLocation = SelectionEditor::MouseLocation;

class SelectionEditorPrivate
{
public:
    SelectionEditorPrivate(SelectionEditor *q);

    SelectionEditor *const q;

    void updateDevicePixelRatio();
    void updateHandlePositions();

    int boundsLeft(int newTopLeftX, const bool mouse = true);
    int boundsRight(int newTopLeftX, const bool mouse = true);
    int boundsUp(int newTopLeftY, const bool mouse = true);
    int boundsDown(int newTopLeftY, const bool mouse = true);

    void handleArrowKey(QKeyEvent *event);

    void setMouseCursor(QQuickItem *item, const QPointF &pos);
    MouseLocation mouseLocation(const QPointF &pos) const;

    const std::unique_ptr<Selection> selection;

    QPointF startPos;
    QPointF initialTopLeft;
    MouseLocation dragLocation = MouseLocation::None;
    QImage image;
    QVector<CanvasImage> screenImages;
    qreal devicePixelRatio = 1;
    qreal devicePixelRatioI = 1;
    QPointF mousePos;
    bool magnifierAllowed = false;
    bool toggleMagnifier = false;
    bool disableArrowKeys = false;
    QRect screensRect;
    // Midpoints of handles
    QVector<QPointF> handlePositions = QVector<QPointF>{8};
    QRectF handlesRect;
    QVariantList handlePointsList;
    QPointF rotateHandlePos;
    // состояние перетаскивания с поворотом
    QPointF dragAnchor;        // закреплённый противоположный угол/центр стороны
    qreal rotateStartAngle = 0;
    qreal aspectRatio = 1;
    // Radius of handles is either handleRadiusMouse or handleRadiusTouch
    qreal handleRadius = s_handleRadiusMouse;
    qreal penWidth = 1;
    qreal penOffset = 0.5;
};

SelectionEditorPrivate::SelectionEditorPrivate(SelectionEditor *q)
    : q(q)
    , selection(new Selection(q))
{
}

void SelectionEditorPrivate::updateDevicePixelRatio()
{
    if (KWindowSystem::isPlatformWayland()) {
        devicePixelRatio = 1.0;
    } else {
        devicePixelRatio = qApp->devicePixelRatio();
    }

    devicePixelRatioI = 1.0 / devicePixelRatio;
    penWidth = q->dprRound(1.0);
    penOffset = penWidth / 2.0;
}

void SelectionEditorPrivate::updateHandlePositions()
{
    // Rectangular region
    const qreal left = selection->left();
    const qreal centerX = selection->horizontalCenter();
    const qreal right = selection->right();
    const qreal top = selection->top();
    const qreal centerY = selection->verticalCenter();
    const qreal bottom = selection->bottom();

    // rectangle too small: make handles free-floating
    qreal offset = 0;
    // rectangle too close to screen edges: move handles on that edge inside the rectangle, so they're still visible
    qreal offsetTop = 0;
    qreal offsetRight = 0;
    qreal offsetBottom = 0;
    qreal offsetLeft = 0;

    const qreal minDragHandleSpace = 4 * handleRadius + 2 * s_minSpacingBetweenHandles;
    const qreal minEdgeLength = qMin(selection->width(), selection->height());
    if (minEdgeLength < minDragHandleSpace) {
        offset = (minDragHandleSpace - minEdgeLength) / 2.0;
    } else {
        const QRect translatedScreensRect = screensRect.translated(-screensRect.topLeft());

        offsetTop = top - translatedScreensRect.top() - handleRadius;
        offsetTop = (offsetTop >= 0) ? 0 : offsetTop;

        offsetRight = translatedScreensRect.right() - right - handleRadius + penWidth;
        offsetRight = (offsetRight >= 0) ? 0 : offsetRight;

        offsetBottom = translatedScreensRect.bottom() - bottom - handleRadius + penWidth;
        offsetBottom = (offsetBottom >= 0) ? 0 : offsetBottom;

        offsetLeft = left - translatedScreensRect.left() - handleRadius;
        offsetLeft = (offsetLeft >= 0) ? 0 : offsetLeft;
    }

    // top-left handle
    handlePositions[0] = QPointF{left - offset - offsetLeft, top - offset - offsetTop};
    // top-right handle
    handlePositions[1] = QPointF{right + offset + offsetRight, top - offset - offsetTop};
    // bottom-right handle
    handlePositions[2] = QPointF{right + offset + offsetRight, bottom + offset + offsetBottom};
    // bottom-left
    handlePositions[3] = QPointF{left - offset - offsetLeft, bottom + offset + offsetBottom};
    // top-center handle
    handlePositions[4] = QPointF{centerX, top - offset - offsetTop};
    // right-center handle
    handlePositions[5] = QPointF{right + offset + offsetRight, centerY};
    // bottom-center handle
    handlePositions[6] = QPointF{centerX, bottom + offset + offsetBottom};
    // left-center handle
    handlePositions[7] = QPointF{left - offset - offsetLeft, centerY};

    // поворот всех ручек вместе с рамкой
    const qreal angle = selection->rotation();
    if (!qFuzzyIsNull(angle)) {
        const QPointF center = selection->rectF().center();
        for (int i = 0; i < 8; ++i) {
            handlePositions[i] = RotatedCrop::rotateAround(handlePositions[i], center, angle);
        }
    }

    // маркер вращения: над серединой верхней стороны, вдоль её нормали
    const qreal handleDist = 2 * handleRadius + s_rotateHandleGap;
    const qreal aRad = qDegreesToRadians(angle);
    QPointF newRotatePos(handlePositions[4].x() + handleDist * std::sin(aRad),
                         handlePositions[4].y() - handleDist * std::cos(aRad));

    // ручки не должны уезжать за край экрана (как в штатном коде — внутрь рамки)
    const QRectF screenF(screensRect);
    auto clampToScreen = [this, &screenF](QPointF &p) {
        p.setX(qBound(screenF.left() + handleRadius, p.x(), screenF.right() - handleRadius));
        p.setY(qBound(screenF.top() + handleRadius, p.y(), screenF.bottom() - handleRadius));
    };
    for (int i = 0; i < 8; ++i) {
        clampToScreen(handlePositions[i]);
    }
    clampToScreen(newRotatePos);

    QVariantList newPoints;
    newPoints.reserve(8);
    for (int i = 0; i < 8; ++i) {
        newPoints.append(QVariant::fromValue(handlePositions[i]));
    }

    QPointF radiusOffset = {handleRadius, handleRadius};
    QRectF newHandlesRect = {handlePositions[0] - radiusOffset, // top left
                             handlePositions[2] + radiusOffset}; // bottom right
    if (handlesRect == newHandlesRect && handlePointsList == newPoints && rotateHandlePos == newRotatePos) {
        return;
    }
    handlesRect = newHandlesRect;
    handlePointsList = newPoints;
    rotateHandlePos = newRotatePos;
    Q_EMIT q->handlesRectChanged();
    Q_EMIT q->handlePointsChanged();
    Q_EMIT q->rotateHandlePositionChanged();
}

int SelectionEditorPrivate::boundsLeft(int newTopLeftX, const bool mouse)
{
    if (newTopLeftX < 0) {
        if (mouse) {
            // tweak startPos to prevent rectangle from getting stuck
            startPos.setX(startPos.x() + newTopLeftX * devicePixelRatioI);
        }
        newTopLeftX = 0;
    }

    return newTopLeftX;
}

int SelectionEditorPrivate::boundsRight(int newTopLeftX, const bool mouse)
{
    // the max X coordinate of the top left point
    const int realMaxX = qRound((q->width() - selection->width()) * devicePixelRatio);
    const int xOffset = newTopLeftX - realMaxX;
    if (xOffset > 0) {
        if (mouse) {
            startPos.setX(startPos.x() + xOffset * devicePixelRatioI);
        }
        newTopLeftX = realMaxX;
    }

    return newTopLeftX;
}

int SelectionEditorPrivate::boundsUp(int newTopLeftY, const bool mouse)
{
    if (newTopLeftY < 0) {
        if (mouse) {
            startPos.setY(startPos.y() + newTopLeftY * devicePixelRatioI);
        }
        newTopLeftY = 0;
    }

    return newTopLeftY;
}

int SelectionEditorPrivate::boundsDown(int newTopLeftY, const bool mouse)
{
    // the max Y coordinate of the top left point
    const int realMaxY = qRound((q->height() - selection->height()) * devicePixelRatio);
    const int yOffset = newTopLeftY - realMaxY;
    if (yOffset > 0) {
        if (mouse) {
            startPos.setY(startPos.y() + yOffset * devicePixelRatioI);
        }
        newTopLeftY = realMaxY;
    }

    return newTopLeftY;
}

void SelectionEditorPrivate::handleArrowKey(QKeyEvent *event)
{
    if (disableArrowKeys) {
        return;
    }

    const auto key = static_cast<Qt::Key>(event->key());
    const auto modifiers = event->modifiers();
    const qreal step = (modifiers & Qt::ShiftModifier ? 1 : s_magnifierLargeStep);
    QRectF selectionRect = selection->rectF();

    if (key == Qt::Key_Left) {
        const int newPos = boundsLeft(qRound(selectionRect.left() * devicePixelRatio - step), false);
        if (modifiers & Qt::AltModifier) {
            selectionRect.setRight(devicePixelRatioI * newPos + selectionRect.width());
            selectionRect = selectionRect.normalized();
        } else {
            selectionRect.moveLeft(devicePixelRatioI * newPos);
        }
    } else if (key == Qt::Key_Right) {
        const int newPos = boundsRight(qRound(selectionRect.left() * devicePixelRatio + step), false);
        if (modifiers & Qt::AltModifier) {
            selectionRect.setRight(devicePixelRatioI * newPos + selectionRect.width());
        } else {
            selectionRect.moveLeft(devicePixelRatioI * newPos);
        }
    } else if (key == Qt::Key_Up) {
        const int newPos = boundsUp(qRound(selectionRect.top() * devicePixelRatio - step), false);
        if (modifiers & Qt::AltModifier) {
            selectionRect.setBottom(devicePixelRatioI * newPos + selectionRect.height());
            selectionRect = selectionRect.normalized();
        } else {
            selectionRect.moveTop(devicePixelRatioI * newPos);
        }
    } else if (key == Qt::Key_Down) {
        const int newPos = boundsDown(qRound(selectionRect.top() * devicePixelRatio + step), false);
        if (modifiers & Qt::AltModifier) {
            selectionRect.setBottom(devicePixelRatioI * newPos + selectionRect.height());
        } else {
            selectionRect.moveTop(devicePixelRatioI * newPos);
        }
    }
    selection->setRect(selectionRect);
}

// TODO: change cursor with pointerhandlers in qml?
void SelectionEditorPrivate::setMouseCursor(QQuickItem *item, const QPointF &pos)
{
    MouseLocation mouseState = mouseLocation(pos);
    if (mouseState == MouseLocation::Outside) {
        item->setCursor(Qt::CrossCursor);
    } else if (MouseLocation::TopLeftOrBottomRight & mouseState) {
        item->setCursor(Qt::SizeFDiagCursor);
    } else if (MouseLocation::TopRightOrBottomLeft & mouseState) {
        item->setCursor(Qt::SizeBDiagCursor);
    } else if (MouseLocation::TopOrBottom & mouseState) {
        item->setCursor(Qt::SizeVerCursor);
    } else if (MouseLocation::RightOrLeft & mouseState) {
        item->setCursor(Qt::SizeHorCursor);
    } else if (mouseState == MouseLocation::Rotate) {
        item->setCursor(Qt::SizeAllCursor);
    } else {
        item->setCursor(Qt::OpenHandCursor);
    }
}

SelectionEditor::MouseLocation SelectionEditorPrivate::mouseLocation(const QPointF &pos) const
{
    if (isPointInsideCircle(rotateHandlePos, handleRadius * 3.5, pos)) {
        return MouseLocation::Rotate;
    }
    if (isPointInsideCircle(handlePositions[0], handleRadius * s_increaseDragAreaFactor, pos)) {
        return MouseLocation::TopLeft;
    }
    if (isPointInsideCircle(handlePositions[1], handleRadius * s_increaseDragAreaFactor, pos)) {
        return MouseLocation::TopRight;
    }
    if (isPointInsideCircle(handlePositions[2], handleRadius * s_increaseDragAreaFactor, pos)) {
        return MouseLocation::BottomRight;
    }
    if (isPointInsideCircle(handlePositions[3], handleRadius * s_increaseDragAreaFactor, pos)) {
        return MouseLocation::BottomLeft;
    }
    if (isPointInsideCircle(handlePositions[4], handleRadius * s_increaseDragAreaFactor, pos)) {
        return MouseLocation::Top;
    }
    if (isPointInsideCircle(handlePositions[5], handleRadius * s_increaseDragAreaFactor, pos)) {
        return MouseLocation::Right;
    }
    if (isPointInsideCircle(handlePositions[6], handleRadius * s_increaseDragAreaFactor, pos)) {
        return MouseLocation::Bottom;
    }
    if (isPointInsideCircle(handlePositions[7], handleRadius * s_increaseDragAreaFactor, pos)) {
        return MouseLocation::Left;
    }

    // Rectangle can be resized when border is dragged, if it's big enough
    if (selection->width() >= 100 && selection->height() >= 100) {
        if (inRange(selection->x(), selection->x() + selection->width(), pos.x())) {
            if (withinThreshold(pos.y() - selection->y(), s_borderDragAreaSize)) {
                return MouseLocation::Top;
            }
            if (withinThreshold(pos.y() - selection->y() - selection->height(), s_borderDragAreaSize)) {
                return MouseLocation::Bottom;
            }
        }
        if (inRange(selection->y(), selection->y() + selection->height(), pos.y())) {
            if (withinThreshold(pos.x() - selection->x(), s_borderDragAreaSize)) {
                return MouseLocation::Left;
            }
            if (withinThreshold(pos.x() - selection->x() - selection->width(), s_borderDragAreaSize)) {
                return MouseLocation::Right;
            }
        }
    }
    if (selection->contains(pos.toPoint())) {
        return MouseLocation::Inside;
    }
    return MouseLocation::Outside;
}

// SelectionEditor =================================

SelectionEditor::SelectionEditor(QObject *parent)
    : QObject(parent)
    , d(new SelectionEditorPrivate(this))
{
    setObjectName(QStringLiteral("selectionEditor"));

    d->updateDevicePixelRatio();

    connect(d->selection.get(), &Selection::rectChanged, this, [this](){
        d->updateHandlePositions();
    });

    connect(d->selection.get(), &Selection::rotationChanged, this, [this](){
        d->updateHandlePositions();
    });

    if (Settings::rememberLastRectangularRegion() == Settings::Always) {
        QRectF cropRegion = Settings::cropRegion();
        if (!cropRegion.isEmpty()) {
            cropRegion.setRect(cropRegion.x() * d->devicePixelRatioI,
                               cropRegion.y() * d->devicePixelRatioI,
                               cropRegion.width() * d->devicePixelRatioI,
                               cropRegion.height() * d->devicePixelRatioI);
            d->selection->setRect(cropRegion.intersected(QRectF(d->screensRect.x(), d->screensRect.y(), d->screensRect.width(), d->screensRect.height())));
        }
    }

    applyDebugSelection();
}

void SelectionEditor::applyDebugSelection()
{
    // отладочная предустановка выделения: SPECTACLE_DEBUG_SELECTION=x,y,w,h,angle
    if (const QByteArray dbg = qgetenv("SPECTACLE_DEBUG_SELECTION"); !dbg.isEmpty()) {
        const QList<QByteArray> parts = dbg.split(',');
        if (parts.size() == 5) {
            d->selection->setRect(QRectF(parts[0].toDouble(), parts[1].toDouble(),
                                         parts[2].toDouble(), parts[3].toDouble()));
            d->selection->setRotation(parts[4].toDouble());
        }
    }
}

SelectionEditor::~SelectionEditor() = default;

SelectionEditor *SelectionEditor::instance()
{
    return &privateSelectionEditorSelf()->self;
}

Selection *SelectionEditor::selection() const
{
    return d->selection.get();
}

qreal SelectionEditor::devicePixelRatio() const
{
    return d->devicePixelRatio;
}

QRect SelectionEditor::screensRect() const
{
    return d->screensRect;
}

int SelectionEditor::width() const
{
    return d->screensRect.width();
}

int SelectionEditor::height() const
{
    return d->screensRect.height();
}

MouseLocation SelectionEditor::dragLocation() const
{
    return d->dragLocation;
}

QRectF SelectionEditor::handlesRect() const
{
    return d->handlesRect;
}

QVariantList SelectionEditor::handlePoints() const
{
    return d->handlePointsList;
}

QPointF SelectionEditor::rotateHandlePosition() const
{
    return d->rotateHandlePos;
}

bool SelectionEditor::magnifierAllowed() const
{
    return d->magnifierAllowed;
}

QPointF SelectionEditor::mousePosition() const
{
    return d->mousePos;
}

qreal SelectionEditor::dprRound(qreal value, qreal dpr) const
{
    return std::round(value * dpr) / dpr;
}

qreal SelectionEditor::dprRound(qreal value) const
{
    return dprRound(value, d->devicePixelRatio);
}

void SelectionEditor::setScreenImages(const QVector<CanvasImage> &screenImages)
{
    QVector<QPoint> translatedPoints;
    QRect screensRect;
    for (int i = 0; i < screenImages.length(); ++i) {
        const QPoint &screenPos = screenImages[i].rect.topLeft().toPoint();
        const QImage &image = screenImages[i].image;
        const qreal dpr = image.devicePixelRatio();

        QRect virtualScreenRect;
        if (KWindowSystem::isPlatformX11()) {
            virtualScreenRect = QRect(screenPos, image.size());
        } else {
            // `QSize / qreal` divides the int width and int height by the qreal factor,
            // then rounds the results to the nearest int.
            virtualScreenRect = QRect(screenPos, image.size() / dpr);
        }
        screensRect = screensRect.united(virtualScreenRect);

        translatedPoints.append(screenPos);
    }

    d->screenImages = screenImages;

    // compute coordinates after scaling
    for (int i = 0; i < screenImages.length(); ++i) {
        const QImage &image = screenImages[i].image;
        const QPoint &p = screenImages[i].rect.topLeft().toPoint();
        const QSize &size = image.size();
        const double dpr = image.devicePixelRatio();
        if (!qFuzzyCompare(dpr, 1.0)) {
            // must update all coordinates of next rects
            int newWidth = size.width();
            int newHeight = size.height();

            int deltaX = newWidth - (size.width());
            int deltaY = newHeight - (size.height());

            // for the next size
            for (int i2 = i; i2 < screenImages.length(); ++i2) {
                auto point = screenImages[i2].rect.topLeft();

                if (point.x() >= newWidth + p.x() - deltaX) {
                    translatedPoints[i2].setX(translatedPoints[i2].x() + deltaX);
                }
                if (point.y() >= newHeight + p.y() - deltaY) {
                    translatedPoints[i2].setY(translatedPoints[i2].y() + deltaY);
                }
            }
        }
    }

    d->image = QImage(screensRect.size(), QImage::Format_ARGB32);
    d->image.fill(Qt::black);
    QPainter painter(&d->image);
    // Don't enable SmoothPixmapTransform, we want crisp graphics.
    for (int i = 0; i < screenImages.length(); ++i) {
        // Geometry can have negative coordinates,
        // so it is necessary to subtract the upper left point,
        // because coordinates on the widget are counted from 0.
        QImage image = screenImages[i].image;
        image.setDevicePixelRatio(1);
        painter.drawImage(translatedPoints[i] - screensRect.topLeft(), image);
    }

    if (d->screensRect != screensRect) {
        d->screensRect = screensRect;
        Q_EMIT screensRectChanged();
    }

    Q_EMIT screenImagesChanged();

    // позиции ручек зависят от screensRect — пересчитать после его обновления
    d->updateHandlePositions();
}

QVector<CanvasImage> SelectionEditor::screenImages() const
{
    return d->screenImages;
}

bool SelectionEditor::acceptSelection(ExportManager::Actions actions)
{
    if (d->screenImages.isEmpty()) {
        return false;
    }
    if (d->selection->isEmpty()) {
        d->selection->setRect(d->screensRect);
    }
    QRect scaledCropRegion(d->selection->alignedRect(d->devicePixelRatio));
    const qreal rotationAngle = d->selection->rotation();
    if (Settings::rememberLastRectangularRegion() == Settings::Always) {
        Settings::setCropRegion(scaledCropRegion);
    }

    auto spectacleCore = SpectacleCore::instance();
    // Финальный путь. При повороте результат строится НЕ из прямоугольника рамки,
    // а из его охватывающего прямоугольника (bbox повёрнутой рамки): в «клиньях»
    // вокруг выровненного листа оказывается реальный окружающий кадр, а не заливка.
    // delta = доворот, найденный по контенту (straightenContent), чтобы лист лёг
    // горизонтально; угол обзора = angle + delta.
    const QRectF alignedLogical = d->selection->alignedRect(1);
    const auto finishPlain = [&](QImage result) {
        spectacleCore->annotationDocument()->cropCanvas(alignedLogical, rotationAngle);
        Q_EMIT spectacleCore->grabDone(result, actions);
    };
    // rectSrc — в пикселях source (на одном экране они локальные!), rectCanvas —
    // в глобальных координатах экранов (для векторов аннотаций)
    const auto finishExpanded = [&](const QImage &source, const QRectF &rectSrc,
                                    const QRectF &rectCanvas, qreal dpr) {
        const QImage probe = RotatedCrop::cropRect(source, rectSrc, rotationAngle, dpr);
        qreal delta = 0;
        RotatedCrop::straightenContent(probe, &delta);
        const QSizeF bbox = RotatedCrop::boundingBox(rectSrc, rotationAngle).size();
        const QRectF expandedSrc(rectSrc.center() - QPointF(bbox.width() / 2.0, bbox.height() / 2.0),
                                 bbox);
        QImage result = RotatedCrop::cropRect(source, expandedSrc, rotationAngle + delta, dpr);
        result = RotatedCrop::flattenWhite(result); // вне экрана — белое
        const QRectF expandedCanvas(rectCanvas.center() - QPointF(bbox.width() / 2.0, bbox.height() / 2.0),
                                    bbox);
        spectacleCore->annotationDocument()->cropCanvas(expandedCanvas, rotationAngle + delta);
        Q_EMIT spectacleCore->grabDone(result, actions);
    };

    if (KWindowSystem::isPlatformX11()) {
        d->image.setDevicePixelRatio(qGuiApp->devicePixelRatio());
        if (!qFuzzyIsNull(rotationAngle)) {
            finishExpanded(d->image, d->selection->rectF(), d->selection->rectF(),
                           qGuiApp->devicePixelRatio());
        } else if (scaledCropRegion.size() != d->image.size()) {
            finishPlain(d->image.copy(scaledCropRegion));
        } else {
            finishPlain(d->image);
        }
    } else { // Wayland case
        // QGuiApplication::devicePixelRatio() is calculated by getting the highest screen DPI
        qreal maxDpr = qGuiApp->devicePixelRatio();

        QRect selectionRect = d->selection->alignedRect();
        QSize selectionSize = selectionRect.size();

        // Один экран: источник — собственный образ экрана (в нём есть пиксели
        // и за пределами выделения — они и станут «клиньями»).
        for (auto it = d->screenImages.constBegin(); it != d->screenImages.constEnd(); ++it) {
            const QRect &screenRect = it->rect.toRect();
            if (!selectionRect.intersects(screenRect)) {
                continue;
            }
            if (screenRect.intersected(selectionRect).size() != selectionSize) {
                continue;
            }
            if (!qFuzzyIsNull(rotationAngle)) {
                finishExpanded(it->image,
                               QRectF(selectionRect.translated(-screenRect.topLeft())),
                               QRectF(selectionRect),
                               it->image.devicePixelRatio());
            } else {
                const qreal dprv = it->image.devicePixelRatio();
                const QPointF off(selectionRect.topLeft() - screenRect.topLeft());
                QRect pixelOnScreenIntersected(qRound(off.x() * dprv), qRound(off.y() * dprv),
                                               qRound(selectionSize.width() * dprv),
                                               qRound(selectionSize.height() * dprv));
                QImage screenOutput = it->image.copy(pixelOnScreenIntersected);
                screenOutput.setDevicePixelRatio(it->image.devicePixelRatio());
                finishPlain(screenOutput);
            }
            return true;
        }

        // Несколько экранов: сначала композит по выделению — поиск delta, затем
        // композит по развёрнутому окну и финальный поворотный кроп из него.
        const auto compositeOver = [&](const QRectF &region, qreal fillDpr) {
            QImage out(qRound(region.width() * fillDpr), qRound(region.height() * fillDpr),
                       QImage::Format_ARGB32);
            out.fill(Qt::white);
            out.setDevicePixelRatio(fillDpr);
            QPainter painter(&out);
            for (auto it = d->screenImages.constBegin(); it != d->screenImages.constEnd(); ++it) {
                const QRect &screenRect = it->rect.toRect();
                if (!region.intersects(QRectF(screenRect))) {
                    continue;
                }
                const qreal dpr = it->image.devicePixelRatio();
                QRect part = screenRect.intersected(region.toRect());
                const QPointF spt(part.topLeft() - screenRect.topLeft());
                QRect srcPart(qRound(spt.x() * dpr), qRound(spt.y() * dpr),
                              qRound(part.width() * dpr), qRound(part.height() * dpr));
                const QPointF dpt(part.topLeft() - region.topLeft());
                QRect dstPart(qRound(dpt.x() * fillDpr), qRound(dpt.y() * fillDpr),
                              qRound(part.width() * fillDpr), qRound(part.height() * fillDpr));
                painter.drawImage(dstPart, it->image.copy(srcPart));
            }
            return out;
        };

        const QImage probe = compositeOver(QRectF(selectionRect), maxDpr);
        qreal delta = 0;
        RotatedCrop::straightenContent(probe, &delta);
        const QSizeF bbox = RotatedCrop::boundingBox(QRectF(selectionRect), rotationAngle).size();
        const QPointF center = selectionRect.center();
        const QPointF tl = center - QPointF(bbox.width() / 2.0, bbox.height() / 2.0);
        const QRectF expanded(tl, bbox);
        if (!qFuzzyIsNull(rotationAngle) || !qFuzzyIsNull(delta)) {
            // холст = bbox повёрнутого expanded-окна: поворотный кроп возьмёт
            // из него все пиксели, клинья останутся реальным кадром
            const QRectF big = RotatedCrop::boundingBox(expanded, rotationAngle + delta);
            const QImage composite = compositeOver(big, maxDpr);
            QImage result = RotatedCrop::cropRect(composite,
                                                  QRectF(expanded.topLeft() - big.topLeft(), bbox),
                                                  rotationAngle + delta, maxDpr);
            result = RotatedCrop::flattenWhite(result);
            spectacleCore->annotationDocument()->cropCanvas(expanded, rotationAngle + delta);
            Q_EMIT spectacleCore->grabDone(result, actions);
        } else {
            finishPlain(probe);
        }
    }

    return true;
}

bool SelectionEditor::eventFilter(QObject *watched, QEvent *event)
{
    auto *item = qobject_cast<QQuickItem *>(watched);

    if (!item) {
        return false;
    }

    switch (event->type()) {
    case QEvent::KeyPress:
        keyPressEvent(item, static_cast<QKeyEvent *>(event));
        break;
    case QEvent::KeyRelease:
        keyReleaseEvent(item, static_cast<QKeyEvent *>(event));
        break;
    case QEvent::HoverMove:
        hoverMoveEvent(item, static_cast<QHoverEvent *>(event));
        break;
    case QEvent::MouseButtonPress:
        mousePressEvent(item, static_cast<QMouseEvent *>(event));
        break;
    case QEvent::MouseMove:
        mouseMoveEvent(item, static_cast<QMouseEvent *>(event));
        break;
    case QEvent::MouseButtonRelease:
        mouseReleaseEvent(item, static_cast<QMouseEvent *>(event));
        break;
    case QEvent::MouseButtonDblClick:
        mouseDoubleClickEvent(item, static_cast<QMouseEvent *>(event));
        break;
    case QEvent::Wheel: {
        // Alt + колесо — поворот рамки; Shift + Alt — точный шаг
        auto *wheel = static_cast<QWheelEvent *>(event);
        if ((wheel->modifiers() & Qt::AltModifier) && !d->selection->isEmpty()) {
            const int direction = wheel->angleDelta().y() > 0 ? 1 : -1;
            const qreal step = (wheel->modifiers() & Qt::ShiftModifier) ? s_rotateWheelFineStep
                                                                        : s_rotateWheelStep;
            d->selection->setRotation(d->selection->rotation() + direction * step);
            event->accept();
        }
        break;
    }
    default:
        break;
    }
    return false;
}

void SelectionEditor::keyPressEvent(QQuickItem *item, QKeyEvent *event)
{
    Q_UNUSED(item);

    const auto modifiers = event->modifiers();
    const bool shiftPressed = modifiers & Qt::ShiftModifier;
    if (shiftPressed) {
        d->toggleMagnifier = true;
    }
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        acceptSelection();
        event->accept();
        break;
    case Qt::Key_Up:
    case Qt::Key_Right:
    case Qt::Key_Down:
    case Qt::Key_Left:
        d->handleArrowKey(event);
        event->accept();
        break;
    default:
        break;
    }
}

void SelectionEditor::keyReleaseEvent(QQuickItem *item, QKeyEvent *event)
{
    Q_UNUSED(item);

    if (d->toggleMagnifier && !(event->modifiers() & Qt::ShiftModifier)) {
        d->toggleMagnifier = false;
    }
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        event->accept();
        break;
    case Qt::Key_Up:
    case Qt::Key_Right:
    case Qt::Key_Down:
    case Qt::Key_Left:
        event->accept();
        break;
    default:
        break;
    }
}

void SelectionEditor::hoverMoveEvent(QQuickItem *item, QHoverEvent *event)
{
    if (!item->window() || !item->window()->screen()) {
        return;
    }
    d->mousePos = event->posF() + item->window()->screen()->geometry().topLeft() / (KWindowSystem::isPlatformWayland() ? 1 : devicePixelRatio());
    Q_EMIT mousePositionChanged();
    d->setMouseCursor(item, d->mousePos);
}

void SelectionEditor::mousePressEvent(QQuickItem *item, QMouseEvent *event)
{
    if (!item->window() || !item->window()->screen()) {
        return;
    }

    if (event->source() == Qt::MouseEventNotSynthesized) {
        d->handleRadius = s_handleRadiusMouse;
    } else {
        d->handleRadius = s_handleRadiusTouch;
    }

    if (event->button() & (Qt::LeftButton | Qt::RightButton)) {
        if (event->button() & Qt::RightButton) {
            d->selection->setRect(QRect());
        }
        item->setFocus(true);
        const bool wasMagnifierAllowed = d->magnifierAllowed;
        d->mousePos = event->localPos() + item->window()->screen()->geometry().topLeft() / (KWindowSystem::isPlatformWayland() ? 1 : devicePixelRatio());
        Q_EMIT mousePositionChanged();
        auto newDragLocation = d->mouseLocation(d->mousePos);
        if (d->dragLocation != newDragLocation) {
            d->dragLocation = newDragLocation;
            Q_EMIT dragLocationChanged();
        }
        d->magnifierAllowed = true;
        d->disableArrowKeys = true;

        switch (d->dragLocation) {
        case MouseLocation::Outside:
            d->startPos = d->mousePos;
            break;
        case MouseLocation::Inside:
            d->startPos = d->mousePos;
            d->magnifierAllowed = false;
            d->initialTopLeft = d->selection->rectF().topLeft();
            item->setCursor(Qt::ClosedHandCursor);
            break;
        case MouseLocation::Top:
        case MouseLocation::Left:
        case MouseLocation::TopLeft:
            d->startPos = d->selection->rectF().bottomRight();
            break;
        case MouseLocation::Bottom:
        case MouseLocation::Right:
        case MouseLocation::BottomRight:
            d->startPos = d->selection->rectF().topLeft();
            break;
        case MouseLocation::TopRight:
            d->startPos = d->selection->rectF().bottomLeft();
            break;
        case MouseLocation::BottomLeft:
            d->startPos = d->selection->rectF().topRight();
            break;
        case MouseLocation::Rotate:
            d->startPos = d->mousePos;
            d->rotateStartAngle = d->selection->rotation();
            d->magnifierAllowed = false;
            break;
        default:
            break;
        }

        // якорь и пропорции для resize с поворотом: противоположный угол/центр стороны
        {
            const QRectF r = d->selection->rectF();
            const QPointF c = r.center();
            const qreal ang = d->selection->rotation();
            const qreal hw = r.width() / 2;
            const qreal hh = r.height() / 2;
            QPointF localAnchor;
            switch (d->dragLocation) {
            case MouseLocation::TopLeft:     localAnchor = QPointF{ hw,  hh}; break;
            case MouseLocation::TopRight:    localAnchor = QPointF{-hw,  hh}; break;
            case MouseLocation::BottomRight: localAnchor = QPointF{-hw, -hh}; break;
            case MouseLocation::BottomLeft:  localAnchor = QPointF{ hw, -hh}; break;
            case MouseLocation::Top:         localAnchor = QPointF{  0,  hh}; break;
            case MouseLocation::Bottom:      localAnchor = QPointF{  0, -hh}; break;
            case MouseLocation::Left:        localAnchor = QPointF{ hw,   0}; break;
            case MouseLocation::Right:       localAnchor = QPointF{-hw,   0}; break;
            default: break;
            }
            d->dragAnchor = RotatedCrop::rotateAround(c + localAnchor, c, ang);
            d->aspectRatio = r.height() > 0 ? r.width() / r.height() : 1;
        }

        if (d->magnifierAllowed != wasMagnifierAllowed) {
            Q_EMIT magnifierAllowedChanged();
        }
    }
    event->accept();
}

void SelectionEditor::mouseMoveEvent(QQuickItem *item, QMouseEvent *event)
{
    if (!item->window() || !item->window()->screen()) {
        return;
    }

    d->mousePos = event->localPos() + item->window()->screen()->geometry().topLeft() / (KWindowSystem::isPlatformWayland() ? 1 : devicePixelRatio());
    Q_EMIT mousePositionChanged();
    const bool wasMagnifierAllowed = d->magnifierAllowed;
    d->magnifierAllowed = true;
    switch (d->dragLocation) {
    case MouseLocation::None: {
        d->setMouseCursor(item, d->mousePos);
        d->magnifierAllowed = false;
        break;
    }
    case MouseLocation::TopLeft:
    case MouseLocation::TopRight:
    case MouseLocation::BottomRight:
    case MouseLocation::BottomLeft: {
        const qreal ang = d->selection->rotation();
        // локальный вектор от якоря до курсора (при ang=0 совпадает со штатной логикой)
        QPointF v = RotatedCrop::rotateAround(d->mousePos, d->dragAnchor, -ang) - d->dragAnchor;
        qreal w = std::max(std::abs(v.x()), d->devicePixelRatioI);
        qreal h = std::max(std::abs(v.y()), d->devicePixelRatioI);
        if ((event->modifiers() & Qt::ShiftModifier) && d->aspectRatio > 0) {
            // фиксация пропорций: главная ось следует за курсором
            if (w / d->aspectRatio >= h) {
                h = w / d->aspectRatio;
            } else {
                w = h * d->aspectRatio;
            }
        }
        const QPointF mid = RotatedCrop::rotateAround(v / 2, QPointF(0, 0), ang);
        const QPointF c = d->dragAnchor + mid;
        d->selection->setRect(c.x() - w / 2, c.y() - h / 2, w, h);
        break;
    }
    case MouseLocation::Outside: {
        d->selection->setRect(qMin(d->mousePos.x(), d->startPos.x()),
                              qMin(d->mousePos.y(), d->startPos.y()),
                              qAbs(d->mousePos.x() - d->startPos.x()) + d->devicePixelRatioI,
                              qAbs(d->mousePos.y() - d->startPos.y()) + d->devicePixelRatioI);
        break;
    }
    case MouseLocation::Top:
    case MouseLocation::Bottom: {
        const qreal ang = d->selection->rotation();
        QPointF dir; // от центра к этой стороне (локально)
        switch (d->dragLocation) {
        case MouseLocation::Top:    dir = QPointF{0, -1}; break;
        default:                    dir = QPointF{0,  1}; break;
        }
        const QPointF u = RotatedCrop::rotateAround(dir, QPointF(0, 0), ang);
        const QPointF rel = d->mousePos - d->dragAnchor;
        const qreal t = std::max(rel.x() * u.x() + rel.y() * u.y(), d->devicePixelRatioI);
        const QRectF r = d->selection->rectF();
        // противоположная сторона остаётся на месте: центр = якорь + u * t/2
        const QPointF c = d->dragAnchor + u * (t / 2);
        d->selection->setRect(c.x() - r.width() / 2, c.y() - t / 2, r.width(), t);
        break;
    }
    case MouseLocation::Right:
    case MouseLocation::Left: {
        const qreal ang = d->selection->rotation();
        QPointF dir;
        switch (d->dragLocation) {
        case MouseLocation::Left:   dir = QPointF{-1, 0}; break;
        default:                    dir = QPointF{ 1, 0}; break;
        }
        const QPointF u = RotatedCrop::rotateAround(dir, QPointF(0, 0), ang);
        const QPointF rel = d->mousePos - d->dragAnchor;
        const qreal t = std::max(rel.x() * u.x() + rel.y() * u.y(), d->devicePixelRatioI);
        const QRectF r = d->selection->rectF();
        const QPointF c = d->dragAnchor + u * (t / 2);
        d->selection->setRect(c.x() - t / 2, c.y() - r.height() / 2, t, r.height());
        break;
    }
    case MouseLocation::Rotate: {
        const QPointF c = d->selection->rectF().center();
        d->selection->setRotation(RotatedCrop::draggedRotation(d->rotateStartAngle, c,
                                                               d->startPos, d->mousePos));
        break;
    }
    case MouseLocation::Inside: {
        d->magnifierAllowed = false;
        // We use some math here to figure out if the diff with which we
        // move the rectangle with moves it out of bounds,
        // in which case we adjust the diff to not let that happen

        // new top left point of the rectangle
        QPointF newTopLeft = (d->mousePos - d->startPos + d->initialTopLeft) * d->devicePixelRatio;

        const QRectF newRect(newTopLeft, d->selection->sizeF() * d->devicePixelRatio);

        const QRectF translatedScreensRect = d->screensRect.translated(-d->screensRect.topLeft());
        // ограничиваем охватывающим прямоугольником повёрнутой рамки
        // (при ang=0 boundingBox == newRect — поведение штатное)
        const QRectF box = RotatedCrop::boundingBox(newRect, d->selection->rotation());
        if (!translatedScreensRect.contains(box)) {
            QPointF shift;
            if (box.left() < translatedScreensRect.left()) {
                shift.setX(translatedScreensRect.left() - box.left());
            } else if (box.right() > translatedScreensRect.right()) {
                shift.setX(translatedScreensRect.right() - box.right());
            }
            if (box.top() < translatedScreensRect.top()) {
                shift.setY(translatedScreensRect.top() - box.top());
            } else if (box.bottom() > translatedScreensRect.bottom()) {
                shift.setY(translatedScreensRect.bottom() - box.bottom());
            }
            newTopLeft += shift;
        }

        d->selection->moveTo(newTopLeft * d->devicePixelRatioI);
        break;
    }
    default:
        break;
    }
    if (d->magnifierAllowed != wasMagnifierAllowed) {
        Q_EMIT magnifierAllowedChanged();
    }

    event->accept();
}

void SelectionEditor::mouseReleaseEvent(QQuickItem *item, QMouseEvent *event)
{
    switch (event->button()) {
    case Qt::LeftButton:
    case Qt::RightButton:
        if (d->dragLocation == MouseLocation::Outside && Settings::useReleaseToCapture()) {
            acceptSelection();
            return;
        }
        d->disableArrowKeys = false;
        if (d->dragLocation == MouseLocation::Inside) {
            item->setCursor(Qt::OpenHandCursor);
        }
        break;
    default:
        break;
    }
    event->accept();
    if (d->dragLocation != MouseLocation::None) {
        d->dragLocation = MouseLocation::None;
        Q_EMIT dragLocationChanged();
    }
    if (d->magnifierAllowed) {
        d->magnifierAllowed = false;
        Q_EMIT magnifierAllowedChanged();
    }
}

void SelectionEditor::mouseDoubleClickEvent(QQuickItem *item, QMouseEvent *event)
{
    Q_UNUSED(item)
    if (event->button() == Qt::LeftButton) {
        if (d->selection->contains(d->mousePos)) {
            acceptSelection();
        } else if (d->mouseLocation(d->mousePos) == MouseLocation::Rotate) {
            // двойной клик по маркеру вращения — сброс угла до 0°
            d->selection->setRotation(0);
        }
    }
    event->accept();
}

#include <moc_SelectionEditor.cpp>
