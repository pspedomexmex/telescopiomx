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
// ---------------------------------------------------------------------------
// Servidor HTTP propio, NO bloqueante (reemplaza a WebServer.h).
// Por qué: WebServer atiende UNA conexión a la vez y espera hasta 5 s fijos
// (HTTP_MAX_DATA_WAIT, no configurable) a que cada una mande su petición.
// Chrome abre conexiones "de reserva" que no piden nada, así que el ESP32 se
// quedaba esperándolas y /datos dejaba de responder ~5 s ("SIN CONEXIÓN").
// Aquí se atienden varias conexiones en paralelo y las ociosas se cierran
// en ESPERA_PETICION_MS. Solo GET de lectura: no hay nada que escribir.
// ---------------------------------------------------------------------------
// (Tipos y globales del servidor: van ARRIBA, en TIPOS_SERVIDOR, porque el
// preprocesador de Arduino inserta prototipos antes de la primera función.)

static void liberar(Cliente &k) {
  while (k.c.available() > 0) k.c.read();   // vacía lo no leído (evita RST)
  k.c.stop();
  k.activo = false;
}

// Manda cabecera + cuerpo en trozos; si el cliente se cae, sale sin trabarse.
static void responder(WiFiClient &c, int codigo, const char *texto, const char *tipo,
                      const char *cuerpo, size_t largo) {
  char cab[220];
  int n = snprintf(cab, sizeof(cab),
      "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
      "Cache-Control: no-store, must-revalidate\r\nConnection: close\r\n\r\n",
      codigo, texto, tipo, (unsigned)largo);
  if (n <= 0 || n >= (int)sizeof(cab)) return;
  if (c.write((const uint8_t *)cab, n) != (size_t)n) return;
  size_t enviado = 0;
  while (enviado < largo) {
    size_t trozo = largo - enviado;
    if (trozo > 1024) trozo = 1024;
    size_t w = c.write((const uint8_t *)cuerpo + enviado, trozo);
    if (w == 0) return;                     // cliente perdido
    enviado += w;
  }
}

static void procesar(Cliente &k) {
  k.linea[k.nl] = 0;
  const char *ruta = nullptr;
  if (strncmp(k.linea, "GET ", 4) == 0) ruta = k.linea + 4;
  if (!ruta) { responder(k.c, 405, "Method Not Allowed", "text/plain", "solo GET", 8); return; }
  char r[48]; uint8_t i = 0;                // ruta sin "?query"
  while (ruta[i] && ruta[i] != ' ' && ruta[i] != '?' && i < sizeof(r) - 1) { r[i] = ruta[i]; i++; }
  r[i] = 0;
  if (strcmp(r, "/") == 0 || strcmp(r, "/index.html") == 0) {
    responder(k.c, 200, "OK", "text/html; charset=utf-8", PAGINA_HTML, g_largoPagina);
  } else if (strcmp(r, "/datos") == 0) {
    char buf[192];
    size_t n = armarDatos(buf, sizeof(buf));
    if (n) responder(k.c, 200, "OK", "application/json", buf, n);
    else   responder(k.c, 500, "Error", "application/json", "{\"error\":\"buffer\"}", 18);
  } else if (strcmp(r, "/favicon.ico") == 0) {
    responder(k.c, 204, "No Content", "text/plain", "", 0);
  } else {
    responder(k.c, 404, "Not Found", "text/plain", "no existe", 9);
  }
}

