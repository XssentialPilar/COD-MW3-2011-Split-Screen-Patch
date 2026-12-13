# Contexto de cliente y armas en primera persona

El original inspeccionado es el PE32 de base fija `0x400000` con SHA-256 `91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397`. Todas las direcciones son virtuales. El final de cada intervalo es exclusivo.

| Dirección del original | Contenido observado | Evidencia o tratamiento |
| --- | --- | --- |
| `96F098–9A7944` | Objeto completo de cliente, 231 596 bytes | El inicializador en `4F3CFD–4F3D09` pasa base, cero y `388AC` al borrado. El getter en `4647A0` devuelve la base. |
| `96F098–96F0C4` | Cabecera. Incluye referencias a los dos snapshots del mundo en `96F0B4/B8` y al estado anterior/actual del jugador en `96F0BC/C0` | `469028–4690C0`. Cada cliente guarda referencias al mundo común y punteros a sus propios buffers de jugador. El resultado de lectura en `96F0AC` pertenece al cliente. |
| `96F0C4–984B6C` | Dos buffers contiguos para estados de jugador de `AD54` bytes cada uno | `469072–46908A` alterna la base, calcula el desplazamiento y lee el estado. |
| `984B6C–984B88` | Indicadores, tiempo y predicción | La vista toma el reloj de presentación en `984B70–984B80` del mundo activo. Las palabras `984B80/84` permanecen en el cliente. |
| `984B88–98F8DC` | Estado de jugador utilizado en primera persona | El invitado recibe el estado completo de su entidad de servidor tras comprobar su número de cliente. La simulación actual de J2 usa la autoridad local del servidor. |
| `98F8DC–9A7944` | Resto del cliente. Incluye el puntero a la entidad, la vista en `98F948`, la caché del arma en `9945D8`, las definiciones mutables de animación desde `9945DC`, poses desde `9A0A38` y el historial en `9A1A0C–9A1A78` | `426910–426965` guarda tiempo, tres componentes y el historial de transición. `578178–578199` construye el árbol con la definición correspondiente. J2 posee almacenamiento para todo el intervalo. Los campos sin semántica demostrada se conservan como opacos. |
| `A7606C–A76094` | Dos manos de `14` bytes cada una. Objeto y árbol en los dos primeros punteros | `464820–4648A6` y `577D50`. Cada jugador conserva dos registros. El motor construye objetos y árboles al equipar las manos y los libera al salir. |
| `A760F4` | Puntero de trabajo de la escena | Una ubicación propia por cliente conserva la referencia a su vista. |
| `17BBEC0–17BCEC4` | Tabla global de identificadores de objetos del cliente. El indicador del pool empieza en `17BCEC4` | El generador reubica la tabla y amplía su longitud de `1004` a `1008` bytes. J1 usa `800/801` y J2 usa `802/803`. El pool de modelos y las definiciones de recursos del mapa siguen perteneciendo al motor. |

En esta compilación del laboratorio, J1 conserva `0096F098` y J2 tiene su base en `028C1700`. Las dos instancias disponen de la misma extensión. El código de enlace verifica los operandos del ejecutable original al construir. Las funciones con direcciones compiladas en línea resuelven la instancia en el hilo que usa el cliente. El camino individual conserva la instancia original pero incluye instrucciones adicionales de selección.

## Publicación del arma y prueba en Resistance

La rutina `44CA30` publica la sensibilidad, el arma y el equipo secundario, el movimiento de vista y los botones pendientes. En `44CA7E` llama a `475F50`, que escribe en `client + 28/2C`. El empaquetador `57DE60` usa esas palabras para construir el siguiente comando del jugador. Durante el dibujo de J2, el índice físico de renderizado seguía siendo cero y la publicación sustituía el arma de J1. En ocho comandos consecutivos de J1 se observaron los valores `25, 0, 25, 0, 25, 0, 25, 0`.

