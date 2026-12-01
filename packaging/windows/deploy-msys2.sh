#!/usr/bin/env bash
# Portable Windows ZIP for OccCube, built inside MSYS2 UCRT64.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$ROOT/build"
VERSION="${VERSION:-dev}"
VERSION="${VERSION//\//-}"
DIST_NAME="OccCube-${VERSION}-windows-x64"
DIST="$ROOT/dist/$DIST_NAME"

if [ ! -f "$BUILD/occcube.exe" ]; then
  echo "occcube.exe not found in $BUILD" >&2
  exit 1
fi

rm -rf "$DIST"
mkdir -p "$DIST"

cp "$BUILD/occcube.exe" "$DIST/"

WINDEPLOYQT=""
for candidate in windeployqt6 windeployqt; do
  if command -v "$candidate" >/dev/null 2>&1; then
    WINDEPLOYQT="$candidate"
    break
  fi
done
if [ -z "$WINDEPLOYQT" ]; then
  echo "windeployqt not found" >&2
  exit 1
fi

"$WINDEPLOYQT" --release --compiler-runtime --no-translations \
  --force --dir "$DIST" "$DIST/occcube.exe"

# QIcon loads SVG through the imageformat plugin, which is not always
# discovered automatically because it is loaded dynamically.
QTPATHS=""
for candidate in qtpaths6 qtpaths; do
  if command -v "$candidate" >/dev/null 2>&1; then
    QTPATHS="$candidate"
    break
  fi
done
if [ -n "$QTPATHS" ]; then
  QT_PLUGINS="$("$QTPATHS" --query QT_INSTALL_PLUGINS 2>/dev/null || true)"
  if [ -n "$QT_PLUGINS" ] && [ -f "$QT_PLUGINS/imageformats/qsvg.dll" ]; then
    mkdir -p "$DIST/imageformats"
    cp "$QT_PLUGINS/imageformats/qsvg.dll" "$DIST/imageformats/"
  fi
fi

# Collect MinGW/Qt/OpenCASCADE DLL dependencies recursively.
mapfile -t queue < <(find "$DIST" -type f \( -name '*.exe' -o -name '*.dll' \) -print)
i=0
while [ "$i" -lt "${#queue[@]}" ]; do
  file="${queue[$i]}"
  i=$((i + 1))
  while IFS= read -r dll; do
    [ -f "$dll" ] || continue
    base="$(basename "$dll")"
    [ -f "$DIST/$base" ] && continue
    case "$dll" in
      /ucrt64/*|/mingw64/*)
        cp "$dll" "$DIST/$base"
        queue+=("$DIST/$base")
        ;;
    esac
  done < <(ldd "$file" 2>/dev/null | awk '/=>/ {print $3}')
done

# Documentation and licenses.
cp "$ROOT/README.md" "$DIST/README.md"
if [ -f "$ROOT/LICENSE" ]; then
  cp "$ROOT/LICENSE" "$DIST/LICENSE"
fi
if [ -f "$ROOT/third_party/planegcs/LICENSE" ]; then
  cp "$ROOT/third_party/planegcs/LICENSE" "$DIST/LICENSE-planegcs.txt"
fi

cat > "$DIST/README-windows.txt" <<'TXT'
OccCube — Windows portable build.

Запуск: occcube.exe

В каталоге рядом с exe находятся Qt, OpenCASCADE и MinGW runtime DLL.
Если Windows не запускает приложение, проверьте, что каталог распакован
целиком и путь к нему не содержит недопустимых символов.
TXT

mkdir -p "$ROOT/dist"
( cd "$ROOT/dist" && rm -f "$DIST_NAME.zip" && zip -r "$DIST_NAME.zip" "$DIST_NAME" )

echo "Created $ROOT/dist/$DIST_NAME.zip"