void atenderClientes() {
  // 1) Aceptar conexiones nuevas (si no hay lugar, se saca a la más vieja).
  WiFiClient nuevo = server.accept();
  if (nuevo) {
    int libre = -1, vieja = 0;
    for (int i = 0; i < MAX_CLIENTES; i++) {
      if (!g_cli[i].activo) { libre = i; break; }
      if ((int32_t)(g_cli[i].t0 - g_cli[vieja].t0) < 0) vieja = i;
    }
    if (libre < 0) { liberar(g_cli[vieja]); libre = vieja; }
    Cliente &k = g_cli[libre];
    k.c = nuevo; k.c.setNoDelay(true);
    k.activo = true; k.t0 = millis();
    k.nl = 0; k.lineaLista = false; k.ventana = 0;
  }
  // 2) Avanzar cada conexión sin bloquear.
  uint32_t ahora = millis();
  for (int i = 0; i < MAX_CLIENTES; i++) {
    Cliente &k = g_cli[i];
    if (!k.activo) continue;
    bool completa = false;
    int disp;
    while (!completa && (disp = k.c.available()) > 0) {
      int b = k.c.read();
      if (b < 0) break;
      if (!k.lineaLista) {
        if (b == '\n') k.lineaLista = true;
        else if (b != '\r' && k.nl < sizeof(k.linea) - 1) k.linea[k.nl++] = (char)b;
      }
      k.ventana = (k.ventana << 8) | (uint8_t)b;
      if (k.ventana == 0x0D0A0D0AUL) completa = true;   // "\r\n\r\n"
    }
    if (completa) { procesar(k); liberar(k); continue; }
    if (!k.c.connected() || ahora - k.t0 > ESPERA_PETICION_MS) liberar(k);
  }
}

void arrancarRed() {
  // La clave no vive en el código: viene de secrets.h. Exigimos 12+ caracteres.
  if (strlen(AP_PASS) < 12) {
    Serial.println("ERROR: AP_PASS muy corta (mínimo 12). Edita secrets.h");
    while (true) delay(1000);
  }
  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);                    // sin ahorro de energía: respuesta pareja
  WiFi.softAP(AP_SSID, AP_PASS, 6, 0, 4);  // canal 6, visible, hasta 4 clientes
  // (4, no 1: el celular reconecta sin que un "slot" viejo lo bloquee)
  Serial.print("Red WiFi \""); Serial.print(AP_SSID);
  Serial.print("\" lista. En el celular abre:  http://");
  Serial.println(WiFi.softAPIP());         // normalmente 192.168.4.1

  g_largoPagina = strlen(PAGINA_HTML);
  server.begin();
  server.setNoDelay(true);
  Serial.println("Servidor listo.");
}
'''

# --- Tipos del servidor: se insertan justo después de los #include, ANTES de
# cualquier función (Arduino pone ahí los prototipos automáticos y deben
# conocer el tipo Cliente).
TIPOS_SERVIDOR = r'''
// ---- Servidor HTTP propio: tipos y globales (el código está más abajo) ----
static const uint8_t  MAX_CLIENTES = 6;
static const uint32_t ESPERA_PETICION_MS = 700;   // cierra conexiones que no piden nada

WiFiServer server(80);
static size_t g_largoPagina = 0;

struct Cliente {
  WiFiClient c;
  bool activo = false;
  uint32_t t0 = 0;
  char linea[100];          // primera línea: "GET /datos HTTP/1.1"
  uint8_t nl = 0;
  bool lineaLista = false;
  uint32_t ventana = 0;     // últimos 4 bytes, para detectar fin de cabeceras
};
static Cliente g_cli[MAX_CLIENTES];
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
 * Seguridad: la red SOLO sirve datos (lectura, solo GET), clave en secrets.h.
 * Librerías: ninguna extra (se lee el MPU-6050 por registros con Wire).
 *
 * NOTA: pagina.h (PAGINA_HTML) se genera desde web/index.html con build_firmware.py.
 */
#include <WiFi.h>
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

static const int PIN_SDA = 21, PIN_SCL = 22;
static float g_alt = 0.0f;
static bool  g_ok = false;
// Diagnóstico del sensor (va en /datos para verlo desde el celular)
static uint8_t  g_addr = MPU_ADDR;     // dirección donde sí contestó
static bool     g_hayLectura = false;
static uint32_t g_ultimoOk = 0;        // millis() de la última lectura buena
static uint32_t g_errores = 0;         // lecturas fallidas desde que arrancó
static uint32_t g_recuperaciones = 0;  // veces que se reinició el bus I2C
static uint8_t  g_ultimoErr = 0;       // código I2C: 2 no responde, 3 NACK, 5 timeout, 6 corto, 7 ceros
static uint8_t  g_fallosSeguidos = 0;