La corrección entrega el índice lógico a las cuatro publicaciones. La llamada a `492E00` en `44CADE` también recibe el índice lógico y una copia del `refdef` que pertenece a esa vista. El motor elige el índice de la cola de renderizado en `4F7F70`. En una partida posterior, los ocho comandos conservaron el arma 25. La prueba x86 ejecuta la rutina original para los dos clientes con armas, equipos y botones distintos, y comprueba también el índice y el puntero de vista que recibe el renderizador.

En dos partidas locales de Resistance, con entradas programadas en la compilación de diagnóstico, se observó lo siguiente.

- Durante el avance exclusivo de J1, su posición horizontal cambió unas 69 unidades y la de J2 se mantuvo fija. Durante el desplazamiento exclusivo de J2, su posición horizontal cambió unas 69 unidades y la de J1 se mantuvo fija.
- Al disparar y recargar con J2, J1 conservó la pistola en reposo. Al invertir los papeles se observó el mismo aislamiento. Las capturas de las dos recargas se guardaron en la carpeta del laboratorio.
- En Resistance individual, el servidor activó una entidad de jugador y el motor creó únicamente el objeto y el árbol del arma de J1. La entrada de J2 permaneció inactiva.

Las partidas usaron una copia física local de los recursos. Los controles físicos y el sonido percibido quedan fuera de lo que miden estas pruebas. La compilación destinada al usuario arranca por el menú normal.

## Comprobaciones de integración

El motor aplica el aturdimiento en `42C3AE–42C409`, antes de elegir la vista principal en `42C49B`. La actualización nativa de la intensidad y las oscilaciones en `4A9DC0` ahora usa el estado del jugador afectado. En dos partidas se aplicó el efecto 8 durante 3200 ms a un solo jugador, alternando el destinatario. En cada prueba los temporizadores y las oscilaciones del otro jugador quedaron a cero. En las capturas, el porcentaje de píxeles claros de la región central de la vista afectada pasó de 0,11 % a 15,85 % para J1 y de 0,29 % a 39,89 % para J2. En ambas pruebas la región de la otra vista quedó por debajo del 0,4 %. El umbral utilizado fue luminancia de 235 sobre 255.

- A 1920 × 1200 el motor dibujó cada escena en 1920 × 600. La prueba del compositor D3D9 sobre la GPU comprobó los 308 321 píxeles de un destino impar de 641 × 481 con MSAA desactivado, 2× y 4×. Los destinos de posprocesado y la resolución de MSAA aún utilizan superficies completas.
- En Resistance se registraron actualizaciones de ambos oyentes. El medidor de la sesión de audio del juego detectó señal en las 125 muestras tomadas durante cinco segundos. La medición de amplitud no detecta por sí sola chasquidos.
- Para medir impactos se colocaron dos enemigos distintos a unas 51 unidades en una copia de diagnóstico. El enemigo 108 pasó de 50 a 14 de salud con el disparo de J1. El enemigo 240 pasó de 50 a 14 con el de J2. La compilación normal usa las posiciones naturales del mapa. En una partida sin recolocar enemigos, varios actores mantenían referencias a J1 y otros a J2. La rutina nativa en `40EC10` resuelve el identificador que guarda el actor en `sentient + 38`.
- En el ejecutable x86 se probaron informes de Xbox, DS3, DS4 y DualSense con disparo, apuntado, ejes opuestos, intercambio de asientos y desconexión de J2. Los informes llegaron al módulo mediante controladores simulados.
- En una copia de los guardados, el juego recuperó un cambio de perfil interrumpido, activó un perfil vacío y volvió a cargar el original. Los ocho archivos activos de 8212 bytes coincidieron con la generación del perfil original. La prueba cubre cambios del perfil activo de Special Ops.

## Orden de paneles, desconexión y guardado de Special Ops

