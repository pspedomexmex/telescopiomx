# Reporte de sesión — Telescopio push-to (29–30 dic 2026)

Trabajo hecho con Claude Code en la terminal. Repo: github.com/pspedomexmex/telescopiomx (rama main).

## Resumen en 5 líneas
- Se arregló la página que se quedaba en "conectando…" y los parpadeos de "SIN CONEXIÓN".
- Se reemplazó el servidor web del ESP32 por uno propio no bloqueante.
- Se inició la **Etapa 2: buscador de planetas** (cálculo offline en el celular, verificado contra astropy).
- Se arreglaron un bug del preprocesador de Arduino y los fallos del sensor I2C.
- Se agregó el botón **"¡Lo tengo!"** para calibrar con el planeta centrado (v8, falta probar en campo).

## Estado de versiones
| Versión | Qué tiene | GitHub | Probada en ESP32 |
|---|---|---|---|
| v3 | Página robusta: ya no se queda en "conectando" | commit b0a23da | Sí |
| v4 | Servidor HTTP propio, sin parpadeos | commit f094ac1 | Sí |
| v7 | Buscador de planetas + pagina.h + recuperación I2C | commit 0faef4d | Sí (hasta "✓ ALTURA OK") |
| v8 | Botón "¡Lo tengo!" + este reporte | commit 6824a36 | **No** (falta probar en campo) |

## Bugs resueltos (causa → arreglo). NO reintroducir.
1. **"Conectando…" eterno.** El `<script>` iba al final del HTML, después del video NoSleep; si el ESP32 cortaba o atoraba el envío, el script nunca corría.
   → Script en `<head>`, ES5, arranca sin esperar al DOM, escrituras a prueba de nulos, timeout total de 1.5 s por lectura (fetch + AbortController, o XHR en navegadores viejos), perro guardián que revive el bucle, errores de JS visibles en pantalla.
2. **Parpadeo "SIN CONEXIÓN".** `WebServer.h` atiende una conexión a la vez y espera 5 s fijos (`HTTP_MAX_DATA_WAIT`, no configurable en core 4.0.0) a las conexiones de reserva que abre Chrome sin pedir nada.
   → Servidor HTTP propio sobre `WiFiServer`: 6 conexiones en paralelo, cierra las ociosas en 700 ms, solo GET (`/`, `/datos`, `/favicon.ico`). **No volver a WebServer.h.**
3. **Página v5 "muerta" (todo estático).** El preprocesador de Arduino (ctags) confundió las `function x(...)` del JavaScript con C++ y metió prototipos y `#line` DENTRO de la página.
   → La página va en `firmware/*/pagina.h` (generado), nunca dentro del `.ino`. Los tipos del servidor van arriba, antes de la primera función. Detector temprano de errores de JS en un `<script>` aparte.
4. **"SENSOR SIN LECTURA" casi siempre.** El bus I2C se quedaba trabado (el MPU-6050 no se reinicia cuando se reinicia el ESP32, p. ej. al grabar).
   → Reintento, liberación del bus (9 pulsos de SCL + STOP), re-inicio del sensor, búsqueda en 0x68/0x69, tolera fallos sueltos (< 500 ms). `/datos` ahora trae `i2c` (último código), `err` (fallos) y `rec` (recuperaciones). La página muestra la causa ("no responde", "bus trabado", "sensor dormido"…).
5. **El IDE grababa la versión vieja.** Arduino IDE no recarga un `.ino` que cambió en disco.
   → Cerrar el IDE sin guardar y reabrir antes de grabar; verificar la versión con Ctrl+F.

