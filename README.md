# ShaperBlox

Plugin VST3 de modulación gráfica por curvas para Windows y macOS.

## Estado: Fase 1 (completa, pendiente de compilación)

- Motor de curvas compartido (`source/ShapeCurve.*`): líneas, escalones y Bézier, con evaluación en tiempo real.
- Editor de curva: puntos arrastrables, handles Bézier, doble clic para añadir, clic derecho para borrar, modo de dibujo libre.
- Undo/redo (Ctrl/Cmd+Z, Ctrl/Cmd+Shift+Z), copiar y pegar la curva (Ctrl/Cmd+C, Ctrl/Cmd+V), y generación aleatoria.
- Presets de onda (Flat, Ramp Up, Saw Down, Triangle, Square, Gate).
- Parámetros: Amount, Offset, Phase, Mix, Smooth.
- Temporización: modo Hz libre o sincronizado con el BPM del host (divisiones de 1/16 a 4 compases).
- Disparo: libre, por MIDI (note-on) o por audio (umbral en dB sobre la entrada).
- **VolumeShaper**: la curva controla la ganancia real del audio.
- Visualización de la señal de salida detrás de cada curva.

## Estado: Fase 2 (en curso)

Cadena de procesado: Volume → Filter → Drive → Crush. Cada módulo tiene su propia curva.

- **FilterShaper:** low-pass, high-pass, band-pass y notch con resonancia (SVF TPT). La curva modula la frecuencia de corte en escala logarítmica de 20 Hz a 20 kHz.
- **DriveShaper:** soft, hard clip, wavefold y saturación asimétrica, con la curva controlando la cantidad de drive (0 a 40 dB).
- **CrushShaper:** reducción de bits, de sample rate, o ambos, con la curva controlando la profundidad.

Parámetros de cada módulo: `Base` (valor fijo), `Depth` (cuánto de la curva se aplica, mezclando entre Base y la curva) y `Mix` (dry/wet). Los módulos Filter, Drive y Crush empiezan en bypass (Mix = 0).

## Estado: Fase 3 (en curso)

Cadena completa: Pitch → Volume → Filter → Drive → Crush → Reverb → Pan → Width.

- **PitchShaper:** pitch shifter granular de dos cabezales. La curva controla la transposición entre −24 y +24 semitonos. Las curvas en rampa dan glides y las de escalón dan arpegios. Introduce latencia, que se declara al host.
- **ReverbShaper:** reverb tipo Freeverb. La curva modula el decay.
- **PanShaper:** paneo de potencia constante y efecto Haas (retardo de la derecha controlado por la curva).
- **WidthShaper:** anchura Mid/Side, de 0 (mono) a 2x (expandido).

Limitaciones de esta versión:
- El pitch shifter no conserva formantes. Es la mejora pendiente.
- El reverb no tiene ducking todavía.

## Estado: Fase 4 (en curso, pendiente de compilación)

Cadena completa: Time → Pitch → Volume → Filter → Drive → Crush → Liquid → Reverb → Pan → Width → Noise.

- **LiquidShaper:** phaser de 4 etapas allpass o flanger con retardo modulado y realimentación. La curva controla la frecuencia de los notches (phaser) o la profundidad del retardo (flanger).
- **TimeShaper:** motor de lectura variable sobre 4 s de audio. Modos: Stutter (bucle de la última porción), Reverse (bucle invertido), Tape-stop (la curva controla la velocidad hasta parar), Scratch (velocidad bipolar en bucle) y Half-time. La curva decide cuándo se activa el bucle (por encima de 0.5) en Stutter y Reverse.
- **NoiseShaper:** white, pink, vinyl (crepitar) y hiss. La curva modula la amplitud entre −60 y 0 dB, escalada por Amount.

Limitaciones de esta versión:
- Time usa interpolación lineal y los cambios de bucle pueden producir clics. Se pulirá tras probarlo.
- El módulo Time no está sincronizado con el BPM todavía.

## Seguidor de envolvente (todos los módulos)

Cada módulo tiene su propio seguidor de envolvente, que mide el nivel de entrada y modifica la curva del efecto:

