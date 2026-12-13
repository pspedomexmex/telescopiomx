# Firmware ESP32 — Etapa 1 (celular por WiFi, sin laptop)

Esta etapa prueba toda la cadena **sensor → WiFi → celular** con el mínimo de
hardware (**ESP32 + BNO055**), sin encoder y sin riesgo eléctrico. El ESP32 crea
su propia red WiFi y sirve una página que muestra la **altura y el azimut en
vivo**. No necesita internet.

> La página es la misma que puedes abrir hoy en el navegador:
> [`web/index.html`](../web/index.html). Se incrusta en el firmware con
> `python firmware/build_firmware.py` (no edites el `.ino` a mano).

## Qué necesitas en la laptop (solo para cargar el firmware, una vez)

Cargar el programa al ESP32 se hace una vez por USB. Después ya es solo-celular.

1. **Arduino IDE** (o arduino-cli).
2. **Soporte para ESP32**: en Preferencias añade la URL de tarjetas
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`,
   luego en el Gestor de Tarjetas instala **esp32 (Espressif)**.
3. **Driver USB CH340** (estas placas lo usan) para que aparezca el puerto COM.
4. Librerías (Gestor de Librerías): **Adafruit BNO055** y **Adafruit Unified Sensor**.

## Cableado (I2C, 4 cables, 3.3 V — sin riesgo)

| BNO055 | ESP32 |
|---|---|
| VIN | 3V3 |
| GND | GND |
| SDA | GPIO 21 |
| SCL | GPIO 22 |

## Cargar

1. Copia `secrets.example.h` como **`secrets.h`** y cambia la clave
   (mínimo 12 caracteres). `secrets.h` no se sube a git.
2. Si editaste la página, regénera el `.ino`:
   `python firmware/build_firmware.py`
3. Abre `push_to_esp32/push_to_esp32.ino` en Arduino IDE.
4. Placa: **ESP32 Dev Module**. Selecciona el puerto COM del ESP32.
5. Sube (Upload). Abre el **Monitor Serie a 115200**: debe decir la IP
   (normalmente `192.168.4.1`).

## Primera prueba desde el celular

1. En el celular, entra a Ajustes → WiFi y conéctate a la red **`telescopio`**
   (o el nombre que pusiste), con tu clave.
2. Abre el navegador en **`http://192.168.4.1`**.
3. Mueve el sensor: la **altura** cambia al inclinarlo; el **azimut** al girarlo.
4. Para calibrar la brújula, mueve el tubo en forma de **ocho** unos segundos
   hasta que el indicador "Brújula" diga **lista** (cm llega a 3).

> **Si Android se queja de que la red "no tiene internet"** y quiere
> desconectarse: entra a esa red y elige "mantener conexión" / desactiva
> "cambiar a datos móviles automáticamente". En el campo no necesitas internet.

## Lo que esta etapa NO hace todavía

No calcula dónde están las estrellas ni te guía a un objeto: solo muestra hacia
dónde apunta el tubo. Eso llega en la **Etapa 2** (cálculo de posiciones en C +
"ir a" en la página). Esta etapa existe para confirmar que el sensor, el WiFi y
el celular funcionan juntos antes de seguir.
