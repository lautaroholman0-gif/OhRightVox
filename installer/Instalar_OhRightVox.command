#!/bin/bash
# Doble clic: copia OhRightVox.vst3 a la carpeta de plugins del usuario
cd "$(dirname "$0")"
DEST="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$DEST"
rm -rf "$DEST/OhRightVox.vst3"
cp -R OhRightVox.vst3 "$DEST/"
xattr -cr "$DEST/OhRightVox.vst3" 2>/dev/null
echo "Listo. OhRightVox quedó instalado. Reiniciá Ableton."
sleep 3
