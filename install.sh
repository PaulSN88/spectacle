#!/bin/bash
# Установка Spectacle Plus РЯДОМ с системным Spectacle:
#   - бинарник и данные в $HOME/.local (системный пакет не трогается);
#   - отдельный пункт меню «Spectacle Plus» (org.kde.spectacle-plus.desktop);
#   - D-Bus-сервис org.kde.Spectacle активирует нашу копию (Exec — абсолютный путь).
# Повторный запуск идемпотентен.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"

./build.sh
# cmake --install может пропустить копию бинарника («up-to-date» по размеру+времени) —
# удаляем целевой файл, чтобы установка гарантированно скопировала свежий
rm -f "$HOME/.local/bin/spectacle"
cmake --install build

APPDIR="$HOME/.local/share/applications"
SRC="$APPDIR/org.kde.spectacle.desktop"
DST="$APPDIR/org.kde.spectacle-plus.desktop"
# отдельный пункт меню «Spectacle Plus» нужен, только пока рядом стоит системный
# Spectacle; если его удалили — остаётся одна запись «Spectacle» (наша копия)
if [ -f /usr/share/applications/org.kde.spectacle.desktop ] && [ -f "$SRC" ]; then
    sed 's/^Name=Spectacle$/Name=Spectacle Plus/' "$SRC" > "$DST"
fi

kbuildsycoca5 >/dev/null 2>&1 || true

echo
echo "Установлено:  $HOME/.local/bin/spectacle"
echo "Меню:         Spectacle Plus"
echo "Системная:    /usr/bin/spectacle (не тронута)"
echo "Откат:        ./uninstall.sh"