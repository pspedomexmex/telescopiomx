/*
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
<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta http-equiv="Cache-Control" content="no-store">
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
<script>
// El script va en <head> y NO depende de que el resto de la página haya
// llegado: si el ESP32 corta la respuesta a la mitad, el bucle de lectura
// igual arranca y pinta lo que exista. Sintaxis ES5 (sin async/await, sin
// arrow functions): corre hasta en navegadores viejos de Android/iOS.
(function(){
"use strict";
var VERSION = "v3";
var PERIODO_MS = 200;      // pausa entre lecturas
var TIMEOUT_MS = 1500;     // corte de UNA lectura (conexión + cuerpo + JSON)
var FALLOS_PARA_PERDIDA = 2;

function $(id){ return document.getElementById(id); }
// Escrituras a prueba de nulos: si el elemento aún no existe, no truena.
function txt(id, v){ var e = $(id); if (e) e.textContent = v; }
function html(id, v){ var e = $(id); if (e) e.innerHTML = v; }
function cls(id, c){ var e = $(id); if (e) e.className = c; }
function claseSi(id, c, si){
  var e = $(id); if (!e) return;
  var tiene = (" " + e.className + " ").indexOf(" " + c + " ") >= 0;
  if (si && !tiene) e.className = (e.className + " " + c).replace(/^\s+/, "");
  if (!si && tiene) e.className = (" " + e.className + " ").replace(" " + c + " ", " ").replace(/^\s+|\s+$/g, "");
}
function cuerpo(c, si){ if (document.body) { var b = document.body;
  var tiene = (" " + b.className + " ").indexOf(" " + c + " ") >= 0;
  if (si && !tiene) b.className = (b.className + " " + c).replace(/^\s+/, "");
  if (!si && tiene) b.className = (" " + b.className + " ").replace(" " + c + " ", " ").replace(/^\s+|\s+$/g, ""); } }

// Cualquier error de JS se VE en pantalla (no se queda mudo en "conectando").
window.onerror = function(msg){ txt("estado", "error JS: " + msg); cls("estado", "sim"); return false; };

var CARD = ["N","NNE","NE","ENE","E","ESE","SE","SSE","S","SSO","SO","OSO","O","ONO","NO","NNO"];
function cardinal(az){ return CARD[Math.round(((az % 360) + 360) % 360 / 22.5) % 16]; }

// --------- cero de altura (referencia que pones tú) ---------
var offsetAlt = 0, altRaw = null;
function ponerCero(){
  if (altRaw === null) return;               // sin dato real no hay cero que poner
  offsetAlt = altRaw;
  html("cerostat", "cero puesto en " + offsetAlt.toFixed(1) + "°" +
       ' <a id="quitarCero" href="#">quitar</a>');
  var q = $("quitarCero");
  if (q) q.onclick = function(e){ e.preventDefault(); quitarCero(); };
}
function quitarCero(){ offsetAlt = 0; html("cerostat", ""); }

// --------- pintar en pantalla ---------
function pintar(d){
  if (typeof d.alt === "number" && isFinite(d.alt)){
    altRaw = d.alt;
    txt("alt", (d.alt - offsetAlt).toFixed(1));
  }
  // ¿hay azimut? (BNO055 lo manda; MPU-6050 pone az_ok:false)
  var azOk = (d.az_ok !== false) && (typeof d.az === "number") && isFinite(d.az);
  if (azOk){
    claseSi("azValor", "oculto", false);
    claseSi("card", "espera", false);
    txt("az", d.az.toFixed(1));
    txt("card", cardinal(d.az));
    var ag = $("aguja"); if (ag) ag.setAttribute("transform", "rotate(" + d.az + " 100 100)");
    claseSi("dial", "apagado", false);
    if (typeof d.cm === "number"){
      html("infoIzq", d.cm >= 3 ? '<span class="pill ok">brújula lista</span>'
                                : '<span class="pill warn">brújula ' + d.cm + '/3</span>');
    } else {
      html("infoIzq", '<span class="pill ok">azimut ok</span>');
    }
  } else {
    claseSi("azValor", "oculto", true);       // oculta el "—°" grande
    txt("card", "espera encoder");
    claseSi("card", "espera", true);
    claseSi("dial", "apagado", true);
    html("infoIzq", '<span class="pill warn">solo altura · falta encoder</span>');
  }
}

// --------- una lectura de /datos con timeout TOTAL ---------
// cb(err, datos) se llama EXACTAMENTE una vez, pase lo que pase, a más tardar
// en TIMEOUT_MS: el temporizador cubre conexión, cabeceras, cuerpo y JSON.
function leerDatos(cb){
  var listo = false, ctrl = null, xhr = null;
  function fin(err, d){
    if (listo) return; listo = true;
    clearTimeout(corte);
    try { if (ctrl) ctrl.abort(); } catch(e){}
    try { if (xhr && err) xhr.abort(); } catch(e){}
    cb(err, d);
  }
  var corte = setTimeout(function(){ fin(new Error("timeout")); }, TIMEOUT_MS);
  var url = "/datos?t=" + Date.now();          // anti-caché extra (proxies raros)
  try {
    if (window.fetch && window.AbortController){
      ctrl = new AbortController();
      fetch(url, { cache: "no-store", signal: ctrl.signal })
        .then(function(r){ if (!r.ok) throw new Error("HTTP " + r.status); return r.text(); })
        .then(function(t){ ctrl = null; fin(null, JSON.parse(t)); })
        ["catch"](function(e){ fin(e || new Error("fetch")); });
    } else {                                  // navegadores viejos: XHR
      xhr = new XMLHttpRequest();
      xhr.open("GET", url, true);
      xhr.onreadystatechange = function(){
        if (xhr.readyState !== 4) return;
        if (xhr.status !== 200) return fin(new Error("HTTP " + xhr.status));
        try { fin(null, JSON.parse(xhr.responseText)); } catch(e){ fin(e); }
      };
      xhr.onerror = function(){ fin(new Error("red")); };
      xhr.send();
    }
  } catch(e){ fin(e); }
}

// --------- bucle: lee el ESP32 y se RECUPERA SOLO ---------
// Nunca inventa datos. Si pierde el sensor, congela el último valor real,
// marca "SIN CONEXIÓN" y sigue reintentando para siempre.
var ultimaReal = null, fallos = 0, marcas = 0, ultimoHz = Date.now();
var enVuelo = false, inicioVuelo = 0, siguiente = null;

function marcarPerdida(){
  txt("estado", "SIN CONEXIÓN"); cls("estado", "sim");
  cuerpo("perdida", true);                    // atenúa el último valor (congelado)
  if (!ultimaReal){
    txt("alt", "—");
    html("infoIzq", '<span class="pill warn">buscando telescopio…</span>');
  }
}

function tick(){
  siguiente = null;
  if (enVuelo) return;
  enVuelo = true; inicioVuelo = Date.now();
  leerDatos(function(err, d){
    enVuelo = false;
    if (!err && (!d || typeof d !== "object")) err = new Error("JSON raro");
    if (err){
      fallos++;
      if (fallos >= FALLOS_PARA_PERDIDA) marcarPerdida();
    } else if (d.ok === false){
      // Hay WiFi y ESP32, pero el MPU-6050 no contestó: no es "conectado".
      fallos = 0; marcas++;
      txt("estado", "SENSOR SIN LECTURA"); cls("estado", "sim");
      cuerpo("perdida", true);
    } else {
      ultimaReal = d; fallos = 0; marcas++;
      txt("estado", "conectado"); cls("estado", "");
      cuerpo("perdida", false);
      try { pintar(d); } catch(e){ txt("estado", "error al pintar: " + e.message); cls("estado", "sim"); }
    }
    programar(PERIODO_MS);
  });
}
function programar(ms){
  if (siguiente) clearTimeout(siguiente);
  siguiente = setTimeout(tick, ms);
}

// Perro guardián INDEPENDIENTE del bucle: si por lo que sea el lazo se
// detuvo (lectura colgada, temporizador perdido al dormir el celular),
// lo revive. Así nunca se queda congelado en "conectando".
setInterval(function(){
  var ahora = Date.now();
  if (enVuelo && ahora - inicioVuelo > TIMEOUT_MS + 1000){ enVuelo = false; fallos++; marcarPerdida(); }
  if (!enVuelo && !siguiente) programar(0);
  if (ahora - ultimoHz >= 1000){
    txt("hz", fallos ? "— Hz" : Math.round(marcas * 1000 / (ahora - ultimoHz)) + " Hz");
    marcas = 0; ultimoHz = ahora;
  }
}, 500);

// --------- mantener la pantalla encendida ---------
// Wake Lock no corre en http://, así que usamos un video mudo e invisible
// (truco "NoSleep"): mientras se reproduce, la pantalla no se apaga.
var wakeLock = null;
function mantenerDespierto(){
  try {
    if (navigator.wakeLock && !wakeLock && window.isSecureContext){
      navigator.wakeLock.request("screen").then(function(w){
        wakeLock = w; w.addEventListener("release", function(){ wakeLock = null; });
      }, function(){});
    }
  } catch(e){}
  try {
    var v = $("nosleep");
    if (v && v.paused){ var p = v.play(); if (p && p.then) p.then(null, function(){}); }
  } catch(e){}
}
document.addEventListener("click", mantenerDespierto);
document.addEventListener("touchend", mantenerDespierto);
document.addEventListener("visibilitychange", function(){
  if (document.visibilityState === "visible"){ mantenerDespierto(); programar(0); }
});

// Botón y video se enganchan cuando el DOM existe (y otra vez en "load").
function enganchar(){
  var b = $("btnCero"); if (b) b.onclick = ponerCero;
  txt("ver", "pág " + VERSION);
  mantenerDespierto();
}
document.addEventListener("DOMContentLoaded", enganchar);
window.addEventListener("load", enganchar);

txt("estado", "conectando…");
programar(0);                                  // ARRANCA YA, sin esperar al DOM
})();
</script>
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
    <span id="ver" class="pill">pág v3</span>
  </footer>

  <!-- Video diminuto, mudo e invisible: mantiene la pantalla despierta en http. -->
  <video id="nosleep" muted playsinline loop preload="auto" tabindex="-1" aria-hidden="true">
    <source type="video/webm" src="data:video/webm;base64,GkXfo59ChoEBQveBAULygQRC84EIQoKEd2VibUKHgQJChYECGFOAZwEAAAAAAAH9EU2bdLpNu4tTq4QVSalmU6yBoU27i1OrhBZUrmtTrIHYTbuMU6uEElTDZ1OsggEeTbuMU6uEHFO7a1OsggHn7AEAAAAAAABZAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAVSalmsirXsYMPQkBNgI1MYXZmNjAuMTYuMTAwV0GNTGF2ZjYwLjE2LjEwMESJiECPQAAAAAAAFlSua8GuAQAAAAAAADjXgQFzxYgulFmPBXBje5yBACK1nIN1bmSIgQCGhVZfVlA4g4EBI+ODhDuaygDgibCBgLqBgJqBAhJUw2f8c3OgY8CAZ8iaRaOHRU5DT0RFUkSHjUxhdmY2MC4xNi4xMDBzc9ZjwItjxYgulFmPBXBje2fIoUWjh0VOQ09ERVJEh5RMYXZjNjAuMzEuMTAyIGxpYnZweGfIoUWjiERVUkFUSU9ORIeTMDA6MDA6MDEuMDAwMDAwMDAwAB9DtnXD54EAo76BAACAkAUAnQEqgACAAAPHCIWFiJmEiBUCAAYoDwh1VJruIdVSa7iHVUmu4h1VJruIdVSa7iHVUfgA/vcIgBxTu2uRu4+zgQC3iveBAfGCAZ/wgQM=">
    <source type="video/mp4" src="data:video/mp4;base64,AAAAIGZ0eXBpc29tAAACAGlzb21pc28yYXZjMW1wNDEAAAMPbW9vdgAAAGxtdmhkAAAAAAAAAAAAAAAAAAAD6AAAA+gAAQAAAQAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgAAAjl0cmFrAAAAXHRraGQAAAADAAAAAAAAAAAAAAABAAAAAAAAA+gAAAAAAAAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAIAAAACAAAAAAAAkZWR0cwAAABxlbHN0AAAAAAAAAAEAAAPoAAAAAAABAAAAAAGxbWRpYQAAACBtZGhkAAAAAAAAAAAAAAAAAABAAAAAQABVxAAAAAAALWhkbHIAAAAAAAAAAHZpZGUAAAAAAAAAAAAAAABWaWRlb0hhbmRsZXIAAAABXG1pbmYAAAAUdm1oZAAAAAEAAAAAAAAAAAAAACRkaW5mAAAAHGRyZWYAAAAAAAAAAQAAAAx1cmwgAAAAAQAAARxzdGJsAAAAuHN0c2QAAAAAAAAAAQAAAKhhdmMxAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAAIAAgABIAAAASAAAAAAAAAABFUxhdmM2MC4zMS4xMDIgbGlieDI2NAAAAAAAAAAAAAAAGP//AAAALmF2Y0MBQsAK/+EAF2dCwAraCBGwEQAAAwABAAADAAIPEiagAQAEaM48gAAAABBwYXNwAAAAAQAAAAEAAAAUYnRydAAAAAAAABYIAAAWCAAAABhzdHRzAAAAAAAAAAEAAAABAABAAAAAABxzdHNjAAAAAAAAAAEAAAABAAAAAQAAAAEAAAAUc3RzegAAAAAAAALBAAAAAQAAABRzdGNvAAAAAAAAAAEAAAM/AAAAYnVkdGEAAABabWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAbWRpcmFwcGwAAAAAAAAAAAAAAAAtaWxzdAAAACWpdG9vAAAAHWRhdGEAAAABAAAAAExhdmY2MC4xNi4xMDAAAAAIZnJlZQAAAsltZGF0AAACegYF//923EXpvebZSLeWLNgg2SPu73gyNjQgLSBjb3JlIDE2NCByMzEwOCAzMWUxOWY5IC0gSC4yNjQvTVBFRy00IEFWQyBjb2RlYyAtIENvcHlsZWZ0IDIwMDMtMjAyMyAtIGh0dHA6Ly93d3cudmlkZW9sYW4ub3JnL3gyNjQuaHRtbCAtIG9wdGlvbnM6IGNhYmFjPTAgcmVmPTEgZGVibG9jaz0xOjA6MCBhbmFseXNlPTB4MToweDEgbWU9aGV4IHN1Ym1lPTIgcHN5PTEgcHN5X3JkPTEuMDA6MC4wMCBtaXhlZF9yZWY9MCBtZV9yYW5nZT0xNiBjaHJvbWFfbWU9MSB0cmVsbGlzPTAgOHg4ZGN0PTAgY3FtPTAgZGVhZHpvbmU9MjEsMTEgZmFzdF9wc2tpcD0xIGNocm9tYV9xcF9vZmZzZXQ9MCB0aHJlYWRzPTMgbG9va2FoZWFkX3RocmVhZHM9MSBzbGljZWRfdGhyZWFkcz0wIG5yPTAgZGVjaW1hdGU9MSBpbnRlcmxhY2VkPTAgYmx1cmF5X2NvbXBhdD0wIHN0aXRjaGFibGU9MSBjb25zdHJhaW5lZF9pbnRyYT0wIGJmcmFtZXM9MCB3ZWlnaHRwPTAga2V5aW50PTI1MCBrZXlpbnRfbWluPTEgc2NlbmVjdXQ9NDAgaW50cmFfcmVmcmVzaD0wIHJjX2xvb2thaGVhZD0xMCByYz1jcmYgbWJ0cmVlPTEgY3JmPTIzLjAgcWNvbXA9MC42MCBxcG1pbj0wIHFwbWF4PTY5IHFwc3RlcD00IGlwX3JhdGlvPTEuNDAgYXE9MToxLjAwAIAAAAA/ZYiEBj///w9FAAFC3ycnJycnJyddddddddddddddddddddddddddddddddddddddddddddddddddddddddeA">
  </video>

</body>
</html>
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
