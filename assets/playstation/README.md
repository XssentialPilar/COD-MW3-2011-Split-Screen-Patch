# Indicaciones de PlayStation para pantalla dividida

Los 136 vectores de `Vector/` proceden de [Input Prompts 1.5A de Kenney](https://kenney.nl/assets/input-prompts). Consulta [la licencia CC0 incluida](License.txt). Los PNG son una adaptación para este proyecto. No se necesitan recursos de otro juego.

## Uso

El juego identifica el modelo por el dispositivo asociado a cada jugador. En el registro, pulsa ✕ para unirte, ○ para salir, □ para el perfil y △ para el almacenamiento cuando esté disponible. En las pantallas compartidas, las indicaciones siguen al jugador que navega. La pausa conserva el mando del jugador que la abrió.

| Mando detectado | Resumen | Pausa |
| --- | --- | --- |
| DualShock 3 | SELECT | START |
| DualShock 4 | SHARE | OPTIONS |
| DualSense y DualSense Edge | Crear | Opciones |

La versión de PC puede recibir solo un dispositivo virtual Xbox cuando un programa traduce el mando a XInput. En ese caso se muestran los símbolos de Xbox. Un dispositivo Sony sin modelo identificable usa la presentación de DualShock 4. No se deduce la marca de un segundo dispositivo por la presencia del primero.

## Archivos

- `HD/` contiene 136 PNG transparentes a 512 × 512. La vista general está en `preview.png`.
- `detail.png`, `runtime.png` y `small.png` muestran selecciones a 128, 32 y 16 píxeles. En el último nivel se abrevian los nombres de las teclas centrales.
- `index.json` define el orden de los 136 iconos en `buttons.bgra`. Los 24 controles básicos y las cuatro variantes centrales para PS4 y PS5 tienen niveles de 128, 64, 32 y 16 píxeles. El resto tiene niveles de 64, 32 y 16. El juego crea la textura la primera vez que aparece el icono.
- Para regenerar el catálogo desde el proyecto, ejecuta `node assets/playstation/build.mjs` con Node 22.2 o posterior antes de compilar el juego. El generador comparte `assets/prompt_raster.mjs` con el catálogo de Xbox.

El HUD y los menús resuelven las acciones del juego según el mando activo. Las variantes adicionales pueden insertarse en un texto específico para PlayStation mediante `[PS:nombre_del_vector]`, por ejemplo `[PS:playstation5_touchpad_swipe_left]`. El catálogo incluye mandos, paneles y gestos. Un gráfico de un gesto no añade esa acción a la configuración de controles.
