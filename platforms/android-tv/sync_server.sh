#!/bin/sh
# Копирует сервер игры из ../../server в проект Android TV (там он запускается через Chaquopy).
# Запускается автоматически в GitHub Actions; руками нужен только при сборке в Android Studio.
set -e
cd "$(dirname "$0")"
S=../../server
A=app/src/main
mkdir -p "$A/python" "$A/assets"
cp "$S/server.py" "$S/game.py" "$A/python/"
rm -rf "$A/assets/web" "$A/assets/content"
cp -r "$S/web" "$A/assets/web"
cp -r "$S/content" "$A/assets/content"
echo "сервер скопирован в $A"