La pila de menús ordena los paneles por el byte de prioridad de `menuData + D0`. Se copian `D4` bytes para incluirlo. La antigua sala intermedia tenía prioridad 180 y quedaba encima del selector de mapas con prioridad 64. La sala intermedia y el gestor de entrada se retiraron. El perfil activo se usa directamente. X abre el selector opcional sobre el registro.

El 12/12/2026 se comprobaron las prioridades de los 24 menús locales y la ruta desde el registro hasta Resistance. Supervivencia y Misiones abren la elección de contenido sobre el selector de modo. La sala usa la prioridad de `coop_lobby`. Los dos clientes llegaron al estado 6 con la captura de entrada de la interfaz desactivada. La opción `--menus-pid` de `test_split_runtime.py` inspecciona las 16 acciones de Supervivencia y las 48 de Misiones, los retornos y la geometría de las capturas 06, 07 y 09. La prueba de partida se realizó en Resistance.

`split_menu_prompts.hpp` conserva las áreas de clic y cambia las indicaciones en cada grupo. La actividad física de navegación se lee en `GuestInput + 236`. Mover el ratón o usar el teclado recupera las teclas de J1. La asignación y conexión de J2 se comprueban por separado. `test_prompt_routing` reproduce en Unicorn una copia de las estructuras de los menús y comprueba sus 31 grupos sin enviar entradas a la partida.

En el registro, los nombres de las teclas comienzan en x = 37 y las acciones terminan en x = 28, en coordenadas virtuales relativas al centro. Los botones de mando conservan su centrado. El texto largo «RETROCESO» crece hacia la derecha.

## Perfil de la pausa

`split_pause.hpp` conserva en `SPLIT_MENU_OWNER + 0x20` el jugador que abrió `pausedmenu`. Esc corresponde a J1 e Intro del teclado numérico a J2 cuando usa el teclado. Start u Options del mando asignado a J2 también registra su solicitud. La solicitud caduca al segundo si no se abre la pausa. Al entrar en un submenú se conserva el perfil hasta reanudar o abandonar la partida.

`test_pause_profile` comprueba las dos lecturas de estadísticas, la caché de expresiones, las dos llamadas de dibujo de la interfaz, el retorno desde Opciones y la limpieza al reanudar. Los HUD conservan su propio perfil durante la partida.

En una partida de diagnóstico se simuló la desconexión del mando con Círculo pulsado. Entre los tiempos de servidor 9900 y 10750 ms hubo 11 muestras. J1 se desplazó 18,26 unidades y J2 permaneció en su posición con ejes y botones a cero. Después de reconectar se observaron el disparo y la recarga en los comandos de J2. La prueba x86 incluye además la pérdida de foco y dos dispositivos WinMM conectados a la vez.

El gestor compara las fechas de los ocho archivos de la cuenta en las transiciones del menú. En una copia privada se modificó solo el respaldo del grupo `0_6` y se comprobó su contenido en la generación publicada. Después de restaurarlo, cambiar de perfil y regresar, los ocho archivos coincidieron byte a byte.

La experiencia individual de J2 sigue abierta. La tabla de acciones de interfaz en `86E9B0` vincula `setPlayerDataSplitScreen` a `5DF010`, que contiene un retorno inmediato. La ruta de escritura de la interfaz en `61BA02` llama a `4A1270`, que devuelve cero. El escritor en `484990` usa un paso de `6018` bytes por índice de controlador. En la dirección que resultaría de extender la base de PC `17628AC` un paso, `17688C4`, ya existe un contador que incrementa `60712B`. La atribución de XP exige identificar la operación de partida que concede la recompensa y darle almacenamiento independiente antes de persistirla.

## Resistance y el cuerpo de J1 dentro de la cámara de J2