- **Env Mode:** Off (sin efecto), Follow (el efecto sigue al sonido de entrada) o Duck (el efecto baja cuando suena la entrada).
- **Attack:** 0.1 ms – 500 ms. Velocidad con la que el seguidor sube.
- **Hold:** 0 – 1 s. Tiempo que mantiene el valor antes de liberar.
- **Release:** 1 ms – 2 s. Velocidad con la que el seguidor baja.
- **Threshold:** −60 a 0 dB. Nivel a partir del cual el seguidor reacciona. Alcanza el máximo 30 dB por encima del umbral.
- **Sensitivity:** ±12 dB. Ganancia aplicada a la detección.
- **Env Amount:** 0 – 100 %. Cuánto domina el seguidor sobre la curva.

Follow y Duck se han unido en un selector (Off / Follow / Duck) en lugar de dos interruptores independientes.

## Funciones generales (tanda 1)

- **Activar y desactivar módulos:** botón On en la cabecera de cada pestaña. Un módulo desactivado pasa la señal sin procesar.
- **Input Gain y Output Gain:** ±24 dB.
- **Master Dry/Wet:** mezcla la señal original con la procesada en la salida.
- **Compresor:** después de la cadena, con Threshold, Ratio, Attack, Release y Makeup.
- **Medidor de CPU:** porcentaje del tiempo de proceso frente al tiempo real del bloque.
- **Guardar y cargar presets:** archivos `.shbx` con todos los parámetros y las curvas.
- **Automatización:** todos los parámetros son automatizables desde el DAW (FL Studio) por defecto.

## Rack de efectos

- El rack empieza vacío. El botón **+ Add effect** muestra los efectos que aún no están en el rack. Al elegir uno, se añade su pestaña.
- Cada efecto solo puede estar una vez. **Remove effect** lo quita del rack. Su curva y sus ajustes se conservan por si lo vuelves a añadir.
- Un efecto solo se procesa si está en el rack y activado (On).
- Los presets guardados antes de esta versión no tienen efectos en el rack: hay que añadirlos de nuevo.

## Herramientas del LFO

- **Point:** clic en vacío para añadir un punto. Arrastra un punto para moverlo en el tiempo y en la vertical (los extremos solo se mueven en vertical). Clic derecho para borrar.
- **Curve:** convierte en Bézier el segmento que sale del punto pulsado. Arrastra los handles para dar forma. La rueda del ratón sobre el segmento seleccionado ajusta la tensión: curva cóncava, S o convexa.
- **Step:** pinta escalones sobre una rejilla de 1/16 de ciclo. Mantén pulsado y arrastra para crear gates, patrones rítmicos o cortes abruptos.
- **Free:** dibujo a mano alzada mientras mantienes el botón pulsado.
- **Dup:** repite el dibujo dos veces dentro del ciclo. La copia ocupa la segunda mitad de la fase.

## Temporización por efecto

Cada pestaña del rack tiene su propia temporización: **Time** (Hz o Sync BPM), **Division** (en modo Sync) y **Rate (Hz)** (en modo Hz). Así puedes combinar efectos a tiempos distintos, por ejemplo un filtro a 1 bar y un drive a 1/6 de Hz.

**Trigger** y **Trig threshold** son comunes a todos los módulos. Offset, Phase y Smooth también son globales.

Los presets antiguos pierden la temporización global anterior y usan los valores por defecto de cada pestaña.

## Anti-Click (transiciones suaves)

Controles en la fila del compresor: interruptor **Anti-click** (activado por defecto), **Smoothing** (Low 0.5 ms, Medium 2 ms, High 5 ms o Custom) y **Custom ms** (0.05 a 50 ms).

Qué hace:
- **Limitación de pendiente de cada curva:** la señal que llega al efecto no puede cambiar más de un tiempo fijo por muestra. Así un salto de la curva se convierte en una rampa corta. La curva dibujada no cambia. Los cambios pequeños pasan sin tocar, así que el suavizado actúa solo donde hay discontinuidades.
- **Fundido de entrada y salida de cada módulo:** al activar, desactivar, añadir o quitar un efecto, su señal se funde durante el mismo tiempo.
- **Micro-fundido en TimeShaper:** en los saltos de lectura (inicio y fin de bucle, cambio de loop, reinicio de posición) la lectura anterior se funde con la nueva.

