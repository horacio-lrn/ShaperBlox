# ShaperBlox

Plugin VST3 de modulación gráfica por curvas para Windows y macOS (inspirado en el concepto de ShaperBox 3, con código original).

## Estado: Fase 1

- Motor de curvas compartido (`source/ShapeCurve.*`): líneas, escalones y Bézier; evaluación en tiempo real.
- Editor de curva con puntos arrastrables y doble clic para añadir puntos.
- Presets de onda (Flat, Ramp Up, Saw Down, Triangle, Square, Gate).
- **VolumeShaper** (parcial): la curva controla la ganancia real del audio, con Amount, Length, Offset y Mix.

Pendiente en fases siguientes: sincronización con BPM y modo Hz, disparo MIDI y por audio, undo/redo, copiar/pegar, generación aleatoria, suavizado configurable, y los demás módulos (Filter, Drive, Crush, Pitch, Liquid, Time, Noise, Reverb, Pan, Width).

## Compilación

Requiere CMake 3.22+ y un compilador C++17. JUCE se descarga automáticamente.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El VST3 se genera en `build/ShaperBlox_artefacts/Release/VST3/`.

## Aviso

Esta fase no ha sido compilada ni probada en FL Studio todavía. JUCE se usa bajo su licencia (GPLv3 o comercial según la distribución).
