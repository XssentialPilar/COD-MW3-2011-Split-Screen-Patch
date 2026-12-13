# Mandos PlayStation en MW3 local

MW3 Native Split Screen 1.0.0 incluye el módulo x86 MW3Pads, SDL3, Opus y los ajustes iniciales. Se cargan desde la carpeta **mw3-pads**. El instalador conserva los perfiles y el archivo **pads.ini** existente. Para consultar los valores de fábrica abre **pads.default.ini**.

## Qué esperar

| Mando | Identificación y conexión | Funciones que puede usar el juego |
| --- | --- | --- |
| DualShock 2 y adaptadores PS1/PS2 | Mapeos de SDL y adaptadores identificados. El mando original necesita un adaptador | Botones y ejes. La vibración y la lectura de presión dependen del adaptador y del controlador |
| Sixaxis y DualShock 3 | USB o Bluetooth con un controlador compatible. Pueden anunciar el mismo modelo | Acelerómetro y lectura de presión si se exponen. Vibración en DS3. Para Sixaxis usa el perfil sin motores |
| DualShock 4 | Primera y segunda revisión, USB, Bluetooth y adaptador Sony | Vibración, luz, giroscopio, acelerómetro, clic y dos contactos táctiles según el dispositivo |
| DualSense | USB o Bluetooth con identificación Sony | Funciones anteriores, botón del micrófono asignable, resistencia en L2 y R2, háptica por USB compatible y transporte Bluetooth experimental para háptica y sonido |
| DualSense Edge | Identificación propia por USB o Bluetooth | Añade palancas traseras y botones Fn si el firmware los entrega por separado |

El módulo admite cuatro mandos PlayStation y el juego asigna dos plazas. El primer dispositivo que controla el menú puede ser J1. El otro jugador se une con Cruz o Tab. Para prepararse entre oleadas se usa la cruceta arriba, la tecla de PC configurada para `skip` (F5 por defecto) o la división del teclado numérico si J2 comparte el teclado. Los botones Select y Start se presentan como tales en PS2 y PS3. PS4 usa Share y Options, y PS5 usa Create y Options.

La identidad depende de lo que publica Windows. Una aplicación que expone únicamente un mando virtual de Xbox impide identificar el modelo de PlayStation y sus sensores. Si expone a la vez el mando virtual y el físico, puede haber entradas duplicadas. En ese caso conviene utilizar solo una vía de entrada para este juego. El módulo no instala controladores ni modifica Steam Input, el emparejamiento, los perfiles internos del Edge o la configuración de audio del sistema.

## Opciones dentro del juego

En **Opciones → Controles**, desde el menú principal o la pausa, puedes elegir **Vibración** y alternar **Sí** y **No**. La selección es común para este ejecutable y se conserva en `mw3-pads/pads.ini`, sección `[Controls]`. Las órdenes de cada jugador se calculan y se envían por separado. Las dos partidas y los perfiles de prueba mantienen sus propios archivos.

- **Barra de luz** aparece con un mando compatible a partir del DualShock 4. J1 usa azul y J2 ámbar. Al recibir daño, la luz tiende al rojo. Con 30 puntos de salud o menos, pulsa en rojo. Los efectos de partida se detienen al perder el foco o pausar.
- Un DualSense o Edge identificado por modelo, dispositivos físicos de Windows, sensores y panel táctil permite mostrar **Gatillos adaptativos**, **Apuntar con giroscopio** y **Gestos del panel táctil**. Elegir un modelo manualmente en el INI no basta para activar estas funciones. Un dispositivo que oculte esos datos podría no ser reconocido.
- **Respuesta háptica** utiliza los eventos de juego para sintetizar dos canales de vibración. Requiere activar **Vibración**. Si la vía avanzada falla, se solicita vibración convencional cuando el mando la ofrece. Si la conexión acepta los paquetes y no se siente el efecto, desactiva **Respuesta háptica** para usar los motores compatibles.
- **Altavoz del mando** y **Auriculares Bluetooth** son alternativas para el DualSense y Edge conectados por Bluetooth. Están desactivadas inicialmente. Los auriculares se conectan a la toma del mando. Solo se duplica la salida de este juego durante la partida. No se cambia el dispositivo de Windows, no se transmite el sonido de otras aplicaciones y no se captura el micrófono. Se necesita la captura por proceso de Windows, compilación 20348 o posterior.
- El catálogo nativo contiene los 136 gráficos de PlayStation. Las variantes con acción asociada aparecen según el modelo y el contexto. Los diseños sin acción permanecen disponibles mediante `[PS:nombre]`, con los identificadores de [index.json](../assets/playstation/index.json).

