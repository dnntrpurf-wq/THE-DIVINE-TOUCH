# Registro de desarrollo — 2026-12-31
Entorno: Linux x86_64, GCC 13, CMake 3.28, JUCE 8.0.8. Sin MSVC (descarga bloqueada).

Errores encontrados y corregidos:
1. Choque de nombres con juce::Reverb y juce::AudioData al compilar.
2. Modo AUDIO FILE salía en silencio (marca "clear" de AudioBuffer). Detectado por Tests/Snapshot.cpp.
3. La curva no se actualizaba al automatizar SUAVE; el estado de filtros se reservaba en el hilo de audio.

Verificado en Linux:
- EngineTests: 0 fallos (8 efectos a 44.1 y 96 kHz, regiones, orden, colas, stems, WAV 16/24/32, errores).
- Snapshot: 0 fallos (carga, reproducción, bypass, estado, presets, duplicar/quitar/reordenar).
- pluginval nivel 5 sobre el VST3 de Linux: SUCCESS.

No verificado: compilación Windows, flujo de GitHub Actions, instalador, DAWs, calidad de sonido de oído,
CPU y memoria, interacción manual con ratón, diálogos de exportación y presets.
