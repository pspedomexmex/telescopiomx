/*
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
<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no">
<title>Telescopio push-to</title>
<!--
  Etapa 1: muestra la ALTURA (y el AZIMUT, si el sensor lo da) en vivo.
  - En el telescopio: la página se sirve desde el ESP32 y lee /datos por WiFi.
  - Si pierde el sensor: NO inventa datos; congela el último valor real, marca
    "SIN CONEXIÓN" y se recupera solo al reconectar a "telescopio".
  - Mantiene la pantalla encendida con un video mudo invisible (funciona en http).
  La página se adapta al sensor:
    * MPU-6050 (az_ok:false)  -> solo altura; el azimut dice "espera encoder".
    * BNO055   (manda azimut) -> muestra azimut, brújula y dial.
  Tema rojo sobre negro: conserva la visión nocturna. Sin librerías externas.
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
  .cardinal { font-size:18px; letter-spacing:.12em; opacity:.85; margin-top:2px; }
  .dial { display:flex; justify-content:center; margin-top:6px; transition:opacity .3s; }
  .dial.apagado { opacity:.18; }
  .oculto { display:none; }
  #card.espera { font-size:26px; letter-spacing:.06em; opacity:.8; margin-top:10px; }
  svg { display:block; }
  .aguja { transform-origin:100px 100px; transition:transform .15s linear; }
  footer { border-top:1px solid var(--rojo-tenue); padding-top:10px; font-size:12px;
    display:flex; justify-content:space-between; align-items:center; opacity:.9; }
  .pill { border:1px solid var(--rojo-tenue); border-radius:999px; padding:3px 10px; font-size:11px; }
  .ok { color:#39d353; border-color:#1a5; }
  .warn { color:#ffb000; border-color:#a70; }
  .btncero { display:block; margin:18px auto 0; background:transparent; color:var(--rojo);
    border:1.5px solid var(--rojo-tenue); border-radius:999px; padding:11px 26px;
    font-size:15px; letter-spacing:.03em; -webkit-appearance:none; }
  .btncero:active { background:#260606; }
  .cerostat { text-align:center; font-size:12.5px; color:#ffb000; margin-top:8px; min-height:17px; }
  .cerostat a { color:#ffb000; text-decoration:underline; margin-left:6px; }
  body.perdida .lectura { opacity:.32; transition:opacity .25s; }
  #nosleep { position:fixed; left:-10px; top:-10px; width:1px; height:1px; opacity:0; pointer-events:none; }
</style>
</head>
<body>
  <header>
    <h1>Telescopio&nbsp;push-to</h1>
    <span id="estado">conectando…</span>
  </header>

  <main>
    <div class="dial" id="dial">
      <svg width="200" height="200" viewBox="0 0 200 200" aria-hidden="true">
        <circle cx="100" cy="100" r="92" fill="none" stroke="#511" stroke-width="2"/>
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
      <div class="valor" id="azValor"><span id="az">—</span><small>°</small></div>
      <div class="cardinal" id="card">—</div>
    </div>

    <div class="lectura">
      <div class="etiqueta">Altura</div>
      <div class="valor"><span id="alt">—</span><small>°</small></div>
      <button id="btnCero" class="btncero">Poner la altura a cero</button>
      <div class="cerostat" id="cerostat"></div>
    </div>
  </main>

  <footer>
    <span id="infoIzq">—</span>
    <span id="hz">— Hz</span>
  </footer>

  <!-- Video diminuto, mudo e invisible: mantiene la pantalla despierta en http. -->
  <video id="nosleep" muted playsinline loop preload="auto" tabindex="-1" aria-hidden="true">
    <source type="video/webm" src="data:video/webm;base64,GkXfo59ChoEBQveBAULygQRC84EIQoKEd2VibUKHgQJChYECGFOAZwEAAAAAAAH9EU2bdLpNu4tTq4QVSalmU6yBoU27i1OrhBZUrmtTrIHYTbuMU6uEElTDZ1OsggEeTbuMU6uEHFO7a1OsggHn7AEAAAAAAABZAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAVSalmsirXsYMPQkBNgI1MYXZmNjAuMTYuMTAwV0GNTGF2ZjYwLjE2LjEwMESJiECPQAAAAAAAFlSua8GuAQAAAAAAADjXgQFzxYgulFmPBXBje5yBACK1nIN1bmSIgQCGhVZfVlA4g4EBI+ODhDuaygDgibCBgLqBgJqBAhJUw2f8c3OgY8CAZ8iaRaOHRU5DT0RFUkSHjUxhdmY2MC4xNi4xMDBzc9ZjwItjxYgulFmPBXBje2fIoUWjh0VOQ09ERVJEh5RMYXZjNjAuMzEuMTAyIGxpYnZweGfIoUWjiERVUkFUSU9ORIeTMDA6MDA6MDEuMDAwMDAwMDAwAB9DtnXD54EAo76BAACAkAUAnQEqgACAAAPHCIWFiJmEiBUCAAYoDwh1VJruIdVSa7iHVUmu4h1VJruIdVSa7iHVUfgA/vcIgBxTu2uRu4+zgQC3iveBAfGCAZ/wgQM=">
    <source type="video/mp4" src="data:video/mp4;base64,AAAAIGZ0eXBpc29tAAACAGlzb21pc28yYXZjMW1wNDEAAAMPbW9vdgAAAGxtdmhkAAAAAAAAAAAAAAAAAAAD6AAAA+gAAQAAAQAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgAAAjl0cmFrAAAAXHRraGQAAAADAAAAAAAAAAAAAAABAAAAAAAAA+gAAAAAAAAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAIAAAACAAAAAAAAkZWR0cwAAABxlbHN0AAAAAAAAAAEAAAPoAAAAAAABAAAAAAGxbWRpYQAAACBtZGhkAAAAAAAAAAAAAAAAAABAAAAAQABVxAAAAAAALWhkbHIAAAAAAAAAAHZpZGUAAAAAAAAAAAAAAABWaWRlb0hhbmRsZXIAAAABXG1pbmYAAAAUdm1oZAAAAAEAAAAAAAAAAAAAACRkaW5mAAAAHGRyZWYAAAAAAAAAAQAAAAx1cmwgAAAAAQAAARxzdGJsAAAAuHN0c2QAAAAAAAAAAQAAAKhhdmMxAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAAIAAgABIAAAASAAAAAAAAAABFUxhdmM2MC4zMS4xMDIgbGlieDI2NAAAAAAAAAAAAAAAGP//AAAALmF2Y0MBQsAK/+EAF2dCwAraCBGwEQAAAwABAAADAAIPEiagAQAEaM48gAAAABBwYXNwAAAAAQAAAAEAAAAUYnRydAAAAAAAABYIAAAWCAAAABhzdHRzAAAAAAAAAAEAAAABAABAAAAAABxzdHNjAAAAAAAAAAEAAAABAAAAAQAAAAEAAAAUc3RzegAAAAAAAALBAAAAAQAAABRzdGNvAAAAAAAAAAEAAAM/AAAAYnVkdGEAAABabWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAbWRpcmFwcGwAAAAAAAAAAAAAAAAtaWxzdAAAACWpdG9vAAAAHWRhdGEAAAABAAAAAExhdmY2MC4xNi4xMDAAAAAIZnJlZQAAAsltZGF0AAACegYF//923EXpvebZSLeWLNgg2SPu73gyNjQgLSBjb3JlIDE2NCByMzEwOCAzMWUxOWY5IC0gSC4yNjQvTVBFRy00IEFWQyBjb2RlYyAtIENvcHlsZWZ0IDIwMDMtMjAyMyAtIGh0dHA6Ly93d3cudmlkZW9sYW4ub3JnL3gyNjQuaHRtbCAtIG9wdGlvbnM6IGNhYmFjPTAgcmVmPTEgZGVibG9jaz0xOjA6MCBhbmFseXNlPTB4MToweDEgbWU9aGV4IHN1Ym1lPTIgcHN5PTEgcHN5X3JkPTEuMDA6MC4wMCBtaXhlZF9yZWY9MCBtZV9yYW5nZT0xNiBjaHJvbWFfbWU9MSB0cmVsbGlzPTAgOHg4ZGN0PTAgY3FtPTAgZGVhZHpvbmU9MjEsMTEgZmFzdF9wc2tpcD0xIGNocm9tYV9xcF9vZmZzZXQ9MCB0aHJlYWRzPTMgbG9va2FoZWFkX3RocmVhZHM9MSBzbGljZWRfdGhyZWFkcz0wIG5yPTAgZGVjaW1hdGU9MSBpbnRlcmxhY2VkPTAgYmx1cmF5X2NvbXBhdD0wIHN0aXRjaGFibGU9MSBjb25zdHJhaW5lZF9pbnRyYT0wIGJmcmFtZXM9MCB3ZWlnaHRwPTAga2V5aW50PTI1MCBrZXlpbnRfbWluPTEgc2NlbmVjdXQ9NDAgaW50cmFfcmVmcmVzaD0wIHJjX2xvb2thaGVhZD0xMCByYz1jcmYgbWJ0cmVlPTEgY3JmPTIzLjAgcWNvbXA9MC42MCBxcG1pbj0wIHFwbWF4PTY5IHFwc3RlcD00IGlwX3JhdGlvPTEuNDAgYXE9MToxLjAwAIAAAAA/ZYiEBj///w9FAAFC3ycnJycnJyddddddddddddddddddddddddddddddddddddddddddddddddddddddddeA">
  </video>

<script>
"use strict";
const $ = id => document.getElementById(id);
const CARD = ["N","NNE","NE","ENE","E","ESE","SE","SSE","S","SSO","SO","OSO","O","ONO","NO","NNO"];
function cardinal(az){ return CARD[Math.round(((az%360)+360)%360 / 22.5) % 16]; }

// --------- cero de altura (referencia que pones tú) ---------
let offsetAlt = 0, altRaw = 0;
function ponerCero(){
  offsetAlt = altRaw;
  $("cerostat").innerHTML = 'cero puesto en ' + offsetAlt.toFixed(1) + '°'
    + ' <a id="quitarCero" href="#">quitar</a>';
  $("quitarCero").onclick = (e) => { e.preventDefault(); quitarCero(); };
}
function quitarCero(){ offsetAlt = 0; $("cerostat").innerHTML = ''; }

// --------- pintar en pantalla ---------
function pintar(d){
  if (typeof d.alt === "number"){
    altRaw = d.alt;
    $("alt").textContent = (d.alt - offsetAlt).toFixed(1);
  } else {
    $("alt").textContent = "—";
  }
  // ¿hay azimut? (BNO055 lo manda; MPU-6050 pone az_ok:false)
  const azOk = (d.az_ok !== false) && (typeof d.az === "number");
  if (azOk){
    $("azValor").classList.remove("oculto");
    $("card").classList.remove("espera");
    $("az").textContent  = d.az.toFixed(1);
    $("card").textContent = cardinal(d.az);
    $("aguja").setAttribute("transform", `rotate(${d.az} 100 100)`);
    $("dial").classList.remove("apagado");
    if (typeof d.cm === "number"){
      $("infoIzq").innerHTML = d.cm>=3
        ? '<span class="pill ok">brújula lista</span>'
        : '<span class="pill warn">brújula '+d.cm+'/3</span>';
    } else {
      $("infoIzq").innerHTML = '<span class="pill ok">azimut ok</span>';
    }
  } else {
    $("azValor").classList.add("oculto");     // oculta el "—°" grande
    $("card").textContent = "espera encoder";
    $("card").classList.add("espera");
    $("dial").classList.add("apagado");
    $("infoIzq").innerHTML = '<span class="pill warn">solo altura · falta encoder</span>';
  }
}

// --------- mantener la pantalla encendida ---------
// Wake Lock no corre en http://, así que usamos un video mudo e invisible
// (truco "NoSleep"): mientras se reproduce, la pantalla no se apaga.
const vid = $("nosleep");
let wakeLock = null;
async function mantenerDespierto(){
  // 1) Wake Lock si el navegador lo permite (por si algún día fuera https).
  try {
    if ("wakeLock" in navigator && !wakeLock){
      wakeLock = await navigator.wakeLock.request("screen");
      wakeLock.addEventListener("release", () => { wakeLock = null; });
    }
  } catch(e){ /* ignora */ }
  // 2) Video de respaldo: esto es lo que de verdad funciona en http.
  try { await vid.play(); } catch(e){ /* algunos navegadores piden un toque */ }
}
// Reintenta ante cualquier toque y al volver a la app.
document.addEventListener("click", mantenerDespierto);
document.addEventListener("touchend", mantenerDespierto);
document.addEventListener("visibilitychange", () => {
  if (document.visibilityState === "visible") mantenerDespierto();
});