### Bluetooth experimental

Sony documenta el uso por cable de la háptica y del conector de auriculares en PC. La vía inalámbrica de esta versión es experimental. No hay confirmación física con DualSense ni Edge. El código genera paquetes de háptica estéreo PCM de 3 kHz y audio Opus de 48 kHz. Las pruebas locales verifican el formato, el CRC, la decodificación de audio y la apertura de WASAPI. No prueban la respuesta del firmware ni la sincronización del sonido con el mando. Para omitir esta vía, usa `BluetoothHaptics=0` y vuelve a conectar el dispositivo.

## Configuración por mando

El archivo activo es `Juego/mw3-pads/pads.ini`. Se lee al conectar el mando. El registro `pads.log` muestra las funciones disponibles, el tipo de enlace y un identificador basado en la ruta del dispositivo. La enumeración interna del registro puede diferir de J1 o J2. Un cambio de puerto USB o de transporte puede cambiar el identificador. La sección específica del dispositivo tiene prioridad sobre la del modelo y los valores de `[Default]`.

Ejemplo para un DualShock 4 de segunda revisión

```ini
[054C:09CC]
Gyro=65
Swipes=1
Vibration=90
```

- `Gyro` y `Tilt` admiten 0–200. Ambos empiezan desactivados. Con L2 presionado, el giroscopio ajusta la cámara. Si se desactiva o no está disponible, se puede habilitar la inclinación mediante el acelerómetro.
- `Swipes=1` convierte un deslizamiento de un dedo en una pulsación de cruceta. El clic táctil equivale a Share o Create. Las lecturas de dos dedos y la presión de botones se registran en el estado del mando. MW3 sigue tratando los botones frontales como digitales.
- `Vibration` admite 0–150, con 100 como valor inicial. `Adaptive` admite 0–100 y empieza en 75. Cero desactiva el efecto correspondiente. `Lights=0` omite las luces asignadas por el mod. La entrada y la vibración se procesan por separado para cada jugador. Tras 150 ms sin órdenes vigentes se solicita el cese de los efectos.
- `USBHaptics=1` habilita la síntesis de pulsos a partir de eventos del juego en los dos canales traseros de una salida USB de cuatro canales a 48 kHz. Solo se usa una salida activa con el mismo identificador de contenedor físico que el mando. Admite flotante de 32 bits y PCM de 16 bits. La señal de los canales delanteros es cero. Si la comprobación falla o se pierde la salida, se intenta la vibración convencional. En Bluetooth se usa el transporte descrito arriba o la vibración convencional.
- `RearRight`, `RearLeft`, `FnRight`, `FnLeft`, `TouchClick` y `MicButton` aceptan los valores de la tabla. La asignación del botón del micrófono no cambia el silencio del sistema. Si las palancas del Edge ya duplican botones en el perfil del mando, el valor 0 desactiva la asignación adicional.
- `Model` acepta `Auto`, `DS2`, `Sixaxis`, `DS3`, `DS4`, `DS4v2`, `DS4Adapter`, `DualSense`, `Edge` u `Off`. Off excluye ese dispositivo del módulo SDL. La vía anterior WinMM puede seguir disponible. Para corregir una identificación, copia la sección completa entre corchetes de `pads.log` y añade el modelo correcto. Un adaptador sin mapeo puede requerir una línea de SDL en `mw3-pads/gamecontrollerdb.txt` antes de poder usar un perfil.