## Etapa 2 — buscador de planetas
- **Motor astronómico en JS** (objeto `Astro` en `web/index.html`, offline, sin librerías): elementos keplerianos JPL/Standish + tiempo de luz + precesión; Luna con fórmulas del Astronomical Almanac + paralaje topocéntrico; refracción (Sæmundsson) corregida por la presión a 2240 m.
- **Precisión vs astropy** (360 casos, 2024–2032, `web/ref_astropy.json`): planetas < 0.09°, Luna < 0.23°. Regenerar con `python web/generar_ref_astropy.py` (necesita astropy).
- **Interfaz:** lista de 8 cuerpos (Luna y Mercurio–Neptuno) ordenada por altura; al tocar uno: "▲ SUBE / ▼ BAJA x°", "✓ ALTURA OK" (tolerancia 1°), ámbar a menos de 3°. Azimut en palabras ("gira hacia el este (85°)") porque aún no hay encoder; con azimut ya da "◀ IZQUIERDA / DERECHA ▶" y "¡AHÍ ESTÁ!".
- **Seguridad:** aviso si el planeta está a menos de 15° del Sol con el Sol arriba; el Sol no aparece en la lista; nunca guía con datos viejos ("— sin sensor —").
- **Ubicación:** editable desde la página (se guarda en el celular). Por defecto Ecatepec: 19.60 N, −99.05, 2240 m. Usa la hora del celular.
- **v8 "¡Lo tengo!":** con el planeta centrado en el ocular, la diferencia entre el sensor y la altura calculada se toma como error de montaje y se corrige para todo lo que sigue (y el azimut cuando haya encoder). Rechaza si la diferencia es > 15°. Se guarda en el celular junto con el último planeta elegido (en incógnito no persiste).

## Archivos clave
- `web/index.html` — fuente única de la UI (versión en `VERSION` y en la etiqueta "pág vN").
- `firmware/build_firmware.py` — genera los `.ino` y los `pagina.h` desde `web/index.html`. Correr tras cada cambio: `python firmware/build_firmware.py`.
- `firmware/push_to_esp32_mpu6050/` — firmware que se usa (MPU-6050): `.ino` + `pagina.h` + `secrets.h` (no se sube).
- `web/test_pagina.js` — arnés en Node con DOM, fetch y reloj simulados: `node web/test_pagina.js` (34 pruebas).
- `web/generar_ref_astropy.py` y `web/ref_astropy.json` — referencia de astropy para las pruebas.

## Flujo de trabajo acordado
1. Editar `web/index.html` → `python firmware/build_firmware.py` → `node web/test_pagina.js`.
2. Compilar antes de pedir grabar, con el arduino-cli que trae el IDE (`%LOCALAPPDATA%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe`, fqbn `esp32:esp32:esp32`), usando una copia con `secrets.example.h`. Verificar que `build/sketch/pagina.h` sea idéntico a `web/index.html` y que el `.ino.cpp` no contenga `function `.
3. Subir el número de versión "pág vN" en cada cambio.
4. Grabar: cerrar Arduino IDE sin guardar, reabrir el `.ino`, Ctrl+F "vN" en la pestaña `pagina.h`, COM5 → Subir. Después, desconectar el USB ~5 s.
5. Probar en el celular (`http://192.168.4.1`), en pestaña normal para que se guarde la calibración.
6. Push solo cuando el usuario lo pida. La carpeta local no es repo git (vino de ZIP): se clona el repo aparte, se copian los archivos cambiados, se verifica que no vayan `secrets.h` ni la clave y se hace push.

## Seguridad
- `secrets.h` (clave WiFi, mínimo 12 caracteres) nunca se sube; en cada push se verificó que no estuviera rastreado y que la clave no apareciera en ningún archivo.
- El servidor del ESP32 solo acepta GET de lectura.

## Pendientes (en orden)
1. Grabar y probar v8 (ya está en GitHub): calibrar con "¡Lo tengo!" en Júpiter y ver si Marte cae más cerca.
2. Revisar `err` y `rec` en `http://192.168.4.1/datos` después de una noche; si `err` sube mucho, revisar la alimentación del MPU-6050.
3. Azimut real con encoder (la página ya está lista; falta hardware + firmware). La brújula del celular no sirve: el navegador la bloquea en páginas http.
4. Opcional: estrellas brillantes en la lista (el catálogo ya existe en `push_to.py`).