En la llamada de preparación de escena de `42C387`, el motor carga la traslación de los esqueletos desde `refdef + 0x4C`. Las instrucciones en `4B0895..4B08AD` la guardan en `2516A9C..2516AA4`. El cálculo del modelo resta esa base en `433769..433780` y el renderizador vuelve a sumarla en `4C17CC..4C17E8`. La cámara que observa la escena tiene su propia posición en `refdef + 0x18`.

En pantalla dividida, el gestor vincula la base de los esqueletos de J2 a la que usa el motor para el mundo antes de preparar la escena. Cada cámara conserva sus propios ojos, ángulos y arma. Un comando neutro de J2 también puede seleccionar el arma que recibió de su propio inventario.

Se reprodujo el defecto en Resistance con los jugadores frente a frente. Con la corrección, la captura tras el aterrizaje mostró ambos cuerpos a distancia y ambas pistolas en primera persona. Al hacer retroceder primero a J1 y después a J2, la segunda captura mostró el aumento de distancia desde ambas cámaras. La imagen se obtuvo del búfer final de Direct3D en una compilación de diagnóstico con controles guionizados. El ejecutable de juego se compiló sin esa entrada de prueba.

## Cadencia de movimiento en Resistance

Después de proyectar el estado local en `4B9030`, la rutina `430050` escribe la posición y orientación del cuerpo en la entidad gráfica. Al dibujar al compañero, `569E30` utiliza los campos `+0x10` y `+0x1C` para el modelo y sus accesorios. Cada jugador conserva ahora las últimas cuatro poses nativas del cuerpo. Ambas vistas interpolan esas poses con el reloj de presentación de la cámara. El margen visual es de 60 ms, incluidos 10 ms para la variación entre comandos y pasos de física. Un teletransporte, un cambio de entidad vinculada o un reinicio corta el historial.

El limitador de `458655` recibe dos pasadas por imagen compuesta durante la partida local. La opción `com_maxfps` conserva su valor. El modo individual y los menús conservan el limitador original.

| Medición en Resistance, 1920 × 1200 | Antes | Después |
| --- | ---: | ---: |
| Posiciones repetidas del compañero, con giro y marcha continuos y sin tope configurado | 79,1 % en J1 y 79,0 % en J2 | 0 % en ambas vistas |
| Intervalo mediano entre vistas del mismo jugador con `com_maxfps 60` | 32 ms | 16 ms |
| Percentil 95 del intervalo con el mismo límite | 34,2 ms en ambas vistas | 17,8 ms en J1 y 18,0 ms en J2 |

La comparación usó el mismo guion de entrada entre los segundos 6,5 y 17,75 del mapa. Los tiempos corresponden al envío de escenas al renderizador. El ejecutable jugable se compila sin instrumentación ni movimientos guionizados.

### Giro local y balanceo al andar

La cámara se construye en `575830`. La llamada en `57475A` usa la fase cíclica que `4B7C40` lee del byte bajo de `playerState + 0x18`. La velocidad se obtiene de `+0x28..0x30` en `42B3B0`. Antes, aunque la posición cambiaba en cada imagen, estos valores daban saltos cada 50 ms. El historial de cada jugador guarda ahora ambos datos. La posición se interpola con las velocidades de los extremos, limitada al intervalo entre dos posiciones confirmadas. La fase pasa de 255 a 0 sin retroceder. Se conserva el margen de 60 ms para la posición y el cuerpo del compañero.

Para el giro de los ojos, `57DE60` empaqueta los ángulos en vueltas de 16 bits. Cada cliente tiene 64 órdenes en `+0x70`, con paso `0x40` y contador en `+0x1070`. Se busca la orden que coincide con el tiempo ya simulado y se aplica a la cámara la diferencia hasta la última orden del mismo jugador. Si falta la referencia, la entrada está caducada, hay pausa o el control de la vista está restringido, se omite esa corrección. Se restaura el estado de simulación al salir de `575830`. No se adelanta la física ni se reenvían órdenes.

