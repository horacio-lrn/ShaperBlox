# ShaperBlox

Plugin VST3 de modulación gráfica por curvas para Windows y macOS (inspirado en el concepto de ShaperBox 3, con código original).

## Estado: Fase 1 (completa, pendiente de compilación)

- Motor de curvas compartido (`source/ShapeCurve.*`): líneas, escalones y Bézier, con evaluación en tiempo real.
- Editor de curva: puntos arrastrables, handles Bézier, doble clic para añadir, clic derecho para borrar, modo de dibujo libre.
- Undo/redo (Ctrl/Cmd+Z, Ctrl/Cmd+Shift+Z), copiar y pegar la curva (Ctrl/Cmd+C, Ctrl/Cmd+V), y generación aleatoria.
- Presets de onda (Flat, Ramp Up, Saw Down, Triangle, Square, Gate).
- Parámetros: Amount, Offset, Phase, Mix, Smooth.
- Temporización: modo Hz libre o sincronizado con el BPM del host (divisiones de 1/16 a 4 compases).
- Disparo: libre, por MIDI (note-on) o por audio (umbral en dB sobre la entrada).
- **VolumeShaper**: la curva controla la ganancia real del audio.

Pendiente: los demás módulos (Filter, Drive, Crush, Pitch, Liquid, Time, Noise, Reverb, Pan, Width).

## Compilación

Requiere CMake 3.22+ y un compilador C++17. JUCE se descarga automáticamente.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El VST3 se genera en `build/ShaperBlox_artefacts/Release/VST3/`.

## Aviso

Esta fase no ha sido compilada ni probada en FL Studio todavía. JUCE se usa bajo su licencia (GPLv3 o comercial según la distribución).
