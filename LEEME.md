# SLIMED 0.2

Sampler por capas (A y B) con cortes, pitch, filtros, saturación de cinta y 16 pads.
Mascota: Gloop, que da botes cada vez que tocas un pad.

## Compilar
Requisitos: CMake 3.22+, Git e internet (la primera vez descarga JUCE).
- Windows: Visual Studio 2022 con "Desarrollo para el escritorio con C++"
- macOS: Xcode (genera VST3 y AU)

    cmake -B build
    cmake --build build --config Release

Resultado: build/SLIMED_artefacts/Release/VST3/SLIMED.vst3

## Instalar
- Windows: copia SLIMED.vst3 a C:\Program Files\Common Files\VST3
- macOS: /Library/Audio/Plug-Ins/VST3 (y AU en /Library/Audio/Plug-Ins/Components)
- FL Studio: Options > Manage plugins > Find installed plugins
- Ableton: Preferences > Plug-Ins > activar VST3 y Rescan

## Uso
- Arrastra un audio sobre la forma de onda de A o B, o usa Cargar.
- Auto chop detecta golpes; Iguales reparte 16 partes iguales.
- Arrastra un marcador para mover el corte del pad seleccionado.
- Pads: notas MIDI 36 a 51, o con el ratón.
- Layer elige qué slot suena: A, B o ambos.
- Gate: si está activo, el sonido se corta al soltar la tecla.

## Tempo y keylock
- BPM: se detecta al cargar el sample (aproximado). Si no acierta, corrígelo con el knob BPM.
- SYNC: el sample se reproduce al tempo del proyecto (FL Studio y Ableton envían el BPM al plugin).
- KEYLOCK: cambia la velocidad sin cambiar el tono. Desactivado, velocidad y tono van unidos, como un vinilo.

## Pendiente
Calidad del keylock en material muy percusivo; se puede mejorar con un algoritmo de fase.

## Licencia
JUCE es AGPLv3 o comercial. Revísala antes de distribuir o vender el plugin.

## GitHub
El repositorio incluye un workflow (.github/workflows/build.yml) que compila el plugin en Windows y macOS cada vez que haces push.
Entra en la pestaña Actions, abre la última ejecución y descarga el artefacto SLIMED-windows-latest o SLIMED-macos-latest.