// --------- bucle: lee el ESP32 y se RECUPERA SOLO ---------
// Nunca inventa datos. Si pierde el sensor, congela el último valor real,
// marca "SIN CONEXIÓN" y sigue reintentando: al volver a "telescopio" se
// recupera solo, sin resetear ni recargar.
let ultimaReal = null, fallos = 0, marcas = 0, ultimoHz = Date.now();
async function tick(){
  try {
    const ctrl = new AbortController();
    const corte = setTimeout(() => ctrl.abort(), 800);  // corta el fetch Y la lectura
    const r = await fetch("/datos", {cache:"no-store", signal:ctrl.signal});
    if (!r.ok) throw 0;
    const d = await r.json();
    clearTimeout(corte);   // recién aquí: así el timeout también protege a r.json()
    ultimaReal = d;
    fallos = 0;
    $("estado").textContent = "conectado";
    $("estado").className = "";
    document.body.classList.remove("perdida");
    pintar(d);                                   // dato REAL
  } catch(e){
    if (++fallos >= 2){                          // perdimos el sensor
      $("estado").textContent = "SIN CONEXIÓN";
      $("estado").className = "sim";
      document.body.classList.add("perdida");    // atenúa el último valor (congelado)
      if (!ultimaReal){
        $("alt").textContent = "—";
        $("infoIzq").innerHTML = '<span class="pill warn">buscando telescopio…</span>';
      }
    }
  }
  marcas++;
  if (Date.now()-ultimoHz >= 1000){
    $("hz").textContent = fallos ? "— Hz" : marcas + " Hz";
    marcas = 0; ultimoHz = Date.now();
  }
}
$("btnCero").onclick = ponerCero;                // botón "Poner la altura a cero"
mantenerDespierto();

// Lazo que no se encima: espera a terminar cada lectura antes de la siguiente.
(async function lazo(){
  for(;;){ await tick(); await new Promise(r => setTimeout(r, 180)); }
})();
</script>
</body>
</html>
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
