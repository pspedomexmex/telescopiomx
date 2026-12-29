# Instalación desde cero en Kali Linux (Etapa 1)

Guía completa para dejar el firmware corriendo en el ESP32 desde una Kali
limpia. El hardware ya está armado; esto es solo la parte de software.

> En Linux **no se instala driver CH340**: ya viene en el kernel (módulo
> `ch341`). A cambio, hay que arreglar **permisos del puerto** y, a veces, quitar
> `brltty`. Eso está incluido abajo.

---

## Paso 0 — Preparación del sistema (una sola vez)

```bash
# 1. Actualiza e instala utilidades básicas
sudo apt update
sudo apt install -y git libfuse2

# 2. Da permiso a tu usuario para usar el puerto serie
sudo usermod -aG dialout $USER

# 3. Quita brltty (secuestra el chip CH340 en Debian/Kali). Preventivo.
sudo apt remove -y brltty 2>/dev/null || sudo systemctl mask brltty
```

**IMPORTANTE:** después del `usermod`, **cierra sesión y vuelve a entrar**
(o reinicia). Si no, al cargar el firmware saldrá "permission denied".

---

## Paso 1 — Instalar el Arduino IDE

```bash
# Descarga el AppImage 2.x desde https://www.arduino.cc/en/software
#   (Linux AppImage 64 bit). Luego, en la carpeta donde quedó:
chmod +x arduino-ide_*.AppImage
./arduino-ide_*.AppImage
```

Si el AppImage no abre por FUSE, ya instalaste `libfuse2` arriba; vuelve a
intentar. (Alternativa CLI: `arduino-cli`, si lo prefieres; pídemela.)

---

## Paso 2 — Agregar el soporte de ESP32

Dentro del Arduino IDE:

1. **File → Preferences**.
2. En **"Additional boards manager URLs"** pega:
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. **OK**. Luego **Tools → Board → Boards Manager**.
4. Busca **esp32** e instala **"esp32" by Espressif** (baja varios MB).

---

## Paso 3 — Conectar la placa y confirmar el puerto

Conecta el ESP32 por USB y en una terminal:

```bash
ls /dev/ttyUSB*     # debe aparecer /dev/ttyUSB0
dmesg | tail        # debe decir "ch341-uart ... now attached to ttyUSB0"
```

**Si NO aparece `/dev/ttyUSB0`:**
- Vuelve a correr el paso de `brltty` (paso 0.3), desconecta y reconecta.
- Prueba otro cable USB (que sea **de datos**, no solo de carga).

---

## Paso 4 — Bajar el código del proyecto

```bash
git clone https://github.com/pspedomexmex/telescopiomx
cd telescopiomx/firmware/push_to_esp32_mpu6050
```

---

## Paso 5 — Crear tu `secrets.h`

```bash
cp secrets.example.h secrets.h
nano secrets.h        # o tu editor preferido
```

Cambia la clave del WiFi por una tuya de **12 caracteres o más**:

```c
#define AP_SSID "telescopio"
#define AP_PASS "pon-tu-clave-de-12-o-mas"
```

Guarda y cierra (`secrets.h` no se sube a git, está en `.gitignore`).

---

## Paso 6 — Abrir y cargar el firmware

1. En el Arduino IDE: **File → Open** y abre
   `firmware/push_to_esp32_mpu6050/push_to_esp32_mpu6050.ino`.
2. **Tools → Board → ESP32 Arduino → ESP32 Dev Module**.
3. **Tools → Port → `/dev/ttyUSB0`**.
4. Pulsa **Upload** (la flecha →).
5. Si se queda en `Connecting.....` : **mantén pulsado el botón BOOT** del ESP32
   hasta que empiece a subir, y suéltalo.

---

## Paso 7 — Probar

1. **Tools → Serial Monitor**, velocidad **115200**. Debe salir:
   ```
   Red WiFi "telescopio" lista. En el celular abre:  http://192.168.4.1
   ```
2. En el **celular**: conéctate por WiFi a la red **telescopio** con tu clave.
3. Abre el navegador en **http://192.168.4.1**.
4. **Inclina el sensor**: la **altura** debe moverse. (El azimut dirá
   "espera encoder"; es lo correcto por ahora.)

Si al inclinar la altura **baja** cuando debería subir: cambia
`INVERTIR_ALT` a `true` en el `.ino` y vuelve a cargar.

---

## Solución de problemas

| Síntoma | Causa / arreglo |
|---|---|
| No aparece `/dev/ttyUSB0` | `brltty` (paso 0.3) o cable solo de carga. |
| "Permission denied" al subir | Falta el grupo `dialout` o no reiniciaste sesión (paso 0.2). |
| Se queda en `Connecting.....` | Mantén pulsado **BOOT** al iniciar la carga. |
| Monitor Serie: "el MPU no respondió" | Cambia `MPU_ADDR` de `0x68` a `0x69` en el `.ino`; revisa los 4 cables. |
| El celular no abre la página | Confirma que estás en la red **telescopio**; desactiva "cambiar a datos si no hay internet". |

---

## Resumen en comandos (lo esencial)

```bash
sudo apt update && sudo apt install -y git libfuse2
sudo usermod -aG dialout $USER            # luego reinicia sesión
sudo apt remove -y brltty
# instala Arduino IDE (AppImage) y el soporte esp32 desde el IDE
git clone https://github.com/pspedomexmex/telescopiomx
cd telescopiomx/firmware/push_to_esp32_mpu6050
cp secrets.example.h secrets.h && nano secrets.h   # cambia la clave
# abre el .ino en Arduino IDE -> ESP32 Dev Module -> /dev/ttyUSB0 -> Upload
```