En Resistance a 1920 × 1200 se compararon los segundos 6,0 a 19,8 con avance y giro constantes de J1 y J2 en sentidos opuestos. Se convirtió el error angular frente a la última orden en tiempo equivalente según la velocidad de giro del guion. Esta medida incluye las oscilaciones de la vista y excluye el tiempo del dispositivo de entrada y de la pantalla.

| Mediciones con desfase angular equivalente superior a 30 ms | Antes | Después |
| --- | ---: | ---: |
| J1 | 1157 de 1157 | 0 de 1100 |
| J2 | 1156 de 1156 | 0 de 1101 |

En dos repeticiones se registraron 0 y 128 desviaciones adicionales en J1, y ninguna en J2. Las 128 desviaciones de la vista final de J1 iban por delante de la referencia. El contador no distingue balanceo, sacudidas u otras modificaciones aplicadas dentro de la cámara nativa. Por ello se añadió una medición de la orientación justo antes de `575830` en la compilación de diagnóstico. Las comprobaciones de `test_split_player_context.py` cubren también física a 20 Hz con vistas a 60, 90 y 120 Hz, cruce angular, pausa, órdenes ausentes y restauración de estado.

### Prueba con J1 manual y J2 simulado

La prueba en Resistance dejó a J1 bajo control del usuario. La copia de diagnóstico alimentó exclusivamente el mando de J2 con giros hacia J1 y movimiento frontal y lateral. El seguimiento es una prueba de entrada, sin navegación de obstáculos. El instalador y el ejecutable para jugar no incluyen esta automatización.

Entre los segundos 8 y 128, Direct3D completó 10 032 composiciones. El intervalo mediano fue de 11,76 ms y el percentil 95 de 14,88 ms. Tres intervalos superaron 32 ms (82,71, 34,50 y 33,09 ms). Estas marcas corresponden a la composición, no miden el tiempo hasta que el monitor muestra la imagen.

| Medición con las dos vistas activas | J1 | J2 |
| --- | ---: | ---: |
| Posiciones XY repetidas durante desplazamiento sostenido | 0 de 7586 | 0 de 4990 |
| Giros con error menor de 0,01° antes de los efectos de cámara | 4626 de 4626 | 4817 de 4817 |

Para contar una repetición se exigieron dos vistas consecutivas del mismo jugador, tiempo creciente, movimiento normal, velocidad horizontal superior a 60 unidades/s en ambas muestras y distancia horizontal menor de 0,001 unidades. La comprobación del giro usó únicamente pares de órdenes disponibles en la captura con una separación de hasta 125 ms y comparó el ángulo previo a los efectos con la orientación confirmada más el cambio de entrada local.

## Arsenal local y tiempo de cada cámara

El ejecutable verificado llama a `416150` desde `57F58E` después de dibujar la escena. La decisión sobre la interfaz del arsenal usa la vista activa y el solicitante del menú. El registro de ventanas empieza en `1C00E94`, con el contador en `1C00ED4`, el nombre en `ventana+4` y la visibilidad en `ventana+4C`. El campo de propiedad en `MENU_DATA_ADDRESS+40200` vale cero para la interfaz normal, uno para J1 y dos para J2. El arsenal de J2 recibe la navegación mediante `4D9850` y deja libre la entrada de J1. El cierre consume la pulsación hasta que se suelte. La pausa y los menús principales conservan el comportamiento del motor.

En Resistance se identificaron 26 menús de compra y 2513 elementos. `split_armory.hpp` prepara ventanas y pila privadas para J2. El bit 0 del propietario corresponde a J1 y el bit 1 a J2. Las pruebas de x86 cubren dos aperturas del mismo menú, navegación, destinatarios de respuesta y ambos órdenes de cierre. Falta verificar compras simultáneas en una partida real.

