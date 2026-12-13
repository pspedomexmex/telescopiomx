#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
build_firmware.py — Genera push_to_esp32.ino incrustando web/index.html.

Así la página que sirve el ESP32 es EXACTAMENTE la que pruebas en el navegador.
Si editas web/index.html, vuelve a correr:  python firmware/build_firmware.py
"""
import pathlib
import sys

RAIZ = pathlib.Path(__file__).resolve().parent.parent
HTML = RAIZ / "web" / "index.html"
INO = RAIZ / "firmware" / "push_to_esp32" / "push_to_esp32.ino"

DELIM = ")PAGINA\""   # cierre del raw string literal de C++

PLANTILLA = r'''/*
 * push_to_esp32.ino — Firmware ETAPA 1 (celular por WiFi, sin laptop).
 *
 * Qué hace:
 *   - Lee el BNO055: altura por gravedad y azimut por brújula (modo 2).
 *   - Crea su propia red WiFi WPA2 (no necesita internet).
 *   - Sirve una página web al celular con la altura/azimut en vivo, y un
 *     endpoint /datos (JSON) que la página consulta 5 veces por segundo.
 *
 * Seguridad:
 *   - La red SOLO sirve datos: no acepta comandos por WiFi (solo lectura).
 *   - WPA2, un cliente a la vez, clave de 12+ caracteres en secrets.h (fuera de git).
 *
 * Librerías (Gestor de Tarjetas: "ESP32 Dev Module"):
 *   - Adafruit BNO055  +  Adafruit Unified Sensor
 *
 * NOTA: PAGINA_HTML se genera desde web/index.html con build_firmware.py.
 *       No la edites a mano aquí; edita el HTML y vuelve a generar.
 */
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BNO055.h>
#include "secrets.h"   // define AP_SSID y AP_PASS (NO se sube a git)

// Orientación del BNO055: su eje X paralelo al tubo, apuntando al objetivo.
// Si al levantar el tubo la altura BAJA, cambia esto a true.
static const bool INVERTIR_IMU_ALT = false;
static const uint32_t PERIODO_MS = 100;   // 10 lecturas de sensor por segundo

Adafruit_BNO055 bno(55, 0x28, &Wire);
WebServer server(80);

// Última lectura (la sirve /datos).
static float g_az = 0.0f, g_alt = 0.0f;
static int   g_cm = -1;

static const char PAGINA_HTML[] PROGMEM = R"PAGINA(
__HTML__
)PAGINA";

void leerSensor() {
  // Altura a partir de la gravedad: no tiene deriva y no necesita "cero".
  imu::Vector<3> g = bno.getVector(Adafruit_BNO055::VECTOR_GRAVITY);
  float alt = degrees(atan2(g.x(), sqrt(g.y() * g.y() + g.z() * g.z())));
  if (INVERTIR_IMU_ALT) alt = -alt;

  // Azimut magnético (0-360). La calibración de la brújula se hace moviendo
  // el tubo en forma de ocho hasta que "cm" llegue a 3.
  sensors_event_t e;
  bno.getEvent(&e, Adafruit_BNO055::VECTOR_EULER);
  float az = e.orientation.x;

  uint8_t sys, gyr, acc, mag;
  bno.getCalibration(&sys, &gyr, &acc, &mag);

  g_az = az; g_alt = alt; g_cm = mag;
}

void manejarRaiz() {
  server.send_P(200, "text/html; charset=utf-8", PAGINA_HTML);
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

void setup() {
  Serial.begin(115200);
  delay(200);

  Wire.begin(21, 22);                      // SDA 21, SCL 22
  if (!bno.begin()) {
    Serial.println("ERROR: BNO055 no encontrado (revisa el cableado I2C).");
    while (true) delay(1000);
  }
  bno.setExtCrystalUse(true);

  // La clave no vive en el código: viene de secrets.h. Exigimos 12+ caracteres.
  if (strlen(AP_PASS) < 12) {
    Serial.println("ERROR: AP_PASS muy corta (mínimo 12). Edita secrets.h");
    while (true) delay(1000);
  }

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS, 6, 0, 1);  // canal 6, visible, 1 cliente máximo
  Serial.print("Red WiFi \""); Serial.print(AP_SSID);
  Serial.print("\" lista. En el celular abre:  http://");
  Serial.println(WiFi.softAPIP());         // normalmente 192.168.4.1

  server.on("/", manejarRaiz);
  server.on("/datos", manejarDatos);
  server.onNotFound([]() { server.send(404, "text/plain", "no existe"); });
  server.begin();
  Serial.println("Servidor listo.");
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


def main():
    html = HTML.read_text(encoding="utf-8")
    if DELIM in html:
        print("ERROR: el HTML contiene el delimitador del raw string; "
              "cambia el delimitador PAGINA.", file=sys.stderr)
        return 1
    ino = PLANTILLA.replace("__HTML__", html.rstrip("\n"))
    INO.parent.mkdir(parents=True, exist_ok=True)
    INO.write_text(ino, encoding="utf-8")
    print(f"Generado {INO.relative_to(RAIZ)}  ({len(ino)} bytes, "
          f"página {len(html)} bytes).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
