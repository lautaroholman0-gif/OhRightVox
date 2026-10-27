# OhRightVox — cadena de voz VST3 (v7)

Plugin VST3 para macOS hecho con JUCE y CMake. CMake descarga JUCE al compilar.

## Cadena (de izquierda a derecha)
- INPUT GAIN + medidor estéreo con zona óptima para voz (-18 a -12 dB)
- NOISE GATE y PARAMETRIC EQ de 5 puntos
- DE-ESSER (AMOUNT + FREQUENCY + botón SOLO para escuchar la banda)
- FET-76 Compressor (Input en %, Output, Attack, Release, ratio), estilo 1176
- OPTO-2A Compressor (gain, peak reduction, compress/limit), estilo LA-2A
- TUBE-1A EQ, estilo Pultec EQP-1A (low boost/atten, high boost/bandwidth/atten)
- DELAY (en ms o SYNC al tempo del DAW) y REVERB (plate, hall, room, ambience), cada uno con botón de encendido; el MIX no sube el volumen; el Tube EQ va antes de ellos
- OUTPUT TRIM + medidor estéreo

## Compilar
1. Abrí Terminal y entrá a esta carpeta: `cd /ruta/a/OhRightVox_v7`
2. `chmod +x build_mac.sh` y después `./build_mac.sh`
3. Reiniciá Ableton y buscá OhRightVox.

Nota: es un prototipo. Los equipos están inspirados en los originales, no son copias exactas.

## Presets
Barra arriba a la derecha: elegí con el menú o con < >, GUARDAR crea uno tuyo y BORRAR elimina el tuyo elegido.
Los tuyos se guardan en ~/Library/Application Support/OhRightVox/Presets.

## Novedad v7: módulo SFX
Antes del Delay/Reverb: 8 capas combinables (Double, Chorus, Wide, Slap, Oct Up, Oct Down, Lo-Fi, Tape) con MIX, WIDTH, MOTION y TONE.

Delay y Reverb tienen LOW CUT y HIGH CUT (EQ de tono) para hacerlos más oscuros o brillantes.

## Instalación más fácil (v7)
- **Sin Terminal:** hacé doble clic en `Instalar.command` (clic derecho > Abrir la primera vez). Compila e instala solo.
- **.dmg:** subí esta carpeta a GitHub; la pestaña Actions > "Crear instalador macOS" genera `OhRightVox.dmg` (Apple Silicon + Intel).
