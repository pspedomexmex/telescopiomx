# Firmware del ESP32 (Fase 1 — pendiente)

Aquí va `push_to_esp32/push_to_esp32.ino`, el firmware que lee los sensores
(encoder de azimut + BNO055 para altura) y envía líneas JSON por USB/WiFi.

Todavía no está en el repo: se agrega cuando empiece la Fase 1 (hardware en la
mesa). La clave del WiFi vivirá en `secrets.h`, que está en `.gitignore` y
**no** se sube.
