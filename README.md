# Spectacle Plus

Форк [KDE Spectacle](https://invent.kde.org/graphics/spectacle) 23.08.5 — штатного
скриншот-инструмента KDE — с одной доработкой: **поворот прямоугольной области
выделения** с автоматическим выравниванием результата. Сценарий — сфотографировать
под углом документ/рецепт/таблицу, повернуть рамку и вставить в документ ровное
изображение. Ветка разработки: `rotate-capture`.

## Управление

| Действие | Как |
|---|---|
| Поворот рамки | зажать ЛКМ на маркере вращения (кружок с «ножкой» над середином верхней стороны) и двигать мышку |
| Точный поворот колесом | `Alt + колесо` — 1° за деление |
| Тонкий поворот колесом | `Shift + Alt + колесо` — 0.2° |
| Сброс угла | двойной клик по маркеру вращения |
| Размер/перенос | ручки по углам и серединам сторон (вдоль повёрнутых осей) |
| Пропорции | `Shift` + перетаскивание угловой ручки |
| Копирование | как обычно — в буфере уже выровненное изображение |

При угле 0° интерфейс полностью совпадает со штатным Spectacle. Маркер вращения
виден только при выделенной области. Подпись угла у края экрана прижимается, чтобы
не обрезаться.

## Сборка и установка

```bash
./build.sh          # сборка (TESTS=1 ./build.sh — с тестами)
./install.sh        # установка рядом с системным Spectacle
./uninstall.sh      # удаление (системный Spectacle остаётся)
```

Установка кладёт всё в `$HOME/.local` (по умолчанию): бинарник `spectacle`,
иконку, D-Bus-сервис, настройки-миграции. Если системный пакет `kde-spectacle`
ещё установлен — обе версии сосуществуют, и появляется отдельный пункт меню
**«Spectacle Plus»**; если системный удалён (как сделано на этой машине) —
остаётся одна запись «Spectacle», которая и есть доработанная версия, а привычные
`Print Screen` / `Meta+Print` / `Shift+Print` продолжают работать и открывать её.

### Горячая клавиша

Временно: запускать «Spectacle Plus» из меню или `~/.local/bin/spectacle`.
Постоянно: *Параметры системы → Сочетания клавиш → Создать собственное
сочетание → Команда* — `~/.local/bin/spectacle` (или действие из пункта меню).
Привычная `Print Screen` остаётся у системного Spectacle, пока не решите иначе.

### Откат к оригиналу

`./uninstall.sh` — удаляет только установленные файлы; системный Spectacle
работал и работает независимо.

## Технические подробности

- Исходники: тег `v23.08.5` + единственный патч Ubuntu (`fix-%t-pattern-in-fullscreen-captures`).
- Ядро поворота: `src/Gui/RotatedCrop.h` (чистые функции: поворот, вырезка одним
  ресемплингом, аффинное смещение аннотаций) + юнит-тесты `tests/RotationTest.cpp`.
- Интеграция: `Selection.rotation`, `SelectionEditor` (маркер, колесо, resize вдоль осей),
  `ImageCaptureOverlay.qml` (рамка, ручки, затемнение с дыркой), `AnnotationDocument`
  (поворот слоя аннотаций).
- Ход работ и грабли: `docs/STATUS.md`, `docs/ARCHITECTURE.md`; ТЗ: `docs/TZ.md`.

### Известные ограничения

- Лупа при повороте показывает неповёрнутые пиксели.
- Угол не запоминается между запусками (запоминается только область).
- Проверено на двух мониторах (2560×1440 + 1920×1080, выделение через стык —
  корректно); смешанный DPI на разных экранах — на устройстве.

### Отладочные переменные (запуск из шелла без авторизации KWin)

```bash
SPECTACLE_DEBUG_SELECTION="700,300,900,600,17" ./build/bin/spectacle  # выделение + угол
SPECTACLE_DEBUG_ANNOTATE=1 ...                                        # линия вдоль верхней стороны
SPECTACLE_DEBUG_DUMP=1 ...                                            # рендер экспорта в /tmp/export_render.png
```

---

<details>
<summary>Апстримовский README (Spectacle — The KDE Screenshot Utility)</summary>

Spectacle is a screenshot taking utility for the KDE desktop. Spectacle
can also be used in non-KDE X11 desktop environments.

Spectacle is developed under the KDE umbrella and uses KDE infrastructure
for development. Please see the file CONTRIBUTING for details on coding style
and how to contribute patches. The recommended way of contributing patches is
via KDE's instance of GitLab at https://invent.kde.org/graphics/spectacle.

Spectacle is released by KDE's release service and has three major releases
every year (YY.MM). Bugs: https://bugs.kde.org/

</details>