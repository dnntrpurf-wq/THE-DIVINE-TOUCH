# THE DIVINE TOUCH — Manual (v0.1.0)
PROD. ERR3ONTHEBEAT

## Modos
- **LIVE INPUT**: procesa la señal del DAW. Las regiones no se aplican.
- **AUDIO FILE**: abre un WAV (OPEN AUDIO), reproduce, edita regiones y exporta.

## Onda
Selecciona un efecto y arrastra sobre la onda para crear una región. Arrastra la región o sus bordes para mover o redimensionar. Clic derecho la borra. Clic en la regla superior mueve el cursor. Rueda = desplazar, Ctrl+rueda = zoom. LOOP repite la última región.
Un efecto sin regiones actúa sobre todo el audio.

## Cadena
Hasta 10 efectos, procesados de izquierda a derecha. + CREATE añade; < > reordenan; DUPLICATE, RESET, REMOVE. El botón ON enciende o hace bypass de cada uno.

## Sidechain
Source: Curve (bombeo al tempo, dibujado en el editor), Envelope (la propia señal), External (entrada sidechain del host o SIDECHAIN FILE). Threshold, Attack, Release, Ratio y Knee actúan en Envelope/External. LARGO, SUAVE, BOMBEO y la división actúan en Curve.

## Stems
EXPORT STEMS: DRY_ORIGINAL, cada efecto solo, FULL_PROCESSED y CUSTOM_CHAIN (los marcados con IN CUSTOM CHAIN). 16/24/32 bits; frecuencia original, 44.1, 48, 88.2 o 96 kHz.
"Wet-only" = salida del efecto menos la señal original. En efectos no lineales (Demon, Phone, Pitch) no es una separación exacta: es la diferencia. Sumar stems no reconstruye la cadena completa.

## Multipista
RENDER TRACKS genera una pista por efecto encendido (cada uno solo), con M, S, volumen y EXPORT TRACK. ORIGINAL empieza en mute.

## Presets
9 de fábrica integrados. Los tuyos van en %APPDATA%\TheDivineTouch\Presets (las subcarpetas sirven para organizarlos). El botón ... renombra o borra. Un preset guarda la cadena completa, curvas y regiones.

## Limitaciones de esta versión
- Pitch y Demon añaden 2048 muestras de latencia cada uno (se informa al DAW). Es poco adecuado para monitorear grabando.
- El pitch es un phase vocoder sencillo: en intervalos grandes se oyen artefactos.
- AUTO solo iguala el volumen de salida al de entrada.
- RENDER TRACKS congela la ventana mientras calcula (audios largos).
- Undo de parámetros agrupa cambios por gesto; puede requerir más de una pulsación.
- No hay animaciones de transición. Los knobs no tienen ajuste propio de formas de interpolación por punto: SUAVE suaviza toda la curva.
- Exportar usa el tempo del último DAW conocido (120 BPM en standalone).
- El selector de dispositivo de audio del standalone está en el botón Options. Por defecto silencia la entrada para evitar acoples.
