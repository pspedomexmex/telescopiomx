# Firmware ESP32 — Etapa 1 (celular por WiFi, sin laptop)

El ESP32 crea su propia red WiFi y sirve una página que muestra la orientación
del tubo **en vivo** en el celular. No necesita internet. La página es la misma
que puedes abrir hoy en el navegador ([`web/index.html`](../web/index.html)) y
se incrusta en el firmware con `python firmware/build_firmware.py`
(no edites el `.ino` a mano; edita el HTML y vuelve a generar).

## Elige tu firmware según el sensor

| Carpeta | Sensor | Qué muestra |
|---|---|---|
| **`push_to_esp32_mpu6050/`** | **MPU-6050 (GY-521)** | **Altura** en vivo. El azimut dice "espera encoder" (el MPU-6050 no tiene brújula; el azimut llega con el encoder). |
| `push_to_esp32/` | BNO055 | Altura **y** azimut (brújula). Alternativa si usas ese sensor. |

> Si compraste el **MPU-6050**, usa la carpeta `push_to_esp32_mpu6050/`.

## Cableado (I2C, 4 cables, 3.3 V — sin riesgo)

| Sensor | ESP32 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO 21 |
| SCL | GPIO 22 |

El MPU-6050 usa la dirección I2C **0x68**. Si al arrancar el Monitor Serie dice
que no respondió, cambia `MPU_ADDR` a **0x69** en el `.ino` (algunos módulos
traen el pin AD0 en alto).

## Qué necesitas en la laptop (solo para cargar, una vez)

1. **Arduino IDE** (o arduino-cli).
2. **Soporte ESP32**: en Preferencias añade la URL de tarjetas
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
   y en el Gestor de Tarjetas instala **esp32 (Espressif)**.
3. **Driver USB CH340** para que aparezca el puerto COM.
4. Librerías:
   - **MPU-6050:** ninguna extra (se lee por registros con `Wire`).
   - **BNO055:** *Adafruit BNO055* + *Adafruit Unified Sensor*.

## Cargar

1. En la carpeta de tu firmware, copia `secrets.example.h` como **`secrets.h`**
   y cambia la clave (mínimo 12 caracteres). `secrets.h` no se sube a git.
2. Si editaste la página, regenera: `python firmware/build_firmware.py`
3. Abre el `.ino` de tu carpeta en Arduino IDE.
4. Placa: **ESP32 Dev Module**. Selecciona el puerto COM.
5. Sube (Upload) y abre el **Monitor Serie a 115200**: dirá la IP
   (normalmente `192.168.4.1`).

## Primera prueba desde el celular

1. Conéctate por WiFi a la red **`telescopio`** (o el nombre que pusiste) con tu clave.
2. Abre el navegador en **`http://192.168.4.1`**.
3. Inclina el sensor: la **altura** cambia. (Con MPU-6050 el azimut queda en
   "espera encoder"; es lo esperado hasta tener el encoder.)
4. Ajuste: si al levantar el tubo la altura **baja**, cambia `INVERTIR_ALT` a
   `true` en el `.ino`.

> **Si Android dice que la red "no tiene internet"** y quiere desconectarse:
> entra a esa red y elige "mantener conexión" / desactiva el cambio automático a
> datos móviles. En el campo no necesitas internet.

## Qué sigue

Esta etapa solo **muestra** la orientación; no calcula estrellas ni guía. Eso es
la **Etapa 2**: portar a C el cálculo de posiciones y el "ir a" en la página.
Con el MPU-6050, la Etapa 2 ya necesita el encoder para el azimut.