// La página vive en pagina.h (generada desde web/index.html). NO va dentro del
// .ino: Arduino IDE busca "funciones" en los .ino para declararlas y confundía
// el JavaScript de la página con C++, metiendo líneas basura en medio del JS.
#include "pagina.h"
__TIPOS__

// Lee los 3 ejes del acelerómetro (cuentas crudas). El ángulo usa razones,
// así que la escala se cancela y no hace falta convertir a g.
bool mpuLeerAccel(float &ax, float &ay, float &az) {
  Wire.beginTransmission(g_addr);
  Wire.write(0x3B);                        // ACCEL_XOUT_H
  uint8_t r = Wire.endTransmission(false);
  if (r != 0) { g_ultimoErr = r; return false; }
  if (Wire.requestFrom((int)g_addr, 6) != 6) { g_ultimoErr = 6; return false; }
  int16_t x = (Wire.read() << 8) | Wire.read();
  int16_t y = (Wire.read() << 8) | Wire.read();
  int16_t z = (Wire.read() << 8) | Wire.read();
  // Todo en cero = sensor reiniciado/dormido (la gravedad nunca da 0,0,0).
  if (x == 0 && y == 0 && z == 0) { g_ultimoErr = 7; return false; }
  ax = x; ay = y; az = z;
  return true;
}

// Libera el bus I2C si el sensor quedó "atorado" sosteniendo SDA en bajo (pasa
// si el ESP32 se reinicia a media lectura, p. ej. al grabarlo: el MPU-6050 no
// se reinicia con él). Remedio estándar: hasta 9 pulsos de SCL y un STOP.
void liberarBusI2C() {
  Wire.end();
  pinMode(PIN_SDA, INPUT_PULLUP);
  pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_SCL, HIGH);
  for (int i = 0; i < 9 && digitalRead(PIN_SDA) == LOW; i++) {
    digitalWrite(PIN_SCL, LOW);  delayMicroseconds(5);
    digitalWrite(PIN_SCL, HIGH); delayMicroseconds(5);
  }
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN);     // STOP: SDA sube con SCL arriba
  digitalWrite(PIN_SDA, LOW);  delayMicroseconds(5);
  digitalWrite(PIN_SCL, HIGH); delayMicroseconds(5);
  digitalWrite(PIN_SDA, HIGH); delayMicroseconds(5);
  pinMode(PIN_SDA, INPUT);
  pinMode(PIN_SCL, INPUT);
}

// Arranca el bus y despierta al MPU-6050 (arranca dormido: PWR_MGMT_1 = 0).
// Prueba 0x68 y 0x69 (pin AD0) y se queda con la que conteste.
bool iniciarMPU() {
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(100000);                   // 100 kHz: más tolerante con cables largos
  Wire.setTimeOut(50);                     // nunca se cuelga esperando al sensor
  for (int i = 0; i < 2; i++) {
    uint8_t a = (i == 0) ? MPU_ADDR : (uint8_t)(MPU_ADDR ^ 1);
    Wire.beginTransmission(a);
    Wire.write(0x6B); Wire.write(0x00);
    uint8_t r = Wire.endTransmission();
    if (r == 0) { g_addr = a; return true; }
    g_ultimoErr = r;
  }
  return false;
}

