# Pantalla dividida nativa para Modern Warfare 3 (2011)

El objetivo es que dos jugadores controlen personajes distintos y compartan una partida en el ejecutable de PC, con dos cámaras y dos HUD dentro de la misma ventana. La copia de interfaz añade la selección inicial del perfil de PC y la incorporación de J2 por mando. Las pruebas de Resistance dan de alta dos entidades y entregan órdenes sintéticas independientes. El control físico dentro de la partida, el guardado de méritos de J2 y la presentación de ambas vistas siguen en desarrollo.

## Instalación examinada

`C:\Program Files (x86)\Call of Duty - Modern Warfare 3`

| Archivo | Plataforma | SHA-256 |
| --- | --- | --- |
| `iw5sp.exe` | PE32 x86, base `0x400000` | `91948EEEAB3338F8855F8D03D26F9F0E934CBCD7F21D26B80211ED4C7D650397` |
| `iw5mp.exe` | PE32 x86, base `0x400000` | `741EA53EE4D2693F006383F23EEECBFC316447DF16D713BC15921B0A1CB9F067` |

Windows devuelve `HashMismatch` en la firma de ambos ejecutables. Los valores de esta tabla identifican la muestra local para reproducir el análisis. Para las pruebas dentro del juego hace falta una compilación verificable, y sus direcciones se deben volver a identificar si sus hashes difieren. Los archivos de instalación se examinaron en modo de lectura.

## Operaciones Especiales y Campaña

El flujo directo de generación de controles en `iw5sp.exe` pasa por `0x42C478 → 0x405CC0 → 0x57E5B0 → 0x57E480`. El salto de `0x405D1A` entrega el índice cero. La rutina posterior usa el índice para calcular una dirección, pero los datos del jugador 1 terminan justo donde comienza memoria de otro propósito. Las direcciones de esta tabla son VA de imagen preferida y desplazamientos en disco.

| VA | Offset | Bytes iniciales | Efecto |
| --- | --- | --- | --- |
| `0x405D18` | `0x005118` | `33 C0 E9 91 88 17 00` | Limpia EAX y salta a la rutina del historial |
| `0x57E5C1` | `0x17D9C1` | `2B 05 C8 8A A9 00` | Resta la marca de tiempo global |
| `0x57E5EE` | `0x17D9EE` | `69 DB 5C BE 00 00 81 C3 B0 63 B3 00` | Calcula `0xB363B0 + índice * 0xBE5C` |
| `0x57E609` | `0x17DA09` | `FF 80 70 10 00 00` | Incrementa el contador en `base + 0x1070` |
| `0x57E615` | `0x17DA15` | `83 E1 3F C1 E1 06` | Selecciona una de 64 entradas de 64 bytes |
| `0x4388C3` | `0x037CC3` | `69 C0 5C BE 00 00 C6 80 B0 63 B3 00 00` | Borra el primer byte del bloque de cliente desde el recorrido de entrada |
| `0x429353` | `0x028753` | `A3 0C 22 B4 00` | Guarda el puntero de `cl_noprint` en `0xB4220C` |
| `0x429AAE` | `0x028EAE` | `68 7C 22 B4 00` | Pasa `0xB4227C` como registro de un comando de consola |
| `0x57D315` | `0x17C715` | `69 F6 30 02 00 00` | Aplica un paso por cliente de `0x230` al estado de entrada |
| `0x42943E` | `0x02883E` | `A3 08 8D A9 00` | Guarda el puntero de `cl_anglespeedkey` en `0xA98D08` |

Con índice 1, la base calculada es `0xB4220C`. El recorrido de entrada podría cambiar el puntero de `cl_noprint` al borrar su primer byte. El historial de comandos ocuparía `[0xB4227C, 0xB4327C)`. En esa región ya hay nodos de consola de 12 bytes en `0xB4227C`, `0xB42288` y `0xB42294`. La rutina de registro en `0x558820` escribe el enlace, nombre y callback de esos nodos. El estado de entrada es otra región independiente, y su segunda base calculada, `0xA98AD8 + 0x230 = 0xA98D08`, coincide con `cl_anglespeedkey`. La secuencia también actualiza el reloj compartido en `0xA98AC8`, lo que requiere separar el reloj o calcular el intervalo una sola vez por cuadro.

El archivo `zone\spanish\ui.ff` conserva los nombres `so_character_select_splitscreen` y `popmenu_specialops_splitscreen_difficulty_p1` / `p2`. Sus offsets descomprimidos son `0x12389`, `0x109E3` y `0x10AE2`. El bloque zlib empieza en el byte 21. Los cuatro comandos de forzado de control en `iw5sp.exe` apuntan a `0x5DF010` (offset `0x1DE410`), donde el primer byte `C3` retorna inmediatamente.

## Límite del cuadro de Direct3D 9

En `iw5sp.exe`, las llamadas de `0x4B9F9E` y `0x693BBF` llegan a `0x4E0AB0`. Al final de esa rutina, `0x4E0BB3` (offset `0x0DFFB3`) carga el dispositivo de `0x21CD928`. En `0x4E0BBA`, `8B 91 A8 00 00 00` obtiene la entrada virtual `0xA8`, invocada en `0x4E0BC4` mediante `FF D2`. Verifiqué con los encabezados de D3D9 y el compilador x86 que la entrada corresponde a `EndScene`.

