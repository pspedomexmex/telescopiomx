#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
build_firmware.py — Genera los .ino incrustando web/index.html.

Produce DOS firmwares desde la misma página probada:
  - push_to_esp32_mpu6050/  -> sensor MPU-6050 (altura; azimut con encoder después)
  - push_to_esp32/          -> sensor BNO055  (altura + azimut por brújula)

Así la página que sirve el ESP32 es EXACTAMENTE la que pruebas en el navegador.
Si editas web/index.html, vuelve a correr:  python firmware/build_firmware.py
"""
import pathlib
import sys

RAIZ = pathlib.Path(__file__).resolve().parent.parent
HTML = RAIZ / "web" / "index.html"
DELIM = ")PAGINA\""   # cierre del raw string literal de C++

# --- Bloque común de WiFi + servidor (idéntico en ambos firmwares) -----------
COMUN_WIFI = r'''
void manejarRaiz() {
  // no-store: evita que el navegador muestre una página vieja en caché
  // (si no, tras actualizar el firmware sigue viendo la anterior).
  server.sendHeader("Cache-Control", "no-store, must-revalidate");
  server.send_P(200, "text/html; charset=utf-8", PAGINA_HTML);
}

void arrancarRed() {
  // La clave no vive en el código: viene de secrets.h. Exigimos 12+ caracteres.
  if (strlen(AP_PASS) < 12) {
    Serial.println("ERROR: AP_PASS muy corta (mínimo 12). Edita secrets.h");
    while (true) delay(1000);
  }
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS, 6, 0, 4);  // canal 6, visible, hasta 4 clientes
  // (4, no 1: el celular reconecta sin que un "slot" viejo lo bloquee)
  Serial.print("Red WiFi \""); Serial.print(AP_SSID);
  Serial.print("\" lista. En el celular abre:  http://");
  Serial.println(WiFi.softAPIP());         // normalmente 192.168.4.1

  server.on("/", manejarRaiz);
  server.on("/datos", manejarDatos);
  server.onNotFound([]() { server.send(404, "text/plain", "no existe"); });
  server.begin();
  Serial.println("Servidor listo.");
}
'''

# --- Firmware MPU-6050 -------------------------------------------------------
TPL_MPU = r'''/*
 * push_to_esp32_mpu6050.ino — Firmware ETAPA 1 con MPU-6050 (celular por WiFi).
 *
 * Qué hace:
 *   - Lee el acelerómetro del MPU-6050 por I2C y calcula la ALTURA del tubo.
 *   - Crea su propia red WiFi WPA2 (sin internet) y sirve la página al celular.
 *   - El MPU-6050 NO tiene brújula: el azimut llega después con el encoder,
 *     así que /datos manda az_ok:false y la página muestra "espera encoder".
 *
 * Seguridad: la red SOLO sirve datos (lectura), un cliente, clave en secrets.h.
 * Librerías: ninguna extra (se lee el MPU-6050 por registros con Wire).
 *
 * NOTA: PAGINA_HTML se genera desde web/index.html con build_firmware.py.
 */
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include "secrets.h"   // define AP_SSID y AP_PASS (NO se sube a git)

static const uint8_t MPU_ADDR = 0x68;    // si "no responde", prueba 0x69 (pin AD0 alto)
// Eje del acelerómetro paralelo al tubo (X por defecto, apuntando al objetivo).
// Si al levantar el tubo la altura BAJA, cambia INVERTIR_ALT a true.
static const bool INVERTIR_ALT = false;
// Suavizado ADAPTATIVO: ALFA_SUAVIZADO es el suavizado con el tubo QUIETO
// (más bajo = más quieto). Al mover mucho, el filtro responde rápido solo.
static const float ALFA_SUAVIZADO = 0.05f;
static const float UMBRAL_MOVIMIENTO = 1.5f;  // grados: arriba de esto = responde rápido
static const uint32_t PERIODO_MS = 100;  // 10 lecturas por segundo

WebServer server(80);
static float g_alt = 0.0f;
static bool  g_ok = false;

static const char PAGINA_HTML[] PROGMEM = R"PAGINA(
__HTML__
)PAGINA";

// Lee los 3 ejes del acelerómetro (cuentas crudas). El ángulo usa razones,
// así que la escala se cancela y no hace falta convertir a g.
bool mpuLeerAccel(float &ax, float &ay, float &az) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);                        // ACCEL_XOUT_H
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU_ADDR, 6) != 6) return false;
  int16_t x = (Wire.read() << 8) | Wire.read();
  int16_t y = (Wire.read() << 8) | Wire.read();
  int16_t z = (Wire.read() << 8) | Wire.read();
  ax = x; ay = y; az = z;
  return true;
}

void leerSensor() {
  float ax, ay, az;
  if (!mpuLeerAccel(ax, ay, az)) { g_ok = false; return; }
  // Altura a partir de la gravedad: ángulo del eje del tubo respecto al plano.
  float alt = degrees(atan2(ax, sqrt(ay * ay + az * az)));
  if (INVERTIR_ALT) alt = -alt;
  // Filtro adaptativo: quieto = suave y estable; al mover el tubo = rápido.
  static bool primera = true;
  if (primera) { g_alt = alt; primera = false; }
  else {
    float dif = fabs(alt - g_alt);
    float alfa = (dif > UMBRAL_MOVIMIENTO) ? 0.5f : ALFA_SUAVIZADO;
    g_alt = alfa * alt + (1.0f - alfa) * g_alt;
  }
  g_ok = true;
}

void manejarDatos() {
  char buf[80];
  int n = snprintf(buf, sizeof(buf),
      "{\"alt\":%.2f,\"az_ok\":false,\"ok\":%s,\"modo\":1}",
      g_alt, g_ok ? "true" : "false");
  server.sendHeader("Cache-Control", "no-store");
  if (n > 0 && n < (int)sizeof(buf))
    server.send(200, "application/json", buf);
  else
    server.send(500, "application/json", "{\"error\":\"buffer\"}");
}
__COMUN__
void setup() {
  Serial.begin(115200);
  delay(200);

  Wire.begin(21, 22);                      // SDA 21, SCL 22
  // Despertar el MPU-6050 (arranca en modo reposo): PWR_MGMT_1 = 0.
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B); Wire.write(0x00);
  if (Wire.endTransmission() != 0)
    Serial.println("ADVERTENCIA: el MPU-6050 no respondió en 0x68. "
                   "Prueba MPU_ADDR = 0x69 o revisa el cableado I2C.");

  arrancarRed();
}

void loop() {
  static uint32_t ultimo = 0;
  server.handleClient();
  if (millis() - ultimo >= PERIODO_MS) {
    ultimo = millis();
    leerSensor();
  }
}
'''

# --- Firmware BNO055 (alternativo: altura + azimut por brújula) ---------------
TPL_BNO = r'''/*
 * push_to_esp32.ino — Firmware ETAPA 1 con BNO055 (celular por WiFi).
 *
 * Alternativa al firmware del MPU-6050: el BNO055 sí trae brújula, así que
 * muestra ALTURA (por gravedad) y AZIMUT (magnético) desde el inicio, sin
 * encoder. El azimut en este modo es tosco (1-3°); la precisión fina llega
 * después con el encoder.
 *
 * Seguridad: la red SOLO sirve datos (lectura), un cliente, clave en secrets.h.
 * Librerías: Adafruit BNO055  +  Adafruit Unified Sensor.
 *
 * NOTA: PAGINA_HTML se genera desde web/index.html con build_firmware.py.
 */
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BNO055.h>
#include "secrets.h"   // define AP_SSID y AP_PASS (NO se sube a git)

static const bool INVERTIR_IMU_ALT = false;
static const uint32_t PERIODO_MS = 100;

Adafruit_BNO055 bno(55, 0x28, &Wire);
WebServer server(80);
static float g_az = 0.0f, g_alt = 0.0f;
static int   g_cm = -1;

static const char PAGINA_HTML[] PROGMEM = R"PAGINA(
__HTML__
)PAGINA";

void leerSensor() {
  imu::Vector<3> g = bno.getVector(Adafruit_BNO055::VECTOR_GRAVITY);
  float alt = degrees(atan2(g.x(), sqrt(g.y() * g.y() + g.z() * g.z())));
  if (INVERTIR_IMU_ALT) alt = -alt;

  sensors_event_t e;
  bno.getEvent(&e, Adafruit_BNO055::VECTOR_EULER);
  float az = e.orientation.x;

  uint8_t sys, gyr, acc, mag;
  bno.getCalibration(&sys, &gyr, &acc, &mag);
  g_az = az; g_alt = alt; g_cm = mag;
}

void manejarDatos() {
  char buf[96];
  int n = snprintf(buf, sizeof(buf),
      "{\"az\":%.2f,\"alt\":%.2f,\"cm\":%d,\"modo\":2}", g_az, g_alt, g_cm);
  server.sendHeader("Cache-Control", "no-store");
  if (n > 0 && n < (int)sizeof(buf))
    server.send(200, "application/json", buf);
  else
    server.send(500, "application/json", "{\"error\":\"buffer\"}");
}
__COMUN__
void setup() {
  Serial.begin(115200);
  delay(200);

  Wire.begin(21, 22);
  if (!bno.begin()) {
    Serial.println("ERROR: BNO055 no encontrado (revisa el cableado I2C).");
    while (true) delay(1000);
  }
  bno.setExtCrystalUse(true);

  arrancarRed();
}

void loop() {
  static uint32_t ultimo = 0;
  server.handleClient();
  if (millis() - ultimo >= PERIODO_MS) {
    ultimo = millis();
    leerSensor();
  }
}
'''

SALIDAS = {
    "push_to_esp32_mpu6050": TPL_MPU,
    "push_to_esp32": TPL_BNO,
}


def main():
    html = HTML.read_text(encoding="utf-8")
    if DELIM in html:
        print("ERROR: el HTML contiene el delimitador del raw string.", file=sys.stderr)
        return 1
    html = html.rstrip("\n")
    for carpeta, tpl in SALIDAS.items():
        ino = tpl.replace("__COMUN__", COMUN_WIFI).replace("__HTML__", html)
        destino = RAIZ / "firmware" / carpeta / (carpeta + ".ino")
        destino.parent.mkdir(parents=True, exist_ok=True)
        destino.write_text(ino, encoding="utf-8")
        print(f"Generado firmware/{carpeta}/{carpeta}.ino  ({len(ino)} bytes)")
    print(f"Página incrustada: {len(html)} bytes.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
