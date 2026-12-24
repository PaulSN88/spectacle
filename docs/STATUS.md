# Статус работ

## Этап 1 — исследование и сборка: ✅ выполнен (2026-12-24)

- Форк: https://github.com/PaulSN88/spectacle (public, parent KDE/spectacle).
- Ветка `rotate-capture` от тега `v23.08.5`; перенесён единственный патч Ubuntu
  (`fix-%t-pattern-in-fullscreen-captures`), дерево больше не отличается от 23.08.5-0ubuntu3.
- Архитектура описана в docs/ARCHITECTURE.md; точки изменения поворота определены.
- Зависимости сборки установлены (список в ARCHITECTURE.md); сборка и запуск — см. ниже.

### Проверки

- `cmake -B build` + `cmake --build build -j` — успешно, предупреждения только штатные
  (SpectacleWindow.cpp:540, InlineMessage binding loop — есть и в оригинале).
- Установка: `cmake --install build` → `~/.local/bin/spectacle`, desktop-файл и иконки.
- Запуск под Wayland (GUI): оверлей открывается, D-Bus `org.kde.Spectacle` отвечает,
  вызов `FullScreen` → сигнал `ScreenshotTaken`, в буфере PNG 2560×1440 (полный экран).
- ⚠️ Режим `-b` (headless) не авторизуется KWin на скриншот — **одинаково у нашей
  сборки и у системного /usr/bin/spectacle** из этого шелла; в GUI-режиме работает.
  Не регрессия этапа,учесть при автотестах: гонять через GUI+D-Bus.
- sudo — только через pkexec (GUI-диалог); apt update/list от root.

## Открытые вопросы

- Параллельная установка: переименовать desktop-файл/иконку/D-Bus сервис на этапе 7.
- Привычная горячая клавиша Print Screen занята системным Spectacle — менять после приёмки.