# Instalación desde cero en Windows (Etapa 1)

Guía completa para dejar el firmware corriendo en el ESP32 desde Windows. El
hardware ya está armado; esto es solo la parte de software.

> En Windows **sí** hay que instalar el driver CH340 (no viene incluido como en
> Linux). Y el **Administrador de dispositivos** es tu mejor amigo para saber al
> instante si la laptop ve la placa.

---

## Paso 1 — Instalar el driver CH340

El ESP32 usa el chip **CH340** para comunicarse por USB. Windows necesita su driver.

1. Descárgalo del fabricante: **`www.wch-ic.com`** (busca "CH341SER" / "CH340"),
   o busca en Google **"CH340 driver Windows"**.
2. Ejecuta el instalador y dale **Install**.
3. Reinicia si te lo pide.

---

## Paso 2 — Instalar el Arduino IDE

- Descárgalo de **https://www.arduino.cc/en/software** (versión Windows) e instálalo.

---

## Paso 3 — Conectar la placa y confirmar el puerto COM

Este paso te dice de inmediato si todo va bien.

1. Conecta el ESP32 con un **cable de datos** (¡no de solo carga!) al **USB del
   propio ESP32** (la placa de arriba), **directo a la laptop** (no a un dock).
2. Abre el **Administrador de dispositivos** (clic derecho en Inicio →
   Administrador de dispositivos).
3. Despliega **"Puertos (COM y LPT)"**:
   - Sale **"USB-SERIAL CH340 (COM3)"** → ¡perfecto! Anota el número **COMx**.
   - Sale con **triángulo amarillo ⚠️** → falta el driver (repite el Paso 1).
   - **No aparece nada** al conectar → es **cable de solo carga** o **puerto
     equivocado** (ver Solución de problemas).

---

## Paso 4 — Agregar el soporte de ESP32

En el Arduino IDE:

1. **File → Preferences**. En **"Additional boards manager URLs"** pega:
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
2. **Tools → Board → Boards Manager** → busca **esp32** → instala **"esp32" by
   Espressif Systems**.

---

## Paso 5 — Bajar el código

Con Git (o descarga el ZIP desde GitHub con **Code → Download ZIP**):

```
git clone https://github.com/pspedomexmex/telescopiomx
```

Entra a la carpeta `telescopiomx\firmware\push_to_esp32_mpu6050\`.

---

## Paso 6 — Crear tu `secrets.h`

1. Copia `secrets.example.h` y renómbralo **`secrets.h`**.
2. Ábrelo (Bloc de notas) y cambia la clave por una tuya de **12+ caracteres**:
   ```c
   #define AP_SSID "telescopio"
   #define AP_PASS "pon-tu-clave-de-12-o-mas"
   ```

---

## Paso 7 — Cargar el firmware

1. **File → Open** → `push_to_esp32_mpu6050.ino`.
2. **Tools → Board → ESP32 Dev Module**.
3. **Tools → Port → COMx** (el que viste en el Administrador de dispositivos).
4. **Upload** (la flecha →).
5. Si se queda en `Connecting.....` : **mantén pulsado el botón BOOT** del ESP32
   hasta que empiece a subir, y suéltalo.

---

## Paso 8 — Probar

1. **Tools → Serial Monitor**, velocidad **115200**. Debe salir:
   `Red WiFi "telescopio" lista. ... http://192.168.4.1`
2. En el **celular**: conéctate por WiFi a la red **telescopio** con tu clave.
3. Abre el navegador en **http://192.168.4.1**.
4. **Inclina el sensor**: la **altura** debe moverse. (El azimut dirá
   "espera encoder"; es lo correcto por ahora.)

Si al inclinar la altura **baja** cuando debería subir: cambia `INVERTIR_ALT` a
`true` en el `.ino` y vuelve a cargar.

---

## Solución de problemas

| Síntoma | Causa / arreglo |
|---|---|
| No aparece nada en "Puertos (COM y LPT)" al conectar | **Cable de solo carga** (prueba con el que sincroniza tu celular) o estás en el **USB del shield** en vez del **USB del ESP32**. Los LEDs prenden igual aunque el cable sea de solo carga. |
| Aparece con triángulo amarillo ⚠️ | Falta o falló el **driver CH340** (Paso 1). |
| Se queda en `Connecting.....` | Mantén pulsado **BOOT** al iniciar la carga. |
| Monitor Serie: "el MPU no respondió" | Cambia `MPU_ADDR` de `0x68` a `0x69` en el `.ino`; revisa los 4 cables. |
| El celular no abre la página | Confirma que estás en la red **telescopio**; desactiva "cambiar a datos si no hay internet". |

> **Nota del diagnóstico:** si la placa prende sus LEDs pero no aparece ningún
> puerto COM, el problema NO es Windows ni el driver: es físico (cable de solo
> carga o puerto del shield). Un cable de datos en el puerto del ESP32 lo resuelve.
