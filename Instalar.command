#!/bin/bash
# Doble clic para compilar e instalar OhRightVox
cd "$(dirname "$0")"
clear
echo "=== OhRightVox: instalación ==="
echo
if ! xcode-select -p >/dev/null 2>&1; then
  echo "Falta Xcode Command Line Tools. Se abrirá la ventana de instalación de Apple."
  echo "Cuando termine, volvé a hacer doble clic en Instalar.command."
  xcode-select --install
  read -n 1 -s -r -p "Presioná cualquier tecla para cerrar..."; exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
  echo "Falta CMake. Instalalo con Homebrew (brew install cmake) o desde cmake.org y volvé a abrir este archivo."
  read -n 1 -s -r -p "Presioná cualquier tecla para cerrar..."; exit 1
fi
echo "Compilando (tarda unos minutos la primera vez)..."
if ./build_mac.sh; then
  DEST="$HOME/Library/Audio/Plug-Ins/VST3"
  mkdir -p "$DEST"
  SRC="build/OhRightVox_artefacts/Release/VST3/OhRightVox.vst3"
  if [ -d "$SRC" ]; then rm -rf "$DEST/OhRightVox.vst3"; cp -R "$SRC" "$DEST/"; fi
  xattr -cr "$DEST/OhRightVox.vst3" 2>/dev/null
  echo
  echo "LISTO. OhRightVox quedó instalado en: $DEST"
  echo "Reiniciá Ableton y buscalo en Plug-ins > VST3."
else
  echo; echo "Hubo un error al compilar. Sacale una captura a esta ventana y mandásela a Claude."
fi
echo
read -n 1 -s -r -p "Presioná cualquier tecla para cerrar..."