Este punto delimita dónde el motor cierra su escena. La vista del jugador 2 necesita entrar antes de ese cierre con sus propios datos de cámara y de HUD. Falta seguir el productor de esos datos y confirmar la validez de sus estructuras por jugador. [Arquitectura de renderizado de Activision, diapositiva 32](https://enginearchitecture.org/downloads/reac2021_rendering_engine_architecture_at_activision.pdf#page=32).

## Recorrido de los comandos hasta la entidad

El código de `0x4A2237` llama a `0x50A460` con un índice de jugador. En la rama local, primero drena una cola de 128 entradas de 64 bytes desde `0xA9BD90 + índice * 0x3618`. Luego calcula la diferencia entre los contadores de comandos generados y consumidos en los desplazamientos `0x1070` y `0x1074` del cliente. Envía hasta los 32 comandos más recientes al consumidor `0x4426C0`, en orden. La rama cooperativa remota sigue otro recorrido.

La segunda base calculada para la cola local es `0xA9F3A8`. En esa dirección, `0x429657` ya guarda el puntero de `m_vehMouseSteerSensitivity`. Además, el comienzo del área de comandos coincide con la región donde residen el estado y el índice de los jugadores del cooperativo remoto. Cambiar el contador de clientes activaría accesos a esa memoria.

En `0x515FBC`, la inicialización de la partida fija el contador de jugadores en uno. La rama del cooperativo remoto lo sustituye por el número de participantes de la sesión. En `0x499A70`, el motor limpia `0x7CF0` bytes desde `0x1DFEC94`, exactamente dos registros de servidor de `0x3E78`. En `0x499AC7`, enlaza cada registro aceptado con su entidad en `registro + 0x3E74` y posteriormente marca el estado como `4`. En `0x4426C0`, la entrega copia los 64 bytes a `0x1E02AC8 + índice * 0x3E78`. `0x48D3A0` toma la entidad `0x1197AD8 + índice * 0x270`, sigue su puntero de estado en `+0x10C` y aplica los comandos de ese jugador. Esta evidencia identifica capacidad del lado servidor. El alta local completa y la predicción y el HUD para dos clientes todavía requieren pruebas.

El bloque completo de conexión comienza en `0xB36210`, con el estado en `+0x08`. El bucle de `0x510690` empieza allí y termina al sumar un paso de `0x188`. La base calculada para P2, `0xB36398`, ya contiene un puntero a una variable del motor. Su campo de estado calculado en `0xB363A0` coincide con el puntero de `cl_shownet`. Ambas coincidencias están verificadas por las escrituras de registro en `0x429537` y `0x42936F`.

La rutina de mira a partir de `0x57D7E0` conserva varias referencias absolutas del primer jugador, entre ellas `0xB36414` y `0xB36418`. En `0x57D80F` carga directamente la base de P1 en EBX. Reubicar el bloque contiguo requiere separar también las referencias de esta rutina según el índice del jugador.

El recorrido de salida desde `0x530470` procesa los índices activos antes de limpiar exclusivamente `0xBE5C` bytes de la región de cliente y `0x3618` bytes de la cola local. Una reubicación tiene que intervenir tanto en el despacho ordinario como en el reinicio y la salida. La prueba x86 incluye historiales propios de dos jugadores con comandos de 64 bytes, entrega en orden, el límite del motor de 32 por cuadro y descarte de comandos cuando se reutiliza una entidad.

## Multijugador

`iw5mp.exe` usa una rutina propia. En `0x778950` (offset `0x377D50`), `B8 01 00 00 00 C3` devuelve uno. La llamada de `0x490D3F` (offset `0x09013F`) compara ese resultado con uno y el flujo de error rechaza valores superiores. Permanecen referencias a `menu_splitscreensignin` y a archivos de HUD divididos para 480 y 720 líneas. Los comandos de forzado de control apuntan a otro retorno inmediato, en `0x50C290` (offset `0x10B690`). Hay que confirmar el ciclo de vida del cliente y de la partida local en este binario de forma independiente.

## Alcance por modo

| Modo | Evidencia y prueba necesaria |
| --- | --- |
| Supervivencia | Es el primer objetivo para crear dos clientes en una sola partida. Ambos deben tener cámara, HUD, controles, dinero y estado de derribo propios, y sobrevivir a un cambio de ronda. |
| Misiones de Operaciones Especiales | El cooperativo remoto de PC y el local de consola aportan una referencia. Después de Supervivencia, validar al menos una misión con roles asimétricos, reinicio y regreso al menú. |
| Multijugador local | El ejecutable `iw5mp.exe` requiere comprobar incorporación, dedicación de controles y puntuación de dos jugadores en una partida local. |
| Campaña | La campaña comercial de Xbox 360 también es individual. Hacen falta reglas para aparición, objetivos, secuencias guiadas, muerte y restauración en un punto de control por misión. |

Fuentes oficiales. [Manual de Xbox 360, sección Main Menu](https://support.activision.com/servlet/servlet.FileDownload?file=00PU0000004Z7f9MAC&retURL=%2Fapex%2Fmanuals#page=5) y [manual de PC, sección Main Menu](https://cdn.akamai.steamstatic.com/steam/apps/115300/manuals/CODMW3_PC_Manual_ENU.pdf?t=1400616736#page=5).

## Reproducción de las comprobaciones

Desde PowerShell en esta carpeta, con Python y `pefile` instalados:

```powershell
python .\inspect_iw5.py 'C:\Program Files (x86)\Call of Duty - Modern Warfare 3'
```

Con LLVM-MinGW en PATH:

```powershell
i686-w64-mingw32-clang++ -std=c++20 -O2 -Wall -Wextra -Werror -static split_screen_check.cpp -o MW3.SplitScreenCheck.x86.exe -ld3d9 -luser32
.\MW3.SplitScreenCheck.x86.exe --controllers
```

El verificador exige los hashes arriba documentados y contrasta los opcodes con los desplazamientos PE. La prueba ejecutable usa estados de mando sintéticos y tiempos distintos para detectar entradas cruzadas o pegadas al desconectar. Utiliza una sola instancia de D3D9 y comprueba cada píxel dibujado en las dos vistas en `1920 × 1200`, `3440 × 1440` y `641 × 481`. La opción `--controllers` enumera mandos XInput físicos disponibles. En esta sesión no había mandos accesibles mediante XInput.

Referencias de API. [Vistas Direct3D 9](https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3ddevice9-setviewport) y [lectura de mandos con XInput](https://learn.microsoft.com/en-us/windows/win32/xinput/getting-started-with-xinput).

La opción `--commands-only` ejecuta las pruebas de comandos y entrada sin crear un dispositivo gráfico. Con el ejecutable de juego ya abierto, `observe_iw5.py` verifica su imagen y toma muestras de solo lectura del contador de jugadores, la rama local o cooperativa, las ranuras del servidor, las entidades y los tiempos de los comandos. Lee P1 en la compilación original y puede comparar ambos historiales con `--client-state` en una copia que tenga espacio reservado para los dos. Cada muestra es observacional y los campos pueden avanzar entre lecturas.

```powershell
$gameProcess = Get-Process iw5sp
python .\observe_iw5.py $gameProcess.Id --seconds 30
```

El inventario de operandos cliente se puede regenerar con `llvm-objdump`. En esta compilación identifica 254 candidatos en cuatro regiones. Incluye los dos límites de bucle de la conexión, diferenciados de las escrituras a variables que usan las mismas direcciones. Los operandos detectados incluyen límites y parámetros además de accesos a memoria. Hay que confirmar su propósito al revisar cada instrucción.

```powershell
python .\inspect_iw5.py 'C:\Program Files (x86)\Call of Duty - Modern Warfare 3' --client-references
```

En `observe_iw5.py`, la opción `--transitions` limita la salida a cambios de mapa, estado de conexión, reserva de jugadores y alta de entidades. Permite dejar el observador activo durante el paso de menú a partida y al regresar.

### Validación dentro del juego

El 5 de diciembre de 2026 se verificaron los opcodes en memoria y se leyó el proceso real de `iw5sp.exe` con permisos de consulta y lectura. `mapname` confirmó `so_survival_mp_paris` y la copia que usa el motor para cargar geometría contenía `maps/mp/mp_paris.d3dbsp`. En una captura de 30 muestras, la primera ranura permaneció en estado 4 con la entidad `0x1197AD8`. La segunda permaneció en estado 0 y el contador de jugadores marcó uno durante toda la captura. Los contadores del primer jugador avanzaron de 2979 a 3453 órdenes generadas y de 2974 a 3445 consumidas. El registro de servidor contenía entradas de movimiento distintas de cero. Se verificó el vínculo y el despacho del jugador 1 en una ronda real.

Una segunda comprobación comparó los 64 bytes del historial local, indexado por el último comando consumido, con los 64 bytes en el registro del servidor. Las 150 muestras coincidieron byte a byte y cubrieron 62 números de comando distintos. El observador emite `server_command_matches_local_history` para repetir esta comparación. Un valor `null` indica que el juego actualizó los datos mientras se leían.

La copia habitual tiene configurada la compatibilidad `RUNASADMIN`. El arranque de diagnóstico se hizo con `RunAsInvoker` solo para ese proceso, con la configuración persistente intacta. El observador funcionó tras abrirse ese proceso. Las comprobaciones de dos historiales siguen siendo pruebas independientes y no demuestran todavía un segundo jugador en la partida.

### Reserva y alta de jugadores en Resistance

La inicialización en `0x5161B6` limpia `0x16188` bytes desde `0x1381D48`, exactamente dos bloques de jugador de `0xB0C4`. El bucle de `0x516220` enlaza cada bloque con su entidad mediante el campo `+0x10C` y avanza `0x270` bytes hasta la siguiente entidad. El conteo de reserva se publica en `0x1397EFC` y la base de los bloques se publica en `0x1397ED0`.

El observador pasó de un menú con capacidad cero y punteros nulos a una ronda de Resistance con capacidad dos, base `0x01381D48` y punteros `0x01381D48` y `0x0138CE0C`. En otras 30 muestras de esa ronda, la conexión de P1 marcó 6, la ranura de servidor de P1 marcó 4 y la de P2 permaneció en 0. El bloque completo de P2 estaba a cero al examinarlo y la segunda ranura carecía de enlace activo a una entidad. La reserva de los dos bloques está presente en la partida local. La activación precisa un segundo cliente, su conexión y su entrada independiente.

La salida de la ronda confirmó que conexión, enlace de entidad y nombre del mapa se actualizan en momentos distintos. Los tiempos se midieron desde el inicio del observador.

| Tiempo | Conexión local de P1 | Ranura de servidor de P1 | Puntero de estado de la entidad 0 | Mapa |
| --- | --- | --- | --- | --- |
| Inicio de la captura | 6 | 4 | `0x01381D48` | `so_survival_mp_paris` |
| 53,563 s | 0 | 4 | `0x01381D48` | `so_survival_mp_paris` |
| 53,766 s | 0 | 0 | `0x00000000` | `so_survival_mp_paris` |
| 54,157 s | 0 | 0 | `0x00000000` | Vacío |

El puntero de la reserva de P2 siguió en `0x0138CE0C` hasta la última lectura. Su ranura continuó en 0 en toda la salida. El observador original terminó cuando el proceso dejó de estar disponible. La revisión posterior reconoce la salida del proceso.

## Primeras reubicaciones ejecutadas en el juego

`build_input_test.py` genera únicamente una copia de prueba en una carpeta distinta de la instalación. Verifica el SHA-256 del binario x86, contrasta cada instrucción con el inventario revisado y crea la sección PE de datos `.iw5in` para dos bloques por región. La sección se inicializa a cero y tiene permisos de lectura y escritura. Los lanzamientos de prueba usan los archivos de contenido en su ubicación original mediante enlaces de directorio y un perfil copiado en cada carpeta de prueba.

| Región | Referencias reubicadas | Bloque P1 | Bloque P2 | Validación en vivo |
| --- | --- | --- | --- | --- |
| Entrada local | 74 | `0x02844000` | `0x02844230` | Resistance aceptó movimientos positivos y negativos en ambos ejes. Al soltar las teclas el servidor recibió `[0, 0]`. Al salir de la ronda se limpió el bloque nuevo. |
| Colas locales de comandos y estados de la partida | 9 | `0x02845000` | `0x02848618` | En 65 muestras de Resistance, la secuencia de estados avanzó de 49 a 51 y los comandos consumidos de 1124 a 1432. Las 65 comparaciones entre el último comando entregado y el historial local coincidieron. |
| Estado de conexión local | 105, incluidos dos límites de bucle | `0x0284C000` | `0x0284C188` | P1 alcanzó el estado 6 en Resistance. El campo antiguo permaneció en 0. |
| Estado local e historial de órdenes | 66 | `0x0284D000` | `0x02858E5C` | En Resistance, P1 produjo las órdenes 917 a 947 y despachó hasta la 944. Se observó movimiento `[127, 0]` y coincidencia entre el historial reubicado y el registro del servidor. Los contadores antiguos permanecieron en 0. |
| Contexto de interfaz | 35 | `0x02865000` | `0x02867298` | Los contextos llegaron a mostrar los índices 0 y 1 en la carga de dos jugadores. El puntero de fuente adyacente conservó su valor mientras se inicializaba el contexto de P2. |

Durante las primeras capturas de entrada y colas, los bloques originales y los nuevos bloques de P2 permanecieron a cero. Las copias de prueba conservan el punto de entrada y los ejecutables instalados, y los límites originales de los bucles de conexión siguen en una iteración. El cargador de Windows confirmó que las páginas de entrada y de colas eran escribibles y carecían de permisos de ejecución. [Formato PE de Windows](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format#section-table-section-headers) y [consulta de páginas de memoria](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualqueryex).

Para reconstruir la prueba de conexión, desde la carpeta del proyecto y con la carpeta de destino ya creada:

```powershell
python .\build_input_test.py 'C:\Program Files (x86)\Call of Duty - Modern Warfare 3\iw5sp.exe' '.\Connection relocation lab\iw5sp.exe' --command-queues --connection-state
```

El generador rechaza una salida que ya existe. Con la copia abierta, el observador reconstruye en memoria la imagen de referencia para verificar el ejecutable de prueba:

```powershell
$gameProcess = Get-Process iw5sp
python -B .\observe_iw5.py $gameProcess.Id --input-test-stock 'C:\Program Files (x86)\Call of Duty - Modern Warfare 3\iw5sp.exe' --command-queues --connection-state
```

## Alta de dos jugadores y carga del HUD

La variante privada `--two-player-probe` cambia el inmediato de `0x515FC2` de `01 00 00 00` a `02 00 00 00`. Esta prueba dejó que la carga de Resistance siguiera la ruta local (`coop_route = 0`). El servidor puso las ranuras 0 y 1 en estado 4 y las enlazó con las entidades `0x01197AD8` y `0x01197D48`, separadas por `0x270` bytes. Ambas empezaron con tiempo de orden 250 y movimiento `[0, 0]`. La conexión local de P2 siguió en 0 durante la carga inicial.

El primer volcado registró `0xC0000005` en `0x61D097` (offset PE `0x21C497`), con `ESI = 0` y una lectura de `0x00000004`. El índice de la acción era 1. La instrucción `0F B6 46 04` lee el tipo desde una entrada que estaba vacía. La llamada provino de la inicialización de `ui/hud.txt` mediante `0x485A9E → 0x508B30 → 0x61D050`. [Estructura del registro de excepción](https://learn.microsoft.com/en-us/windows/win32/api/minidumpapiset/ns-minidumpapiset-minidump_exception_stream).

El mismo volcado mostró que el contexto original que calculaba P2, `0x966178 + 0x2298 = 0x968410`, coincidía con `coopNameFontSize`. `0x4314A1` registra el puntero de esa variable y `0x48572E` escribe el índice local sobre la misma dirección cuando hay dos clientes. `--interface-state` reubica 35 referencias y cambia el tamaño borrado en `0x4856CD` de `0x2298` a `0x4530`. Una segunda captura conservó el puntero `0x01C5F39C` mientras se inicializaba P2. El volcado posterior volvió a registrar la entrada vacía en `0x61D097` con el contexto nuevo `EDI = 0x02867298`. Así se verificaron dos problemas independientes.

`--guard-interface-events` usa el relleno de `0x61D08A` para comprobar cada puntero y saltar al incremento original del bucle cuando no hay acción asociada. Mantiene el recorrido de las acciones presentes y comprueba las instrucciones originales, el destino y el salto de vuelta antes de generar el binario.

Con esa comprobación, la copia pasó del evento vacío a un fallo posterior en `0x6138DB` (`8B 34 81`). Esta vez una expresión del HUD intentó leer el índice 14 de una tabla de variables cuyo puntero era nulo. El incidente se midió con P1 todavía en conexión 4 y P2 en 0. La variante diagnóstica `--primary-hud-probe` limita a P1 el bucle local de carga de activos de HUD en `0x485A34` y mantiene dos ranuras y contextos. Así la carga avanzó hasta el cálculo del campo de visión.

### Inicialización de entidades visuales locales

El siguiente volcado señaló `0x4B075B` (`D9 42 0C`). La variable `cg_fovMin` se registra en `0x5C3FC2` y se lee en `0x4B0752` desde `0x968418`. En el momento del fallo, su puntero era nulo. `watch_iw5.cpp` reprodujo la secuencia con dos puntos de interrupción de datos en la copia aislada. Los dos punteros cambiaron a cero en una misma escritura. La traza capturó la continuación en `0x0073EED4`, con destino de la operación `0x009660F0` en EAX y dos clientes activos en el contador de inicialización. [Contexto de hilo x86 en Windows](https://learn.microsoft.com/en-us/windows/win32/api/wow64apiset/nf-wow64apiset-wow64getthreadcontext).

El reservorio de efectos locales comienza en `0x962EF0`. `0x419E49` multiplica el índice por `0x3200` y la llamada de `0x419E5D` borra toda la reserva calculada. La de P2 abarcaba `[0x9660F0, 0x9692F0)`, que incluye ambas variables y la zona del HUD original. El puntero de la lista libre de P2 también coincidía con el primer registro de la reserva de P1. `--local-entities` reubica las 18 referencias de las tres regiones vinculadas.

| Región | Referencias | P1 | P2 |
| --- | --- | --- | --- |
| Puntero de lista libre | 8 | `0x0286A000` | `0x0286A004` |
| Reserva de efectos locales | 2 | `0x0286B000` | `0x0286E200` |
| Cabecera de la lista activa | 8 | `0x02872000` | `0x02872064` |

Con las reservas reubicadas y la variante de carga de HUD limitada a P1, la copia `bee704fb…` cargó Resistance. Los punteros de lista libre fueron `0x0286B000` y `0x0286E200`. La variable de fuente y `cg_fovMin` conservaron sus punteros y ambos clientes alcanzaron conexión 6 en la ruta local de `0x4A2290`. El servidor mantuvo dos entidades en estado 4. Durante esa transición, los dos historiales aún registraban cero órdenes. El proceso se cerró aproximadamente cuatro segundos después.

El volcado de esa ejecución señaló `0x55EF43` (`D9 40 0C`), dentro del dibujo del HUD. La instrucción anterior carga `[0xA86AC4]`, donde la rutina de registro de variables guarda un umbral del efecto de pulso por salud. La inicialización de efectos de vista en `0x44CD60` calcula dos bloques de `0x348` bytes por cliente. Para P2, el primero comienza en `0xA86700` y pisa los contadores de P1. El segundo comienza en `0xA86A60` y abarca `0xA86AC4`. También se cruzaban los contadores de P2 con el historial de P1. La variante `--view-state` reubica las 21 referencias de los tres rangos.

| Región | Referencias | P1 | P2 |
| --- | --- | --- | --- |
| Estado de efectos de vista | 7 | `0x02873000` | `0x02873348` |
| Contadores | 8 | `0x02873700` | `0x02873710` |
| Historial | 6 | `0x02874000` | `0x02874348` |

## Entrada para Operaciones Especiales

La referencia de consola coloca «Pant. dividida» inmediatamente después de «Juego individual». En la copia de PC, `zone\spanish\ui.ff` tiene la pantalla `main_specops` en `0xE67D` y el botón `SPECOPS_BUTTON_LIST_2` en `0xEC0E`, con la clave `@MENU_SP_SOLO_PLAY_CAPS`. La fila siguiente, `SPECOPS_BUTTON_LIST_3` en `0xEC3C`, está asignada a `@MENU_PLAYERCARD_CAPS`. La copia de prueba inserta los cuatro objetos de la nueva fila a partir del índice 28 y mueve las expresiones de posición y foco de las filas siguientes. El menú pasa de 81 a 85 objetos.

El motor cuenta con la traducción «PANT. DIVIDIDA» asociada a `MENU_SPLITSCREEN_CAPS` en `zone\spanish\code_post_gfx.ff` (clave en `0x1FC9B`). El selector `so_character_select_splitscreen` conserva las acciones de selección de personaje en `0x36FC8B` y `0x3706B2`. El juego individual establece `solo_play = 1` y `ui_online_coop = 0` en el bloque de acción de `0x32F08`. La ruta de selección posterior vuelve a poner `splitscreen = 0`. La nueva entrada necesita llegar al selector de mapa con su propia selección local sin heredar ese reinicio. Los offsets de activos son posiciones en el contenido descomprimido con zlib a partir del byte 21 del archivo. Se examinó el equivalente instalado en PC.

### Perfil local e incorporación

El recorrido de la copia de prueba va de «Operaciones Especiales» al perfil activo de PC. El selector se abre después de que el motor termine la transición desde la pantalla de modos. «Pantalla dividida» abre el registro local a pantalla completa. Las tarjetas se centran en dos secciones verticales separadas por una línea y cada jugador tiene sus indicaciones debajo. J1 usa teclado y ratón. Su tarjeta usa las piezas de Barracones y consulta el nombre, el título, el emblema y el rango del perfil activo. El registro muestra la invitación de J2 hasta recibir una pulsación nueva de A o Start. Su tarjeta aparece entonces como invitado temporal y se retira cuando pulsa B en el mando asignado o se desconecta. Una pulsación posterior de A o Start o el botón «Continuar» abre la sala. Desde «Elegir operación» se abren Supervivencia y Misiones, con sus mapas y las pantallas de dificultad de J1 y J2 donde corresponda.

La fila de «Pantalla dividida» reutiliza las cuatro piezas visuales de «Juego individual» y tiene su propio valor de enfoque `SPECOPS_BUTTON_LIST_SPLIT`, incluido el que consultan los dos iconos. «Nombre en clave» conserva `SPECOPS_BUTTON_LIST_3` y `popup_callsign`. La entrada local deja `solo_play` y `ui_online_coop` en cero. El selector local reutiliza `popup_modechoice_simple` y abre copias de los dos exploradores originales. Cada selección de mapa conserva su identificador y abre la configuración local, sin ejecutar las acciones de arranque de los exploradores originales. Se identificaron 16 acciones de mapas base de Supervivencia y 48 acciones repartidas entre los 16 mapas base de Misiones.

El panel de perfil usa una plantilla de texto. Se eliminaron las seis estrellas y la tercera fila de la plantilla de dificultad. Su script original de apertura contenía una rama `devmap dvarstring(ui_load_so_level)` que podía enviar el juego directamente a la carga. Los paneles nuevos conservan las asignaciones locales de presentación y usan su propio script de apertura. Cada transición principal cierra su pantalla anterior de forma explícita. Esto evita que el menú de origen reaparezca por encima del registro y reinicie la incorporación.

El recurso `player_profile` de la edición de PC conserva los scripts `addPlayerProfiles`, `selectActivePlayerProfile`, `loadPlayerProfile` y `createPlayerProfile`. Estos nombres no aparecen en el ejecutable local. La tabla en `0x86E9B0` registra `setPlayerDataSplitScreen`, pero su puntero `0x5DF010` lleva a un único byte `C3` de retorno. Los nombres de expresiones de lectura siguen presentes en `0x92D8E8` y `0x92DA00`. Estos recursos por sí solos no proporcionan una segunda ruta funcional de guardado.

El lector nativo de estadísticas tiene una rama local en `0x663CB2` que forma el nombre con `%s_%I64x.stat` y con la identidad situada en `[0x1EFC584] + 0x112`. El catálogo de la copia de PC contiene una identidad activa, su archivo de 8212 bytes, el archivo complementario `_0_0` y sus dos respaldos `.bak`. La pantalla compara el ID activo con el archivo principal y ofrece usar el progreso de esa cuenta ya seleccionada por el motor. La incorporación de J2 conserva la ranura del mando durante el registro. El historial persistente de J2 todavía requiere un perfil independiente y la asignación de sus resultados por entidad.

`specops_menu_probe.cpp` registra los paneles de la ruta local dentro del contexto de IU en `0x1C00458`. Los integra al abrir `main_specops` por `0x4D01C0`. El reloj de IU en `0x44C1D0` llama al registro de mandos mientras está abierta la incorporación o la sala. Usa la DLL de sistema y lee los cuatro índices de XInput, con un intervalo mínimo de 16 ms. La ranura del mando se conserva durante la elección de la operación. [XInputGetState en Microsoft Learn](https://learn.microsoft.com/en-us/windows/win32/api/xinput/nf-xinput-xinputgetstate).

`build_input_test.py --specops-menu` construye la copia aislada en `Spec Ops local navigation lab\iw5sp.exe`. `observe_iw5.py --input-test-stock <original> --specops-menu --transitions` comprueba el binario y registra la pila de pantallas, las cuentas detectadas, el sondeo de XInput y la ranura asignada a J2. La ruta de iniciar una operación desde la sala queda pendiente del segundo HUD, el renderizador y el control de partida.

La compilación del registro tiene SHA-256 D408C2674725348838B420C5B542E65DA57FF90134FEF23DE77F68F6FE7F71DA. La traza card-navigation-exclusive.jsonl, en la carpeta Spec Ops card verification, registra la entrada desde el botón original de Operaciones Especiales, Juego individual, Pantalla dividida, la llegada y salida de J2, la sala y Nombre en clave. Se verificaron los rectángulos centrados, las dos mitades de cada degradado y la separación de los elementos entre espera e incorporación. El mensaje de espera y «Continuar» usan una sola fila. La traza card-navigation-reentry.jsonl confirma que la distribución de espera queda restaurada al abrir el registro de nuevo. Para la ruta de J2 se simuló un mando después del sondeo físico, que no detectó mandos conectados.

## Dos cámaras en Resistance

La prueba con `--target-state` añadió espacio separado para el estado de apuntado que antes sobrescribía el puntero de `aim_target_sentient_radius`. Ambos clientes alcanzaron conexión 6 con enlaces de servidor distintos. `--second-command-probe --pulse-after-spawn` esperó al final del descenso inicial y entregó 32 órdenes a P2. La traza registró el eje lateral `[0,56]`, el desplazamiento de X de −1043,00 a −1053,74 unidades y el regreso a `[0,0]`. La entrada física de P2 requiere una comprobación separada.

El planificador de PC en `0x57F785` elige el cliente 0 al limpiar ESI antes de llamar a `0x57F580`. `--render-probe` reemplaza, en una copia de prueba, la llamada de `0x44CADE` a `0x492E00` por una rutina con dos estructuras de vista. Mantiene la cámara del motor para P1. Calcula la posición de los ojos de P2 desde su propio estado y obtiene sus ejes con la conversión del motor en `0x5281B0`. Divide la altura y la tangente vertical de la proyección usando las dimensiones efectivas, y mantiene la ruta original de dibujo fuera de Supervivencia local.

La traza a 1920 × 1200 registró rectángulos `[0,0,1920,600]` y `[0,600,1920,600]`, con posiciones de cámara distintas. En `Two world views lab`, P1 ocupó la mitad superior y el fondo de la pantalla de carga permaneció en la inferior. La comprobación original esperaba un incremento de `0x21D35A8`. La ruta principal de PC reserva las vistas en `0x4F7F70`, que incrementa `0x21D35A4`. El tercer argumento de `0x492E00` conserva los parámetros de la escena. El índice de cada vista lo asigna el motor.

En `Native world slots lab`, el hilo principal se detuvo durante la segunda vista. La pila x86 en vivo siguió `0x685F1D → 0x68407D → 0x4E31C9 → 0x537850`. Al cambiar el rectángulo, el motor entra en una espera infinita por un evento de sincronización. La versión posterior calcula ambos rectángulos antes de enviar la primera vista y usa el inicializador nativo `0x431DA0` para sus registros de `0x30` bytes en `0x21D36F0` y `0x21D3720`.

Con los rectángulos preparados, ambas llamadas regresaron y el contador del motor llegó a 2 antes de presentar. La copia aún se detuvo durante la carga. El hilo principal esperó en `0x4928BB` mientras el hilo gráfico mostraba el error «Tried to use '(null)' when it isn't valid». `World resource binding lab` registró el índice de textura 10 en `0x686FA5 → 0x4764F0`. El consumidor `0x428220` buscó el puntero en `0x02802F60 + 0x1340 + 10 * 4 = 0x028042C8` y obtuvo cero. `--shared-render-context` repitió la prueba usando el contexto gráfico de P1 con el origen y la orientación de P2. Reprodujo el mismo error en el mismo índice. La evidencia sitúa el problema en la preparación de la textura para el pase que consume las dos vistas.

La ruta de arranque para las pruebas aisladas funcionó con `+set specialops 1 +set so_survival 1 +set ui_load_so_level so_survival_mp_paris +devmap so_survival_mp_paris`. `observe_iw5.py --render-probe` registra los rectángulos, proyección, posición, retornos de ambas llamadas y errores de textura. Los archivos `render-observation.jsonl` de cada laboratorio conservan las sesiones. La instalación habitual conserva el SHA-256 original, y la variante anterior de comandos se reconstruye byte a byte usando sus opciones originales.

### Prueba con la textura de escena resuelta

La variante optativa `--resolve-split-views` requiere `--render-probe`. El pase `postfx_color2` leía la textura 10 después de que el motor restablecía el contexto gráfico. En los cuadros de pantalla dividida, la variante asigna el destino 4 a ambas vistas durante su creación. Repone la imagen `$resolved_scene` cuando la entrada 10 está vacía antes de los comandos 2D. Conserva el destino 16 fuera de las dos vistas instrumentadas. El observador usa la misma opción y cuenta un retorno exitoso de `Present` al detectar una nueva vista de J2.

La primera ejecución de la variante final, con `+set r_fullscreen 0`, mostró un error de DirectX antes de cargar el mapa. `confirmed-observation.jsonl` registra que no se crearon vistas durante ese intento. La repetición usó `+set r_displayMode windowed +set r_mode 1280x720 +set r_aaSamples 1` antes de los argumentos de Resistance. La traza registró los tamaños efectivos del motor de 1920 × 1200 y dos rectángulos de 1920 × 600.

En `Resolved second view lab/windowed-observation.jsonl`, ambas vistas llegaron a 112 envíos y 111 retornos exitosos de `Present` se registraron con una nueva vista de J2. Ninguna muestra registró el error de textura del pase final. A los 22,266 s, el proceso se cerró con una excepción `0xC0000005` al leer el registro de un modelo en `0x675A90`. En la prueba anterior, otra ruta de dibujo falló al leer una entrada nula en `0x676D76`. Las trazas todavía requieren una comprobación visual de las dos mitades y una prueba del mando durante la partida.

El volcado de la segunda ejecución ubica el fallo en la primera vista. El lector `0x676068` tomó como puntero el valor `0x08D108D0` de un bloque de índices de 16 bits situado a `0x830` bytes del inicio de la lista. El productor `0x46A839` reserva bloques de `0x800` bytes en esa región del búfer. Las dos vistas tienen direcciones iniciales distintas. Queda por identificar qué comando produjo el desplazamiento fuera del bloque.

El ejecutable de diagnóstico tiene SHA-256 `a3bc5d87df7ff3401d776e9af623303ae7719ec96aab7c429c36daadaa9eefe1`. Las variantes anteriores de menú y de render se reconstruyeron byte a byte con sus opciones originales. Las pruebas se ejecutaron con los archivos de perfil de la carpeta de diagnóstico.

### Búferes de geometría y prueba de entrada

El volcado de la prueba con dos vistas registró reservas de `0x1C000` y `0x10800` bytes en dos regiones consecutivas con capacidad de `0x1B000` y `0xC000` bytes. `--resolve-split-views` reasigna las seis instrucciones que calculan esas direcciones. Conserva los contadores y el doble búfer nativos y reserva dos regiones independientes de `0x40000` bytes por búfer.

Con las regiones separadas, `relocated-model-observation.jsonl` registró 154 presentaciones después de enviar una nueva vista de J2. El siguiente cierre ocurrió al enviar un modelo a `DrawIndexedPrimitive`. El volcado registró el índice inicial `0x318ECD0B`, fuera del intervalo esperado para ese modelo. El ajuste de las reservas sigue en la copia de diagnóstico.

`--capture-split-frames` activa un intento de captura durante el descenso y otro al alcanzar 2100 ms durante el aterrizaje. La captura toma el búfer completo de la cadena de presentación antes de que Direct3D lo presente. El observador registra el resultado de cada intento.

La prueba de entrada `Second player movement lab/synthetic-input-observation.jsonl` usa una sola vista. Entregó 32 órdenes sintéticas a J2 y verificó que coinciden con el historial local. Durante el pulso, el servidor recibió `[0,56]` en J2 y `[0,0]` en J1. En esta ejecución ambos aparecieron en la misma posición horizontal y el pulso no produjo desplazamiento observable de J2. No había un mando físico disponible.

### Entradas de J1 y J2 con el compañero quieto

El pulso inicial enviaba 32 órdenes de prueba a J2 y luego dejaba su reloj en el último valor enviado. En la variante de pantalla dividida, el cliente local de J2 sigue publicando órdenes neutras mientras está activo. La rutina normal mantiene la entrada de J1. `--independent-input-probe` permite probar los movimientos por turnos después del descenso y usa las mismas dos colas.

En `Second player movement lab/independent-movement-observation.jsonl`, Resistance se ejecutó con una vista. En el primer intervalo de movimiento, J1 recorrió aproximadamente 86 unidades horizontales con J2 inmóvil y con ambos relojes avanzando de 5294 a 6348 ms. En el intervalo del segundo pulso, J2 recorrió aproximadamente 54 unidades con su entrada lateral registrada en su propia entidad. Los relojes se mantuvieron sincronizados tras los pulsos.

La prueba de entrada dentro del juego empleó señales sintéticas. El verificador independiente también pasó las pruebas de colas, desconexión y reaparición. No se detectó un mando XInput físico presente.

### Cierre durante el descenso con dos cámaras

`Resolved second view lab/combined-input-and-view-observation.jsonl` registró 103 presentaciones con ambas cámaras y ambos relojes en 2549 ms antes del cierre. La captura `resistance-combined-descent.png` contiene dos mitades idénticas. Los retornos de presentación confirman que Direct3D aceptó los cuadros, pero la captura aún no muestra dos imágenes del escenario.

La prueba `native-view-partition-observation.jsonl` alcanzó 105 presentaciones antes de un acceso inválido en `0x676D76`. El volcado de Windows muestra una lectura desde `0x6` durante el dibujo de una cascada de sombras en el segundo registro de vista. El índice de superficie `0x1368` apunta a una zona utilizada del búfer, pero el campo que debía contener el puntero al modelo vale cero.

El pase compartido de `0x52E290` selecciona la vista mediante el índice activo de `backend + 0x419C4`. Se probó restaurar ese índice a J1 tras enviar las dos cámaras. `primary-shared-pass-retry-observation.jsonl` confirmó cuatro cuadros con el índice restaurado y tres presentaciones. El volcado siguiente registró una excepción `0xC0000005` en `0x675990` durante el dibujo del escenario. El consumidor `0x675FC0` había calculado el puntero inválido `0x06010644` a partir de un registro de su lista de modelos. Se retiró la variante del ejecutable de diagnóstico. Las otras dos ejecuciones de esa variante se detuvieron durante la inicialización de Direct3D, antes de enviar cámaras.

### Cámaras alternas y visibilidad por jugador

La variante de dos envíos completos en un mismo cuadro llegó al lector de modelos con registros incompatibles. Con `--alternate-views`, la ruta original prepara un solo cuadro de mundo por turno. `--composite-views` guarda la última imagen de cada cámara y las presenta juntas. La versión actual mantiene las dos mitades en superficies de GPU y las libera antes del reinicio o el cierre del dispositivo mediante la ruta nativa de `0x67A560`. Las pruebas de píxeles cubrieron alturas pares e impares a 640 × 480 y 641 × 481, incluida la reanudación después de liberar las dos superficies y reiniciar el dispositivo.

En la primera prueba compuesta, a 8539 ms J1 estaba en (1889, 598, −16) y J2 en (−1110, 1543, 222). Ambas cámaras se situaron alrededor de la segunda posición. La copia tardía de la cámara cambiaba el destino del cuadro después de que el cliente hubiera preparado posiciones, efectos y modelos. La traza confirmó que el estado de predicción de PC seguía perteneciendo a J2 antes del dibujo.

La variante actual instala el estado del jugador elegido tras el paso de predicción, antes de calcular la cámara y preparar los objetos visibles. El bloque tiene el mismo tamaño que la copia nativa de predicción, `0xAD54` bytes. La copia y el identificador del observador se restauran al terminar el cuadro, antes de que avance la simulación. Las rutinas de visibilidad de actores y efectos reciben el observador correcto y el renderizador de PC conserva su único destino nativo.

En `Resolved second view lab/staged-camera-visibility/resistance-camera-visibility.jsonl`, Resistance alcanzó 593 presentaciones con ambas cámaras a 1920 × 1200. `resistance-active.png` muestra dos ubicaciones sin los polígonos que tapaban las vistas. Los pulsos de entrada alcanzaron entidades distintas. Otra ejecución registró a los dos jugadores en el mismo punto de aparición, con el movimiento bloqueado todavía. La captura comprobada muestra el arma de J1 y ambos HUD, pero falta verificar el modelo de primera persona de J2 y su HUD por separado.

En Resistance, el compositor por GPU llegó a 1893 presentaciones a 1920 × 1200. En esa prueba, la mediana de la salida fue de unas 59 presentaciones por segundo, prácticamente igual a la variante anterior con el mismo límite. Cada cámara solo recibe la mitad de las actualizaciones de mundo porque las dos se alternan. La captura en partida y los relojes de ambos jugadores constan en `Resolved second view lab/staged-camera-gpu/resistance-camera-gpu.jsonl`.

La variante anterior de audio reprodujo el bloqueo cuando el servidor colocó a ambos jugadores en (2128, 664), con solo una unidad de diferencia vertical. En esa ejecución, ambos recibieron entradas y el servidor conservó sus posiciones. La prueba de GPU también alcanzó estados con los jugadores separados y perspectivas despejadas. La elección del punto de aparición todavía debe corregirse antes de promover esta variante.

### Oyente de audio de PC

La actualización en `0x42C8F7` escribía posición y orientación de ambos jugadores en la ranura cero del oyente. La ruta del mezclador de PC verifica una sola ranura activa. La variante actual actualiza el oyente en el cuadro de J1 y lo conserva durante el cuadro de J2, para que la dirección y el volumen por distancia de la mezcla compartida no cambien con cada cámara. Las trazas registran la identidad del oyente, sus coordenadas y los cuadros invitados que conservan ese estado. En 296 muestras estables con el oyente activo, sus coordenadas coincidieron con las de J1. El registro comprueba la posición del oyente en el motor. Aún falta validar la salida audible y los eventos de sonido de cada jugador.

### Aparición cooperativa de Supervivencia

El mapa de Resistance incluye un punto principal en (2128, 664, 0) y un punto específico de J2 en (2128, 616, 0). La selección de Operaciones Especiales pasa por el segundo punto cuando el script reconoce una sesión cooperativa. El código de IW5SP que responde a la consulta de pantalla dividida del script, en 0x5DEA10, devolvía cero. Los cambios de las variables del menú por sí solos seguían dejando a ambos jugadores en (2128, 664).

La compilación compuesta conecta la entrada de script 0x11F de la tabla nativa con una consulta de la sesión actual. Devuelve verdadero en Supervivencia local con dos clientes y conserva la consulta original en las demás rutas. Se activa antes de que las dos conexiones estén listas para dibujar porque el script elige las posiciones durante la carga. El motor sigue creando y colocando a los actores con sus rutinas nativas.

La traza resistance-native-spawn.jsonl en staged-native-spawn registra ambos puntos a 48 unidades durante el descenso y 3256 presentaciones hasta 54786 ms de partida. En el pulso de J1, J1 avanzó 72,3 unidades y J2 quedó quieto. En el pulso de J2, J2 avanzó 44,0 unidades y J1 quedó quieto. El oyente escribió la identidad cero en las 269 muestras estables de la partida examinadas. La reproducción audible y el mando físico todavía requieren comprobación. La copia manual en staged-native-spawn-manual desactiva los pulsos y las capturas automáticas. Su acceso directo Probar Resistance inicia el mapa con los ajustes de ventana de la comprobación, usando los perfiles aislados de esa carpeta.

### Estado del segundo cliente en Resistance

Cada jugador conserva su entidad, sus entradas y su historial de órdenes. La predicción original de PC procesa J1. El estado de J2 se publica desde su simulación del servidor en un bloque de cliente propio, con número de jugador, tiempo, posición, orientación y equipo. Durante el dibujo de J2, el cliente usa además sus propios valores de corrección de cámara y transiciones de vista. El compositor presenta las dos perspectivas alternando los pases de mundo.

La compilación manual abre Resistance con los perfiles aislados de la carpeta de prueba. J1 conserva teclado y ratón. J2 se desplaza con 8, 2, 4 y 6 del teclado numérico y gira con las flechas. El 0 numérico salta y el decimal dispara. En un arranque directo, START asigna el mando XInput a J2. La prueba con entrada sintética usa la misma traducción de ejes. Todavía falta verificar un mando físico.

En staged-camera-trace/resistance-camera-trace.jsonl, J1 se desplazó 51,8 unidades con J2 quieto. En el siguiente intervalo, J2 se desplazó 65,9 unidades con J1 quieto. Ambos se movieron durante el tercer intervalo. El trazado desde la cámara inferior detectó geometría del mapa a 20,45 unidades y midió 128 unidades libres después de que J2 girara. La sesión completó 1260 presentaciones compuestas. El modelo Delta de J2 ya existe en los recursos de Supervivencia. Quedan pendientes el guardado persistente y la comprobación audible de la mezcla.

### Correcciones integradas (HUD 1:1, arma de J2, controles, MSAA y menú de Supervivencia)

- **Espacio `.iw5in` ampliado:** `RENDER_PROBE_BUFFER_OFFSET` pasa a `0x33400` (`1024` bytes para `RENDER_PROBE_DATA`), `MENU_DATA_OFFSET` a `0x3D400` y `GUEST_VIEW_STATE_BYTES` a `0x100`, evitando el solapamiento con `GUEST_INPUT_STATE` (ahora en `RENDER_PROBE_DATA + 560`) e incorporando ranuras para `SCRPLACE_*_SAVE`, `PREDICTED_ENT_SAVE` y telemetría `VM_DIAG_P1`/`VM_DIAG_P2`.
- **Relación de aspecto 1:1 en HUD 2D:** `.Lapply_hud_aspect` y `.Lrestore_hud_aspect` guardan y ajustan temporalmente `scrPlaceView[0]` (`0xB4DC90`) y `scrPlaceFull` (`0xB4DD70`) multiplicando `scaleVirtualToReal.x` por `0.5` y sumando `new_sx * 320.0` a `subScreenLeft` mientras `KEYCATCH_UI` (`0x10`) está inactivo, compensando el aplastamiento vertical 2:1 de `StretchRect` sin deformar los menús.
- **Arma en primera persona de J2 y visibilidad por entidad:** `.Lfinalize_guest_viewmodel` guarda `predictedPlayerEntity` (`0x98f8dc`), asigna `0x9ac1a4` (`&cg_entities[1]`) durante la cámara de J2, aplica respaldo de `ps->viewmodelIndex` (`0x984c90`) desde `SERVER_STATE_P1 + 0x108` si es `<= 0` y `.Lswap_guest_view` intercambia `45` palabras dobles de balanceo/postura de arma (`0x98f90c`, `0x9944dc`, `0x994ff4`). Además, el enganche en `0x424F49..0x424F5E` evalúa `0x10000000` / `0x20000000` usando `CAMERA_SCOPE - 1`.
- **Controles completos de J2 y bloqueo en pausa:** `split_guest_input.cpp` lee `uiOpen` (`KEYCATCH_UI`) para emitir órdenes neutras en menús, limpia `padSlot` asignado desde menú al salir de la sala, redondea ángulos igual que `0x57DE60`, añade máquina de agachado/cuerpo a tierra (`B` / teclado numérico `1`), cambio de arma primaria leyendo `SERVER_STATE_P2 + 0x234` (`Y` / `-`), apuntado (`LT` / `+`), cuerpo a cuerpo (`RS` / `9`), esprint (`LS` / `7`), fragmentación (`RB` / `3`) y táctica (`LB` / `*`), además de recarga/uso (`0x10 | 0x20`), salto y disparo.
- **Soporte MSAA en el compositor GPU:** `split_view_present.cpp` agrega un destino auxiliar `ViewCache::resolved` para resolver `back_buffer` con `D3DTEXF_NONE` cuando `desc.samples != 0` antes de capturar/componer cada mitad. Verificado en GPU mediante prueba D3D9Ex (`test_compositor_msaa`) a `640x480` sin MSAA, `641x481` sin MSAA, `640x480` con `4x` MSAA y liberación limpia tras reinicio de dispositivo.
- **Lanzamiento de Supervivencia, unión con `Tab` e independencia de idioma:** `specops_menu_probe.cpp` acepta `"Mision"`/`"Mission"` y `"Survival"`/`"Supervivencia"` en `cloneModePanel`, refuerza `solo_play 0` en `selectOperation`, conecta `"INICIAR OPERACION"` en `mw3_so_survival_setup` con `exec "devmap dvarstring(ui_load_so_level)"` y permite registrar a J2 sin mando pulsando **`Tab`** (`TECLADO / SESION TEMPORAL`, segunda pulsación de `Tab` para continuar y `Retroceso` para salir), propagando automáticamente el modo teclado a `split_guest_input.cpp`.
- **Carpetas de prueba generadas:** `Resolved second view lab\staged-full-fix-manual` (con accesos directos `Probar Split Screen.lnk` y `Probar Resistance Directo.lnk`) y `Resolved second view lab\staged-full-fix` (con captura de diagnóstico e intervalos sintéticos), ambas con `splash.bmp` y `logo.bmp` incluidos para evitar el fallo previo de `mss32.dll` (`0xC000001D`).

### Correcciones integradas (FOV automático, combate/IA de J2, aparición escalable, HUD y cursor único)

- **FOV proporcional automático y zoom invariante (`0x5748CD`, `.Lcalc_split_fov`):** El cálculo en `.Lrender` dividía `tanHalfFovY` a destiempo y distorsionaba el arma en primera persona y los iconos 3D. Ahora `.Lcalc_split_fov` envuelve `CG_CalcFovTan` (`0x514EA0`) dentro de `CG_CalcFov` (`0x5748A0`) antes de `R_SetViewParmsForScene`, multiplicando `tanHalfFovX` (`0x98F958`) por `s = min(1.50f, 2.75f * tanY / tanX)` y `tanHalfFovY` (`0x98F95C`) por `s * 0.5f` cuando `CAMERA_SCOPE` es `1` o `2`, manteniendo geometría 1:1 tras el estiramiento horizontal 2:1 en 4:3, 16:10, 16:9, 21:9, disparo desde la cadera, apuntado ADS y mira de francotirador.
- **Visibilidad en 3.ª persona, modelo válido, daño e IA para J2 (`0x6528C7`, `0x515FBC`, `.Lg_init_local_coop`):**
  - `SV_AddEntitiesToSnapshot` (`0x6528C7`) cambiaba de `cmp eax, ebp; setl cl` (`3B C5 0F 9C C1`, que excluía también a la entidad `1`) a `test eax, eax; sete cl` (`85 C0 0F 94 C1`), transmitiendo las entidades `1+` (J2 y futuros jugadores) al snapshot del cliente 0 para habilitar `CG_Player`, `cg_entities[1].nextValid`, `clientObjMap[1]`, daño y colisión/objetivo de IA.
  - Se retiró la sustitución previa en `0x5D062F`/`0x5D49C6` (`.Lsurvival_body`), restaurando el modelo de jugador `mp_body_delta_elite_assault_bb` válido en lugar del torso de IA de campaña.
  - `.Lg_init_local_coop` en `0x515FBC` (`G_InitGame`) fija `[0x9310F0] = 2`, limpia `SPAWN_STATE` y llama a `Dvar_SetBoolByName` (`0x44D700`) para forzar `solo_play = 0` y `ui_online_coop = 0` en Supervivencia local antes de que corra el script (reforzado además en `Probar Resistance Directo.lnk`).
- **Punto de aparición separado y escalable por ranura (`split_spawn_select.cpp`, `0x43C192`, `0x52EFA0`):** `handle_split_spawn` (enlazado vía `.Lclient_spawn_point` en `ClientSpawn` y `.Lclient_end_frame_hook` en `ClientEndFrame`) reubica una sola vez a cada ranura `slot >= 1` que quede a menos de `220` unidades de jugadores anteriores o ligada al descenso, validando posiciones seguras mediante `G_TraceCapsule` (`0x484370`), normal de suelo `>= 0.72` y espacio libre en direcciones cardinales antes de aplicar `G_SetOrigin`, `G_SetAngle`, `SetClientViewAngle` y `SV_LinkEntity`.
- **Separación ampliada de `cg_t` por jugador (`GUEST_VIEW_STATE_BYTES = 0x600`, `.Lswap_guest_view`):** Se amplió el bloque de estado invitado a `0x600` bytes e intercambian `268` palabras dobles (`0x430` bytes) en `14` rangos de cámara/HUD (`0x98F8E0..0x9A1D64`, incluyendo `viewDamage[8]`, `viewModelPose[0..1]`, transiciones de apuntado y campos ADS/FOV), además de inicializar las marcas de vista en `.Lreset_guest_view`.
- **Centrado de retícula y HUD en `ScrPlace` (`.Lscale_scrplace_struct`):** Junto a `scaleVirtualToReal.x *= 0.5f` y el desplazamiento de `subScreenLeft`, ahora se duplica `scaleRealToVirtual.x` (`[esi + 0x10] *= 2.0f`) para conservar `sx * srvx == 1.0`, devolviendo la retícula y el HUD centrado al eje horizontal correcto.
- **Cursor y menús sin duplicar en pantalla dividida (`.Lis_ui_active`) y reloj de entrada de J2 (`.Lframe_guest_input`):** `.Lis_ui_active` detecta `KEYCATCH_UI` (`0x10`) o menú abierto (`[0x1C00ED4] > 0`) para mantener `CAMERA_SCOPE = -1`, saltar el escalado HUD y devolver el marco a pantalla completa con un solo cursor. En `.Lframe_guest_input` se conservó `ecx` (`elapsed` ms) al calcular las banderas con `.Lis_ui_active` (`shl eax, 1`) para no congelar el giro de cámara de J2.
- **Hashes SHA-256 actuales de prueba:**
  - `Resolved second view lab\staged-full-fix-manual\iw5sp.exe`: `4c4b2f9c1c260eb1b5ae11c5f3ae0d612e435bbb0131eedf67aea2ab4e7d3e9d`
  - `Resolved second view lab\staged-full-fix\iw5sp.exe`: `891be600a94822e565a7a5905ccdc228f6a74727a5de8c0688380c67d6ff303e`

## Comprobaciones pendientes dentro de IW5

1. Ejecutar `Resolved second view lab\staged-full-fix-manual\Probar Resistance Directo.lnk` o `Probar Split Screen.lnk` en el escritorio activo `Default` para confirmar visualmente en partida real:
   - FOV y encuadre del arma/manos/marcadores en ambas mitades (cadera y ADS).
   - Visibilidad en 3.ª persona de J2, intercambio de daño y persecución de enemigos de IA sobre ambos jugadores.
   - Aparición inicial separada de J2 en una zona segura del mapa.
   - Centrado de retícula/arcos de daño, separación del HUD por jugador y cursor único sin duplicación en menús/pausa.
   - Respuesta de entrada de J2 (`Tab` en teclado o mando XInput) incluyendo giro de cámara con `elapsed` preservado.
2. Asociar resultados a perfiles separados de J2, validar audio/mezcla en partida, selector de roles en Misiones, pausa prolongada y desconexión/reintento.
3. Pasar a Misiones y Multijugador después de verificar ese recorrido completo en Supervivencia.
