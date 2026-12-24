#!/bin/bash
# Удаление Spectacle Plus: всё, что установил install.sh (по манифесту cmake),
# плюс отдельный пункт меню. Системный Spectacle остаётся нетронутым.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"

MANIFEST="build/install_manifest.txt"
if [ -f "$MANIFEST" ]; then
    xargs -r rm -f < "$MANIFEST"
fi

rm -f "$HOME/.local/share/applications/org.kde.spectacle-plus.desktop"
rm -f "$HOME/.local/share/kglobalaccel/org.kde.spectacle-plus.desktop"

# подчистить опустевшие каталоги установки
find "$HOME/.local/share" "$HOME/.local/lib" "$HOME/.local/bin" -type d -empty -delete 2>/dev/null || true

kbuildsycoca5 >/dev/null 2>&1 || true

echo "Spectacle Plus удалён. Системный Spectacle: /usr/bin/spectacle"