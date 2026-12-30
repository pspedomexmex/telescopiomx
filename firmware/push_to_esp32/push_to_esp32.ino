/*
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