void leerSensor() {
  float ax, ay, az;
  bool bien = mpuLeerAccel(ax, ay, az);
  if (!bien) bien = mpuLeerAccel(ax, ay, az);   // un reintento inmediato
  if (!bien) {
    g_errores++;
    if (++g_fallosSeguidos >= 5) {             // ~0.5 s sin leer: recuperar el bus
      liberarBusI2C();
      iniciarMPU();
      g_recuperaciones++;
      g_fallosSeguidos = 0;
    }
    // Un fallo suelto no tumba el dato: "ok" mientras la última lectura buena
    // tenga menos de medio segundo (la altura mostrada sigue siendo real).
    g_ok = g_hayLectura && (millis() - g_ultimoOk < 500);
    return;
  }
  g_fallosSeguidos = 0;
  g_ultimoOk = millis();
  g_hayLectura = true;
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

// Arma el JSON de /datos. Devuelve su largo, o 0 si no cupo.
size_t armarDatos(char *buf, size_t tam) {
  int n = snprintf(buf, tam,
      "{\"alt\":%.2f,\"az_ok\":false,\"ok\":%s,\"modo\":1,"
      "\"i2c\":%u,\"err\":%lu,\"rec\":%lu}",
      g_alt, g_ok ? "true" : "false", (unsigned)g_ultimoErr,
      (unsigned long)g_errores, (unsigned long)g_recuperaciones);
  return (n > 0 && n < (int)tam) ? (size_t)n : 0;
}
__COMUN__
void setup() {
  Serial.begin(115200);
  delay(200);

  liberarBusI2C();                         // por si quedó atorado del arranque anterior
  if (iniciarMPU()) {
    Serial.printf("MPU-6050 encontrado en 0x%02X\n", g_addr);
  } else {
    Serial.printf("ADVERTENCIA: el MPU-6050 no respondió ni en 0x68 ni en 0x69 "
                  "(código I2C %u). Revisa cableado: SDA=21, SCL=22, 3V3, GND.\n",
                  (unsigned)g_ultimoErr);
  }

  arrancarRed();
}

void loop() {
  static uint32_t ultimo = 0;
  atenderClientes();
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
 * Seguridad: la red SOLO sirve datos (lectura, solo GET), clave en secrets.h.
 * Librerías: Adafruit BNO055  +  Adafruit Unified Sensor.
 *
 * NOTA: pagina.h (PAGINA_HTML) se genera desde web/index.html con build_firmware.py.
 */
#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BNO055.h>
#include "secrets.h"   // define AP_SSID y AP_PASS (NO se sube a git)

static const bool INVERTIR_IMU_ALT = false;
static const uint32_t PERIODO_MS = 100;

Adafruit_BNO055 bno(55, 0x28, &Wire);
static float g_az = 0.0f, g_alt = 0.0f;
static int   g_cm = -1;

// La página vive en pagina.h (generada desde web/index.html). NO va dentro del
// .ino: Arduino IDE busca "funciones" en los .ino para declararlas y confundía
// el JavaScript de la página con C++, metiendo líneas basura en medio del JS.
#include "pagina.h"
__TIPOS__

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

// Arma el JSON de /datos. Devuelve su largo, o 0 si no cupo.
size_t armarDatos(char *buf, size_t tam) {
  int n = snprintf(buf, tam,
      "{\"az\":%.2f,\"alt\":%.2f,\"cm\":%d,\"modo\":2}", g_az, g_alt, g_cm);
  return (n > 0 && n < (int)tam) ? (size_t)n : 0;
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
  atenderClientes();
  if (millis() - ultimo >= PERIODO_MS) {
    ultimo = millis();
    leerSensor();
  }
}
'''

PAGINA_H = '''// pagina.h — GENERADO por firmware/build_firmware.py desde web/index.html.
// NO lo edites a mano. Va en un .h (no en el .ino) para que el preprocesador de
// Arduino no confunda el JavaScript con funciones de C++.
#pragma once
#include <pgmspace.h>
static const char PAGINA_HTML[] PROGMEM = R"PAGINA(
__HTML__
)PAGINA";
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
        ino = tpl.replace("__COMUN__", COMUN_WIFI).replace("__TIPOS__", TIPOS_SERVIDOR)
        assert "__HTML__" not in ino and "function " not in ino, "la página NO debe ir en el .ino"
        dir_ = RAIZ / "firmware" / carpeta
        dir_.mkdir(parents=True, exist_ok=True)
        (dir_ / (carpeta + ".ino")).write_text(ino, encoding="utf-8", newline="\n")
        (dir_ / "pagina.h").write_text(PAGINA_H.replace("__HTML__", html),
                                       encoding="utf-8", newline="\n")
        print(f"Generado firmware/{carpeta}/{carpeta}.ino + pagina.h")
    print(f"Página incrustada: {len(html)} bytes.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
