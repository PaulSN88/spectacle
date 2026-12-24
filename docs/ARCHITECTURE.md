# Архитектура Spectacle 23.08.5 (результаты этапа 1)

Ветка `rotate-capture` от тега `v23.08.5`. Отличие от Ubuntu-пакета 23.08.5-0ubuntu3:
один патч `fix-%t-pattern-in-fullscreen-captures` (ExportManager.cpp, шаблон имени файла) — перенесён коммитом.

## Цепочка «выделение → буфер обмена»

1. **Захват.** `SpectacleCore` (src/SpectacleCore.cpp, ~990 строк) запрашивает у платформы
   (`src/Platforms/PlatformXcb.cpp` или `PlatformKWinWayland.cpp`) снимки экранов.
   Каждый экран приходит как `CanvasImage` (src/CanvasImage.h, 68 строк): `QImage` в пикселях
   + `QRectF rect` в логических координатах + devicePixelRatio.
2. **Холст выделения.** `SelectionEditor::setScreenImages()` (src/Gui/SelectionEditor.cpp, 882 строк)
   получает снимки; QML-оверлей `src/Gui/ImageCaptureOverlay.qml` (526 строк) рисует затемнение
   четырьмя `Rectangle`, привязанными к `Selection`, и рамку `selectionRectangle`.
3. **Модель выделения.** `Selection` (src/Gui/Selection.h/.cpp, 134+305 строк) — чистый
   x/y/width/height/QRectF, QML-синглтон. `SelectionEditor` — ввод: `eventFilter` на QuickItem,
   enum `MouseLocation` (8 маркеров + внутри/снаружи), `handlesRect` для хит-теста ручек.
4. **Принятие.** `SelectionEditor::acceptSelection(actions)` (строка 525):
   `selection->alignedRect(dpr)` → вырезка из `screenImages`.
   - X11: прямой `image.copy(scaledCropRegion)`.
   - Wayland: композитинг пересекающихся экранов в `QImage` с масштабом `maxDpr`
     (строки 548–593) — это точка, куда вставляется поворот.
5. **Экспорт.** `SpectacleCore::grabDone(image, actions)` (SpectacleCore.cpp:117) →
   `annotationDocument->cropCanvas()` → `ExportManager::exportImage()` → буфер/файл/экспорт.
   Просмотр и аннотации: `src/Gui/ScreenshotView.qml` (218 строк), `ImageView.qml` (350 строк),
   `ViewerWindow.cpp`.

## Точки изменения для поворота

| Что | Файл | Как |
|---|---|---|
| Угол выделения | `src/Gui/Selection.h/.cpp` | свойство `rotation`, пересчёт вершин |
| Маркер вращения, ввод | `src/Gui/SelectionEditor.*` | новый `MouseLocation::Rotate`, колесо мыши (сейчас Wheel не обрабатывается) |
| Рамка и ручка | `src/Gui/ImageCaptureOverlay.qml` | `selectionRectangle` → повёрнутый бордер + кружок-ручка; затемнение под угол |
| Вырезка с поворотом | `SelectionEditor::acceptSelection()` | QTransform/QPainter вокруг центра, размер = w×h рамки (один ресемплинг), 0° → штатный путь |
| Индициator угла | QML оверлей | текстовая метка градусов у ручки |

## Замечания

- Wayland-путь уже композитит экраны в один QImage — поворот применяется к нему, захват не трогаем.
- `Qt::GuiPrivate` используется (приватные заголовки QtGui) — нужен qtbase5-private-dev.
- Колесо мыши в SelectionEditor не обрабатывается → Alt+колесо не конфликтует.
- DPR-логика: `dprRound()`, `alignedRect(dpr)` — поворот должен считать в логических координатах.

## Зависимости сборки (Ubuntu 24.04, установлены)

cmake, extra-cmake-modules, qtbase5-dev, qtbase5-private-dev, qtdeclarative5-dev,
qtquickcontrols2-5-dev, libqt5x11extras5-dev, libqt5waylandclient5-dev, qtwayland5-dev-tools,
libkf5{coreaddons,i18n,widgetsaddons,config,configwidgets,iconthemes,windowsystem,guiaddons,
notifications,completion,xmlgui,dbusaddons,crash,package,declarative,newstuff,purpose,wayland}-dev,
libkf5wayland-dev, libkpipewire-dev, libqca-qt5-2-dev, libkdecorations2-dev, plasma-wayland-protocols,
xcb*-dev, libxkbcommon-dev, libwayland-dev.

sudo через pkexec (пароль вводится в GUI-диалоге); apt update от root.