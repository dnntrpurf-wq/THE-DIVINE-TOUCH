# THE DIVINE TOUCH
## Obtener los binarios de Windows

### Opción A: GitHub Actions (sin instalar nada)
1. Crea un repositorio en GitHub y sube todo el contenido de esta carpeta (incluida `.github`; GitHub Desktop sirve).
2. Pestaña **Actions** > **Windows build** > espera a que termine.
3. Descarga el artefacto **THE_DIVINE_TOUCH-windows**: contiene el instalador, el .vst3 y el .exe.

### Opción B: en tu PC
Instala Visual Studio 2022 (C++ para escritorio), CMake, Git e Inno Setup 6. Luego:

    cmake -S . -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release
    "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" Installer\setup.iss

En FL Studio: Options > Manage plugins > Find installed plugins.

## Estado de pruebas
Ver Documentation/DEVLOG.md. Probado solo en Linux; ningún DAW probado todavía.

## Licencias
JUCE 8 es AGPLv3 o licencia comercial. Antes de vender o distribuir, revisa los términos en juce.com y los del SDK VST3 de Steinberg.
