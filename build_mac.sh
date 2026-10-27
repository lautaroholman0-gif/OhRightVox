#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

if ! command -v cmake >/dev/null 2>&1; then
  echo "ERROR: falta CMake. Instálalo primero; si usas MacPorts: sudo port install cmake"
  exit 1
fi
if ! command -v git >/dev/null 2>&1; then
  echo "ERROR: falta Git / Xcode Command Line Tools."
  exit 1
fi
if ! xcode-select -p >/dev/null 2>&1; then
  echo "ERROR: instala Xcode Command Line Tools con: xcode-select --install"
  exit 1
fi

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build --config Release --target OhRightVox_VST3 -j 4

echo
echo "Compilación terminada. Busca OhRightVox.vst3 en build/OhRightVox_artefacts/Release/VST3/"
echo "Si no se copió automáticamente, copia el bundle a:"
echo "  ~/Library/Audio/Plug-Ins/VST3/"