| Valor | Función | Valor | Función |
| --- | --- | --- | --- |
| 0 | Desactivado | 16 | Start u Options |
| 1, 2, 4, 8 | Arriba, abajo, izquierda, derecha | 32 | Select, Share o Create |
| 64, 128 | L3, R3 | 256, 512 | L1, R1 |
| 4096, 8192 | Cruz, círculo | 16384, 32768 | Cuadrado, triángulo |

## Verificación y límites

En la sesión de Resistance se identificó un DualShock 4 v2 por cable con giroscopio y acelerómetro activos, dos contactos táctiles disponibles y vibración dirigida a J1. No se midió físicamente la sensación de vibración. Las pruebas virtuales cubren dos mandos, sensores, contactos, salida háptica sintetizada, desactivación de gatillos, reconexión e independencia de los jugadores. Queda por probar el resto de modelos y enlaces físicos.

No todos los accesorios exponen sus funciones en Windows. El audio de voz, el altavoz, los auriculares y la programación interna de perfiles no forman parte del módulo. Los informes avanzados pueden requerir apagar y volver a encender el mando al pasar a una aplicación antigua.

## Compilar

Desde la raíz del proyecto, con PowerShell, tar, CMake, Ninja y LLVM-MinGW x86 disponibles, ejecuta `./pads/build.ps1 -Test`. El script descarga [SDL 3.4.22](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) y verifica el SHA-256 del paquete. Verifica también [libopus 1.6.1](https://opus-codec.org/downloads/) y lo enlaza estáticamente. Acepta `-Sdk` con la ruta local de i686-w64-mingw32 y `-Opus` con el árbol de fuentes que contiene `b32/libopus.a`. Copia `MW3Pads.dll`, `SDL3.dll`, `SDL3-LICENSE.txt`, `OPUS-LICENSE.txt` y `pads.ini` de `pads/bin` a `mw3-pads` junto al ejecutable generado con el soporte del menú local. Conserva las personalizaciones del archivo INI.

## Referencias técnicas

- [Captura de audio por proceso en Windows](https://learn.microsoft.com/en-us/samples/microsoft/windows-classic-samples/applicationloopbackaudio-sample/).
- [Transporte experimental de háptica y audio](https://github.com/hbashton/DS4Windows/blob/main/docs/dualsense-bluetooth-audio-haptics.md) y [enrutamiento de altavoz y auriculares](https://github.com/Kodzinho/DualSense-Bluetooth-Audio).

- Sony describe las conexiones y los límites de la háptica de [DualSense en Windows](https://www.playstation.com/en-gb/support/hardware/pair-dualsense-controller-bluetooth/) y la compatibilidad del [DualSense Edge](https://www.playstation.com/en-us/support/hardware/dualsense-edge-other-devices/).
- Nefarius documenta la [identidad USB compartida de los adaptadores PS2](https://docs.nefarius.at/projects/DsHidMini/v3/PS1-PS2-USB-Adapters/) y los [modos HID de PS3](https://docs.nefarius.at/projects/DsHidMini/v3/HID-Device-Modes-Explained/). Windows permite consultar el [descriptor del puerto](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/usbioctl/ni-usbioctl-ioctl_usb_get_node_connection_information_ex).
- SDL publica la [compatibilidad PS3](https://wiki.libsdl.org/SDL3/SDL_HINT_JOYSTICK_HIDAPI_PS3), los [informes avanzados](https://wiki.libsdl.org/SDL3/SDL_HINT_JOYSTICK_ENHANCED_REPORTS), la [actualización desde otro hilo](https://wiki.libsdl.org/SDL3/SDL_UpdateGamepads) y un [ejemplo de efectos de gatillos](https://github.com/libsdl-org/SDL/blob/release-3.4.22/test/testcontroller.c).
- Como referencia técnica para la separación de canales se consultó [DualSense Haptics](https://github.com/sendement/dualsense-haptics). Esta implementación usa WASAPI en Windows.
