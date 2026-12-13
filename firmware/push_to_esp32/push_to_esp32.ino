/*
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
<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no">
<title>Telescopio push-to</title>
<!--
  Etapa 1: muestra la ALTURA y el AZIMUT en vivo que reporta el ESP32.
  - En el telescopio: la página se sirve desde el ESP32 y lee /datos por WiFi.
  - Abierta sola (sin ESP32): cae a MODO SIMULACIÓN para que veas la interfaz.
  Tema rojo sobre negro: conserva la visión nocturna en el campo.
  Sin librerías externas: funciona 100% offline, servida desde el ESP32.
-->
<style>
  :root { --rojo:#ff3b30; --rojo-tenue:#a11; --fondo:#000; }
  * { box-sizing:border-box; -webkit-tap-highlight-color:transparent; }
  html,body { margin:0; height:100%; background:var(--fondo); color:var(--rojo);
    font-family:-apple-system,Segoe UI,Roboto,system-ui,sans-serif;
    -webkit-user-select:none; user-select:none; }
  body { display:flex; flex-direction:column; min-height:100%; padding:16px 18px 24px; }
  header { display:flex; justify-content:space-between; align-items:baseline; gap:10px;
    border-bottom:1px solid var(--rojo-tenue); padding-bottom:10px; }
  h1 { font-size:13px; font-weight:600; letter-spacing:.06em; margin:0; white-space:nowrap;
    text-transform:uppercase; }
  #estado { font-size:12px; opacity:.8; text-align:right; white-space:nowrap; }
  #estado.sim { color:#ffb000; }
  main { flex:1; display:flex; flex-direction:column; justify-content:center; gap:22px; }
  .lectura { text-align:center; }
  .etiqueta { font-size:13px; letter-spacing:.22em; opacity:.7; text-transform:uppercase; }
  .valor { font-size:clamp(56px,22vw,120px); font-weight:300; line-height:1;
    font-variant-numeric:tabular-nums; margin-top:4px; }
  .valor small { font-size:.4em; opacity:.7; }
  .cardinal { font-size:20px; letter-spacing:.2em; opacity:.85; margin-top:2px; }
  .dial { display:flex; justify-content:center; margin-top:6px; }
  svg { display:block; }
  .aguja { transform-origin:100px 100px; transition:transform .15s linear; }
  footer { border-top:1px solid var(--rojo-tenue); padding-top:10px; font-size:12px;
    display:flex; justify-content:space-between; opacity:.85; }
  .pill { border:1px solid var(--rojo-tenue); border-radius:999px; padding:3px 10px; font-size:11px; }
  .ok { color:#39d353; border-color:#1a5; }
  .warn { color:#ffb000; border-color:#a70; }
</style>
</head>
<body>
  <header>
    <h1>Telescopio&nbsp;push-to</h1>
    <span id="estado">conectando…</span>
  </header>

  <main>
    <div class="dial">
      <svg width="200" height="200" viewBox="0 0 200 200" aria-hidden="true">
        <circle cx="100" cy="100" r="92" fill="none" stroke="#511" stroke-width="2"/>
        <!-- marcas cardinales -->
        <text x="100" y="22" fill="#a11" font-size="13" text-anchor="middle">N</text>
        <text x="182" y="105" fill="#a11" font-size="13" text-anchor="middle">E</text>
        <text x="100" y="192" fill="#a11" font-size="13" text-anchor="middle">S</text>
        <text x="18" y="105" fill="#a11" font-size="13" text-anchor="middle">O</text>
        <g id="aguja" class="aguja">
          <polygon points="100,18 108,100 100,92 92,100" fill="#ff3b30"/>
          <polygon points="100,182 108,100 100,108 92,100" fill="#511"/>
        </g>
        <circle cx="100" cy="100" r="5" fill="#ff3b30"/>
      </svg>
    </div>

    <div class="lectura">
      <div class="etiqueta">Azimut</div>
      <div class="valor"><span id="az">—</span><small>°</small></div>
      <div class="cardinal" id="card">—</div>
    </div>

    <div class="lectura">
      <div class="etiqueta">Altura</div>
      <div class="valor"><span id="alt">—</span><small>°</small></div>
    </div>
  </main>

  <footer>
    <span>Brújula: <span id="cal" class="pill warn">—</span></span>
    <span id="hz">— Hz</span>
  </footer>

<script>
"use strict";
// --------- utilidades ---------
const $ = id => document.getElementById(id);
const CARD = ["N","NNE","NE","ENE","E","ESE","SE","SSE","S","SSO","SO","OSO","O","ONO","NO","NNO"];
function cardinal(az){ return CARD[Math.round(((az%360)+360)%360 / 22.5) % 16]; }

// --------- simulación (cuando se abre la página sin ESP32) ---------
let simAz = 47, simAlt = 29, t0 = Date.now();
function datosSimulados(){
  const t = (Date.now()-t0)/1000;
  return { az:((simAz + 18*Math.sin(t/6))%360+360)%360,
           alt: Math.max(0, simAlt + 10*Math.sin(t/9)),
           cm: 3, modo:2 };
}

// --------- pintar en pantalla ---------
function pintar(d){
  $("az").textContent  = d.az.toFixed(1);
  $("alt").textContent = d.alt.toFixed(1);
  $("card").textContent = cardinal(d.az);
  $("aguja").setAttribute("transform", `rotate(${d.az} 100 100)`);
  const cal = $("cal");
  if (d.cm >= 3){ cal.textContent="lista"; cal.className="pill ok"; }
  else { cal.textContent="calibrando "+d.cm+"/3"; cal.className="pill warn"; }
}

// --------- bucle: intenta leer el ESP32; si falla, simula ---------
let fallos = 0, modoSim = false, marcas = 0, ultimoHz = Date.now();
async function tick(){
  let d = null;
  if (!modoSim){
    try {
      const r = await fetch("/datos", {cache:"no-store"});
      if (!r.ok) throw 0;
      d = await r.json();
      fallos = 0;
      $("estado").textContent = "conectado";
      $("estado").className = "";
    } catch(e){
      if (++fallos >= 3){ modoSim = true; }   // sin ESP32: pasa a simulación
    }
  }
  if (modoSim){
    d = datosSimulados();
    $("estado").textContent = "SIMULACIÓN";
    $("estado").className = "sim";
  }
  if (d) pintar(d);

  // contador de refrescos por segundo
  marcas++;
  if (Date.now()-ultimoHz >= 1000){
    $("hz").textContent = marcas + " Hz";
    marcas = 0; ultimoHz = Date.now();
  }
}
setInterval(tick, 200);   // 5 refrescos por segundo
tick();
</script>
</body>
</html>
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
