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

La inserción nativa en `61A930` ordena la pila por el byte de `menuData + D0`. Las instrucciones en `61A979` y `61A97F` comparan los dos paneles. La copia anterior tenía exactamente `D0` bytes. En el gestor de perfiles, el byte siguiente pertenecía al siguiente puntero del área de menús. El perfil quedó debajo de Operaciones especiales. Con la copia de `D4` bytes el perfil recuperó la prioridad 180 de su plantilla y el menú de fondo conservó 64. Se compararon las 13 copias con las plantillas cargadas. Al ejecutar las acciones de los botones en orden se llegó a `so_survival_mp_paris` con dos clientes y J2 en estado 4.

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