Lo que no toca: la señal completa (no hay fade general), los transitorios, las formas cuadradas del LFO (a Low y Medium son de milisegundos), la fase y el BPM.

Limitación: los cambios de Dry/Wet interno de un módulo siguen aplicándose por bloque. Si los automatizas de forma brusca, puede oírse un pequeño salto.

## Reset del visualizador

El botón **Reset** en la esquina superior derecha de cada curva reinicia el procesado: borra los buffers de retardo, reverb, pitch, time y phaser, y los seguidores de envolvente, y limpia el visualizador. No cambia la curva dibujada ni los parámetros. Úsalo si el visualizador se queda congelado o el sonido se queda en silencio tras un feedback extremo.

El plugin también se protege solo: si un módulo produce valores no válidos (NaN o infinito), el bloque se silencia y el estado se reinicia automáticamente.

## Orden del rack

Arrastra un efecto en la barra del rack para cambiar el orden en que se procesa. El orden se guarda con el preset.

Por defecto: Time → Pitch → Volume → Filter → Drive → Crush → Liquid → Reverb → Pan → Width → Noise.

Pendiente de siguientes tandas:
- Rack con orden de efectos modificable por arrastre (requiere reconstruir la cadena de procesado dinámicamente).
- Sidechain externo (requiere un segundo bus de entrada en el plugin).
- Undo/redo global (hoy solo funciona dentro de cada curva).
- Mapeo de control MIDI (CC) a parámetros. Hoy el MIDI solo dispara los ciclos.
- Osciloscopio dedicado. Hoy la señal se ve de fondo en cada curva.


## Presets de fábrica

Selector **Factory** en la fila de Anti-Click. Carga la configuración completa (rack, curvas, parámetros) y reemplaza la actual:

- **Trance Gate:** Volume en cuadrada de 1/8.
- **Stutter Glitch:** TimeShaper en Stutter sobre cuadrada de 1/4.
- **Tape Stop:** TimeShaper en Tape-stop con diente de sierra de 1 compás.
- **Filter Sweep:** filtro paso bajo con barrido triangular de 1 compás.
- **Dub Space:** reverb y paneo con Haas.
- **Phaser Wash:** phaser sobre triangular de 1/4.
- **Vinyl Dust:** capa de crepitar constante.
- **Bitcrush Pulse:** bits y frecuencia en pulsos de 1/4.

## Pruebas (checklist para FL Studio)

Estas pruebas hay que hacerlas en el DAW, porque la compilación automática no las cubre:

1. Cargar el VST3 en FL Studio (Windows y macOS) y abrir la interfaz sin errores.
2. Cargar cada preset de fábrica: suena sin clicks, el rack muestra los efectos esperados y el visualizador se mueve.
3. Añadir y quitar efectos, cambiar su orden arrastrando las pestañas, activar y desactivar cada uno.
4. Temporización por efecto: dos efectos a distintos tiempos (Sync 1 bar y Hz) suenan independientes.
5. Trigger MIDI y Audio: el disparo reinicia el LFO de todos los módulos.
6. Anti-Click ON/OFF en Low, Medium, High y Custom: los clicks desaparecen sin perder transitorios ni los cortes de los gates.
7. Botón Reset: el visualizador se reinicia y el sonido vuelve tras un feedback extremo.
8. Guardar y cargar preset propio (.shbx) y reabrir el proyecto de FL Studio: el estado se restaura igual.
9. Automatización desde FL Studio de un parámetro de un efecto.
10. Medidor de CPU razonable con el rack completo.

## Instalación

Descarga el artefacto de GitHub (ShaperBlox-Windows o ShaperBlox-macOS). Copia la carpeta `ShaperBlox.vst3` en:

- Windows: `C:\Program Files\Common Files\VST3\`
- macOS: `/Library/Audio/Plug-Ins/VST3/`

Después vuelve a escanear plugins en FL Studio.

## Compilación

Requiere CMake 3.22+ y un compilador C++17. JUCE se descarga automáticamente.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El VST3 se genera en `build/ShaperBlox_artefacts/Release/VST3/`.

## Aviso

Esta fase no ha sido compilada ni probada en FL Studio todavía. JUCE se usa bajo su licencia (GPLv3 o comercial según la distribución).
