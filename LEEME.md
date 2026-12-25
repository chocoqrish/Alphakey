# Alpha Key

## Obtener el plugin para Windows o Mac
1. Crea un repositorio en GitHub y sube el contenido de esta carpeta (incluida `.github`).
2. En la pestaña Actions, abre "build" y espera a que termine.
3. Descarga el archivo de tu sistema (KeyDetector-windows-latest o KeyDetector-macos-latest).

## Instalar el VST3
- Windows: copia `Alpha Key.vst3` a `C:\Program Files\Common Files\VST3`
- Mac: copia `Alpha Key.vst3` a `/Library/Audio/Plug-Ins/VST3` (AU: `.../Components`)

El compilado de Mac no está firmado; macOS puede bloquearlo la primera vez.

## Uso
Ponlo como efecto en la pista del sample y reprodúcelo. Muestra la tonalidad apenas es estable y sigue afinando hasta los 16 segundos.
También puedes arrastrar un archivo (WAV, AIFF, MP3, FLAC, OGG, M4A) sobre el plugin. Si aparece "Check by ear", confírmalo de oído.
Reset vuelve a escuchar.

Si tenías "Key Detector.vst3" instalado, bórralo antes de copiar el nuevo.