El reloj que se actualiza en `4E62F0` mide una pasada. Dentro de `575830` cada cámara recibe en `984B74` el tiempo desde su propia vista anterior y en `984B7C` su instante previo. Al volver se restauran los valores globales. Para el desplazamiento visual se estima el periodo de cada vista con un promedio móvil, con corrección limitada a entre −5 y +3 ms sobre el margen de 60 ms. El cuerpo visible del compañero utiliza la fase de quien lo observa. El avance de las animaciones, las órdenes y la física conservan su tiempo real. La pausa y las discontinuidades reinician el filtro.

La sesión de diagnóstico entregó 21 593 composiciones. En movimiento sostenido hubo cero posiciones XY repetidas en 14 507 intervalos de J1 y 6 011 de J2. Hubo un intervalo de composición de 106 ms. El filtro de posición no elimina un bloqueo de CPU o GPU.

Para comparar la versión anterior y la final se reprodujeron 3 060 pares de marcas de tiempo de los segundos 8 a 46 con marcha recta constante y física a 20 Hz en el emulador x86. Se mide la distancia entre imágenes dividida por la velocidad de referencia, expresada en milisegundos. Esta prueba aísla el avance de la cámara de la variación de la entrada manual. Los tiempos corresponden a la composición previa a Present.

| Medición de la marcha | J1 anterior | J1 actual | J2 anterior | J2 actual |
| --- | ---: | ---: | ---: | ---: |
| Desviación estándar del avance por imagen, ms equivalentes | 1,901 | 1,477 | 1,911 | 1,469 |
| Error absoluto frente al intervalo de composición, percentil 95, ms | 4,447 | 3,898 | 3,811 | 3,710 |
| Velocidad media, unidades/s | 190,000 | 190,000 | 190,000 | 190,004 |

En la carpeta de prueba local `Arsenal local/Mediciones` se conservan las marcas de tiempo en `resistance.csv` y el comparador `comparar.py`. Se necesitan los dos ejecutables de laboratorio, Python, pefile y Unicorn. Las pruebas de regresión del repositorio incluyen un caso sintético de intervalos alternos de 10 y 14 ms y dos personajes caminando en paralelo.

## Manos en primera persona y repetición de partida

| Punto en IW5SP | Función en pantalla dividida local |
| --- | --- |
| `0x42C87F` y `0x42C890` | La cámara guarda la pose y el tiempo transcurrido de su vista. El dibujo de manos consume la muestra una vez, con comprobación del tiempo de cámara, comando y modo de movimiento. |
| `0x5786BA` y `0x64D796` | El dibujo usa el intervalo de esa vista y la fase de marcha que usó la cámara. Después se restauran los tiempos y el estado de simulación. |
| `0x56B18D` y `0x5774C4` | La ruta local omite la mezcla nativa entre instantáneas. El árbol de animación, la cámara y las manos reciben la fracción visual de apuntado de su jugador (`PS+0x338`). El historial se invalida al cambiar de objeto o al perder continuidad. |
| `0x515FBC` | Al admitir dos jugadores locales se descartan los comandos de J2 de la ronda anterior, incluidos los pendientes de enviar. Se conservan los dispositivos asignados. |
| `0x50A4C0` y `0x4426C0` | El motor consume los 64 comandos de 64 bytes en `cl[1]+0x70` con contadores en `+0x1070/+0x1074`. El último comando de servidor ocupa `[0x1E06940,0x1E06980)`. El puntero a la entidad queda fuera. |

La interpolación de apuntado parte de dos muestras confirmadas. Puede añadir un intervalo de simulación de retardo visual (unos 50 ms a 20 Hz). No adelanta el comando ni modifica el inventario. En una partida de Resistance, al comparar imágenes consecutivas separadas por 4 a 29 ms con al menos una fracción visual intermedia y ambos estados de movimiento normales, la fracción original se repitió en 680 de 888 intervalos de J1 y 446 de 576 de J2. La fracción visual cambió en todos. Se mide la entrada a la animación, no los FPS ni la posición final de cada hueso.

En dos repeticiones previas el reloj de J2 quedó fijo en 224359 y 256390 ms. `test_guest_replay` reproduce ambas marcas con comandos pendientes y comprueba que el primer comando nuevo llega al servidor con el equipo propio de J2. La prueba simula la aceptación del equipo y observa la llamada de reconstrucción del modelo externo. En la prueba real de Resistance el mapa pasó de 139065 a 303 ms y J2 tenía un comando de 300 ms. Tras el inicio se vio el modelo en las dos vistas.

## Registro del HUD y desenfoque de pausa

En Resistance se observaron 43 menús en J1 y cero en J2 con el HUD habilitado en ambas vistas. Tras registrar las listas en `485A80` y `485AC4`, el adaptador en `485B59` crea ventanas privadas para J2. Se midieron 43 menús por vista antes y después de recargar el mapa. Los contextos están separados por `0x2298` bytes. El índice físico de ventana es cero en ambos porque `44C892` y `6256F2` indexan campos de un solo cliente en los recursos de PC.

| Ruta del motor | Comprobación |
|---|---|
| `626D64` | El contador en `+0xA38` publica la lista de `+0x38` solo después de reconstruir todos los menús, sus elementos y sus enlaces al padre. |
| `620470` y `5758C6` | El menú `pause_blur` aportaba un radio de 4,8 a `interfaz + 0x34` y a `refdef + 0x5C` en J2. La copia de J2 inicia ese menú oculto. Los efectos de daño y el filtro de pausa original de J1 conservan su ruta nativa. |
| `4813E6`, `538B80` y `55F065` | Con la marca de tiempo a cero la opacidad de munición también era cero. El evento 1 de `49E350` actualiza `9950C8` y `9950D4` en el contexto de J2. Se renueva a mitad del intervalo configurado para evitar el fundido de los últimos 700 ms durante la inactividad. |

La prueba de Resistance mostró reservas distintas en ambas vistas y el indicador de postura al agacharse J2. La renovación a mitad de intervalo se verificó en x86 con un tiempo configurado de 30 segundos.

## Progreso y saldo en Supervivencia

| Ruta | Propietario y datos |
|---|---|
| `64E6C3`, `64E6D5` | El segundo argumento conserva el jugador lógico aunque `4A1270` devuelva el mando cero. J1 conserva el archivo nativo. J2 carga un banco de 0x2000 bytes separado por cuenta y perfil. Un banco nuevo solo hereda los ocho bytes de versión y firma del esquema. |
| `517C00`, `5D9125` | Datos del servidor en `1E006C8 + jugador * 3E78h`, disponibles con máscara `7F`. Se observaron XP en +8, etiquetas de desafíos en +2385 y +2418, saldo en +2713 y variación en +2717. Estos desplazamientos son decimales. |
| `4DDAD5`, `4DEB8C` | Los mensajes N nuevos de J2 marcan su propio guardado pendiente. Se evita su aplicación a la cuenta cero por `56BE10`. El hilo de interfaz comprueba el esquema antes de guardar con reemplazo atómico. |
| `6147EA`, `61491A` | Las expresiones leen el banco de su vista o el del propietario de la tienda. En solitario y en línea se usa la ruta original. |
| `617D21`, `617D8C` | Cada vista usa sus propias entradas de generación, fotograma y resultado en +10h, +20h y +30h de la expresión. El evaluador recupera el índice físico original antes de leer las ventanas. |
| `613B83`, `54D219` | Los relojes de J2 usan el tiempo de interfaz y sus propios eventos. Solo cambia el inicio de la animación de efectivo cuando cambia su saldo. |

En Resistance se observaron 775 y 374 créditos tras una compra, con desafíos de distinto valor. Al reiniciar, J2 recuperó 474 XP y ambos saldos de partida comenzaron en cero. La regresión x86 comprueba ambos órdenes de evaluación dentro de un solo fotograma.
