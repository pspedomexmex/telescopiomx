// pagina.h — GENERADO por firmware/build_firmware.py desde web/index.html.
// NO lo edites a mano. Va en un .h (no en el .ino) para que el preprocesador de
// Arduino no confunda el JavaScript con funciones de C++.
#pragma once
#include <pgmspace.h>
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
  /* --- Etapa 2: buscador de planetas --- */
  .buscador { border-top:1px solid var(--rojo-tenue); padding-top:14px; text-align:center; }
  .lista { display:flex; flex-wrap:wrap; justify-content:center; gap:8px; margin-top:12px; }
  .obj { background:transparent; color:var(--rojo); border:1.5px solid var(--rojo-tenue);
    border-radius:12px; padding:8px 10px; font-size:15px; min-width:96px; line-height:1.2;
    -webkit-appearance:none; font-family:inherit; }
  .obj span { display:block; font-size:11.5px; opacity:.75; margin-top:2px; font-variant-numeric:tabular-nums; }
  .obj.bajo { opacity:.35; }
  .obj.sel { background:#3a0808; border-color:var(--rojo); }
  .guia { margin-top:12px; border:1.5px solid var(--rojo-tenue); border-radius:14px; padding:14px 12px; }
  .guia.listo { border-color:var(--rojo); background:#2a0505; }
  .gnombre { font-size:20px; letter-spacing:.08em; text-transform:uppercase; }
  .gcoord { font-size:13px; opacity:.75; margin-top:4px; font-variant-numeric:tabular-nums; }
  .gflecha { font-size:clamp(30px,10vw,44px); font-weight:600; margin-top:10px; font-variant-numeric:tabular-nums; }
  .gflecha.cerca { color:#ffb000; }
  .gflecha.ok { color:#ff7a70; }
  .gaz { font-size:16px; margin-top:8px; }
  .gaviso { font-size:13px; color:#ffb000; margin-top:8px; }
  .lotengo { margin-top:14px; border-color:var(--rojo); font-weight:600; }
  .lugar { font-size:12px; opacity:.7; margin-top:14px; }
  .lugar a { color:var(--rojo); }
  #nosleep { position:fixed; left:-10px; top:-10px; width:1px; height:1px; opacity:0; pointer-events:none; }
</style>
<script>
// Detector temprano: va en su propio <script> para que, si el script principal
// llega roto (error de sintaxis), el error SE VEA en pantalla y no se quede
// mudo en "conectando…".
window.onerror = function(m, u, l){
  window.__tpxErr = "error JS: " + m + (l ? " (línea " + l + ")" : "");
  var e = document.getElementById("estado");
  if (e){ e.textContent = window.__tpxErr; e.className = "sim"; }
};
document.addEventListener("DOMContentLoaded", function(){
  var e = document.getElementById("estado");
  if (e && window.__tpxErr){ e.textContent = window.__tpxErr; e.className = "sim"; }
  else if (e && !window.__tpxVivo){ e.textContent = "la página no arrancó: recarga"; e.className = "sim"; }
});
</script>
<script>
// El script va en <head> y NO depende de que el resto de la página haya
// llegado: si el ESP32 corta la respuesta a la mitad, el bucle de lectura
// igual arranca y pinta lo que exista. Sintaxis ES5 (sin async/await, sin
// arrow functions): corre hasta en navegadores viejos de Android/iOS.
(function(){
"use strict";
var VERSION = "v8";
window.__tpxVivo = true;                       // el detector sabe que sí arrancó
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

// --------- calibración: cero de altura y "¡Lo tengo!" ---------
// offsetAlt/offsetAz = lo que marca el sensor MENOS la posición real.
// - "Poner la altura a cero": tubo nivelado => la real es 0°.
// - "¡Lo tengo!": planeta centrado => la real es la calculada del planeta
//   (más exacto: corrige también si el sensor quedó chueco en el tubo).
// Se guarda en el celular, así no hay que recalibrar cada noche si el
// sensor no se movió del tubo.
var offsetAlt = 0, offsetAz = 0, altRaw = null, azRaw = null, calCon = "";
function guardarCal(){
  guardar("tpx_cal", JSON.stringify({ alt: offsetAlt, az: offsetAz, con: calCon }));
}
function mostrarCal(){
  if (!calCon){ html("cerostat", ""); return; }
  var corr = -offsetAlt;                       // lo que se suma a la lectura
  html("cerostat", (calCon === "nivel" ? "cero puesto" : "calibrado con " + calCon) +
       " · corrección " + (corr >= 0 ? "+" : "") + corr.toFixed(1) + "°" +
       ' <a id="quitarCero" href="#">quitar</a>');
  var q = $("quitarCero");
  if (q) q.onclick = function(e){ if (e && e.preventDefault) e.preventDefault(); quitarCero(); };
}
function cargarCal(){
  try {
    var o = JSON.parse(cargar("tpx_cal"));
    if (o && isFinite(o.alt) && isFinite(o.az) && typeof o.con === "string"){
      offsetAlt = o.alt; offsetAz = o.az; calCon = o.con;
    }
  } catch(e){}
}
function ponerCero(){
  if (altRaw === null) return;               // sin dato real no hay cero que poner
  offsetAlt = altRaw; altSensor = 0; calCon = "nivel";
  guardarCal(); mostrarCal();
}
function quitarCero(){
  offsetAlt = 0; offsetAz = 0; calCon = "";
  if (altRaw !== null) altSensor = altRaw;
  if (azRaw !== null) azSensor = azRaw;
  guardar("tpx_cal", ""); mostrarCal();
}

// --------- pintar en pantalla ---------
function pintar(d){
  if (typeof d.alt === "number" && isFinite(d.alt)){
    altRaw = d.alt;
    altSensor = d.alt - offsetAlt;             // lo que usa el buscador
    txt("alt", (d.alt - offsetAlt).toFixed(1));
  } else {
    altSensor = null;
  }
  // ¿hay azimut? (BNO055 lo manda; MPU-6050 pone az_ok:false)
  var azOk = (d.az_ok !== false) && (typeof d.az === "number") && isFinite(d.az);
  azRaw = azOk ? d.az : null;
  azSensor = azOk ? (((d.az - offsetAz) % 360) + 360) % 360 : null;
  if (azOk){
    claseSi("dial", "oculto", false);
    claseSi("azValor", "oculto", false);
    claseSi("card", "espera", false);
    txt("az", azSensor.toFixed(1));
    txt("card", cardinal(azSensor));
    var ag = $("aguja"); if (ag) ag.setAttribute("transform", "rotate(" + azSensor + " 100 100)");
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
    claseSi("dial", "oculto", true);          // sin azimut, el dial solo estorba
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
  altSensor = null; azSensor = null;          // el buscador NO guía con datos viejos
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
      altSensor = null; azSensor = null;
      // El firmware dice POR QUÉ (código I2C): ayuda a diagnosticar desde el celular.
      var CAUSA = { 2: "no responde", 3: "NACK", 4: "error de bus", 5: "bus trabado", 6: "lectura corta", 7: "sensor dormido" };
      txt("estado", "SENSOR SIN LECTURA" + (typeof d.i2c === "number" && d.i2c ? " · " + (CAUSA[d.i2c] || "I2C " + d.i2c) : ""));
      cls("estado", "sim");
      cuerpo("perdida", true);
    } else {
      ultimaReal = d; fallos = 0; marcas++;
      txt("estado", "conectado"); cls("estado", "");
      cuerpo("perdida", false);
      try { pintar(d); } catch(e){ txt("estado", "error al pintar: " + e.message); cls("estado", "sim"); }
    }
    actualizarBuscador();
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
  actualizarBuscador();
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

// =====================================================================
//  ETAPA 2 — ASTRONOMÍA: dónde está cada planeta AHORA (offline, sin librerías)
// =====================================================================
// Planetas: elementos keplerianos de JPL (E. M. Standish, "Approximate
// Positions of the Planets", tabla 1, válida 1800–2050), con tiempo de luz y
// precesión a la fecha. Luna: fórmulas de baja precisión del Astronomical
// Almanac + paralaje topocéntrico (en la Luna llega a 1°). Verificado contra
// astropy (web/test_pagina.js): planetas < 0.1°, Luna < 0.3°.
var Astro = (function(){
  var D2R = Math.PI / 180, R2D = 180 / Math.PI;
  function rev(x){ x = x % 360; return x < 0 ? x + 360 : x; }
  function sin(g){ return Math.sin(g * D2R); }
  function cos(g){ return Math.cos(g * D2R); }
  function jd(ms){ return ms / 86400000 + 2440587.5; }

  // [a, e, I, L, varpi, Omega] en J2000 y sus tasas por siglo juliano
  var EL = {
    mercurio:[0.38709927,0.20563593,7.00497902,252.25032350,77.45779628,48.33076593,
              0.00000037,0.00001906,-0.00594749,149472.67411175,0.16047689,-0.12534081],
    venus:   [0.72333566,0.00677672,3.39467605,181.97909950,131.60246718,76.67984255,
              0.00000390,-0.00004107,-0.00078890,58517.81538729,0.00268329,-0.27769418],
    tierra:  [1.00000261,0.01671123,-0.00001531,100.46457166,102.93768193,0.0,
              0.00000562,-0.00004392,-0.01294668,35999.37244981,0.32327364,0.0],
    marte:   [1.52371034,0.09339410,1.84969142,-4.55343205,-23.94362959,49.55953891,
              0.00001847,0.00007882,-0.00813131,19140.30268499,0.44441088,-0.29257343],
    jupiter: [5.20288700,0.04838624,1.30439695,34.39644051,14.72847983,100.47390909,
              -0.00011607,-0.00013253,-0.00183714,3034.74612775,0.21252668,0.20469106],
    saturno: [9.53667594,0.05386179,2.48599187,49.95424423,92.59887831,113.66242448,
              -0.00125060,-0.00050991,0.00193609,1222.49362201,-0.41897216,-0.28867794],
    urano:   [19.18916464,0.04725744,0.77263783,313.23810451,170.95427630,74.01692503,
              -0.00196176,-0.00004397,-0.00242939,428.48202785,0.40805281,0.04240589],
    neptuno: [30.06992276,0.00859048,1.77004347,-55.12002969,44.96476227,131.78422574,
              0.00026291,0.00005105,0.00035372,218.45945325,-0.32241464,-0.00508664]
  };

  // Posición heliocéntrica eclíptica J2000 (UA) para T siglos desde J2000.
  function helio(n, T){
    var p = EL[n];
    var a = p[0] + p[6]*T, e = p[1] + p[7]*T, I = (p[2] + p[8]*T) * D2R;
    var L = p[3] + p[9]*T, w = p[4] + p[10]*T, O = p[5] + p[11]*T;
    var M = rev(L - w); if (M > 180) M -= 360; M *= D2R;
    var om = (w - O) * D2R; O *= D2R;
    var E = M + e * Math.sin(M);
    for (var k = 0; k < 15; k++){                 // ecuación de Kepler (Newton)
      var dE = (E - e*Math.sin(E) - M) / (1 - e*Math.cos(E));
      E -= dE; if (Math.abs(dE) < 1e-12) break;
    }
    var xp = a * (Math.cos(E) - e), yp = a * Math.sqrt(1 - e*e) * Math.sin(E);
    var co = Math.cos(om), so = Math.sin(om), cO = Math.cos(O), sO = Math.sin(O);
    var cI = Math.cos(I), sI = Math.sin(I);
    return [ (co*cO - so*sO*cI)*xp + (-so*cO - co*sO*cI)*yp,
             (co*sO + so*cO*cI)*xp + (-so*sO + co*cO*cI)*yp,
             (so*sI)*xp + (co*sI)*yp ];
  }
  // Eclíptica -> ecuador (rotación en X por la oblicuidad eps, en grados)
  function eclAEcu(v, eps){
    var c = cos(eps), s = sin(eps);
    return [v[0], v[1]*c - v[2]*s, v[1]*s + v[2]*c];
  }
  // Precesión J2000 -> fecha (Meeus 21.2/21.3), sobre un vector ecuatorial.
  function precesar(v, T){
    var r = Math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
    var a0 = Math.atan2(v[1], v[0]), d0 = Math.asin(v[2] / r);
    var zeta = (2306.2181*T + 0.30188*T*T + 0.017998*T*T*T) / 3600 * D2R;
    var z    = (2306.2181*T + 1.09468*T*T + 0.018203*T*T*T) / 3600 * D2R;
    var th   = (2004.3109*T - 0.42665*T*T - 0.041833*T*T*T) / 3600 * D2R;
    var A = Math.cos(d0) * Math.sin(a0 + zeta);
    var B = Math.cos(th)*Math.cos(d0)*Math.cos(a0 + zeta) - Math.sin(th)*Math.sin(d0);
    var C = Math.sin(th)*Math.cos(d0)*Math.cos(a0 + zeta) + Math.cos(th)*Math.sin(d0);
    var a = Math.atan2(A, B) + z, d = Math.asin(C);
    return [r*Math.cos(d)*Math.cos(a), r*Math.cos(d)*Math.sin(a), r*Math.sin(d)];
  }
  var UA_EN_RT = 23454.78;                        // radios terrestres por UA
  var EPS0 = 23.4392911;                          // oblicuidad J2000

  // Vector geocéntrico ecuatorial DE LA FECHA, en radios terrestres.
  function geocentrico(n, T){
    var tierra = helio("tierra", T), g, k;
    if (n === "sol"){
      g = [-tierra[0], -tierra[1], -tierra[2]];
    } else if (n === "luna"){
      var lam = 218.32 + 481267.881*T
        + 6.29*sin(135.0 + 477198.87*T) - 1.27*sin(259.3 - 413335.36*T)
        + 0.66*sin(235.7 + 890534.22*T) + 0.21*sin(269.9 + 954397.74*T)
        - 0.19*sin(357.5 + 35999.05*T)  - 0.11*sin(186.5 + 966404.03*T);
      var bet = 5.13*sin(93.3 + 483202.02*T) + 0.28*sin(228.2 + 960400.89*T)
        - 0.28*sin(318.3 + 6003.15*T) - 0.17*sin(217.6 - 407332.21*T);
      var par = 0.9508 + 0.0518*cos(135.0 + 477198.87*T) + 0.0095*cos(259.3 - 413335.36*T)
        + 0.0078*cos(235.7 + 890534.22*T) + 0.0028*cos(269.9 + 954397.74*T);
      var r = 1 / sin(par);
      var v = [r*cos(bet)*cos(lam), r*cos(bet)*sin(lam), r*sin(bet)];
      return eclAEcu(v, EPS0 - 0.0130042*T);      // ya es "de la fecha"
    } else {
      var p = helio(n, T);
      g = [p[0]-tierra[0], p[1]-tierra[1], p[2]-tierra[2]];
      // tiempo de luz: el planeta se ve donde estaba hace d/c
      var d = Math.sqrt(g[0]*g[0] + g[1]*g[1] + g[2]*g[2]);
      p = helio(n, T - d * 0.0057755183 / 36525);
      g = [p[0]-tierra[0], p[1]-tierra[1], p[2]-tierra[2]];
    }
    g = precesar(eclAEcu(g, EPS0), T);
    for (k = 0; k < 3; k++) g[k] *= UA_EN_RT;
    return g;
  }
  // Tiempo sidéreo local (grados). lon: este positivo.
  function tsl(J, lon){
    var T = (J - 2451545.0) / 36525;
    return rev(280.46061837 + 360.98564736629*(J - 2451545.0)
               + 0.000387933*T*T - T*T*T/38710000 + lon);
  }
  // Refracción (Sæmundsson): cuánto "levanta" la atmósfera. Corrige por la
  // presión de la altitud (CDMX ~770 hPa) y 10 °C. Devuelve grados.
  function refraccion(h, altura_m){
    if (h < -2) return 0;
    var P = 1013.25 * Math.pow(1 - 2.25577e-5 * (altura_m || 0), 5.25588);
    var R = 1.02 / Math.tan((h + 10.3 / (h + 5.11)) * D2R) / 60;
    return R * (P / 1010) * (283 / (273 + 10));
  }
  // Alt/az aparentes de un cuerpo para el lugar {lat, lon, h} e instante ms.
  function posicion(n, ms, lugar, sinRefraccion){
    var J = jd(ms), T = (J - 2451545.0) / 36525;
    var g = geocentrico(n, T);
    var L = tsl(J, lugar.lon), f = lugar.lat;
    // topocéntrico: resta el vector del observador (importa en la Luna)
    var o = [cos(f)*cos(L), cos(f)*sin(L), sin(f)];
    var t = [g[0]-o[0], g[1]-o[1], g[2]-o[2]];
    var dist = Math.sqrt(t[0]*t[0] + t[1]*t[1] + t[2]*t[2]);
    var ra = Math.atan2(t[1], t[0]) * R2D, dec = Math.asin(t[2] / dist) * R2D;
    var H = L - ra;
    var alt = Math.asin(sin(f)*sin(dec) + cos(f)*cos(dec)*cos(H)) * R2D;
    var az = rev(Math.atan2(-cos(dec)*sin(H), sin(dec)*cos(f) - cos(dec)*cos(H)*sin(f)) * R2D);
    var altAp = sinRefraccion ? alt : alt + refraccion(alt, lugar.h);
    return { alt: altAp, az: az, ra: rev(ra), dec: dec, dist: dist / UA_EN_RT, vec: t };
  }
  // Separación angular (grados) entre dos vectores.
  function separacion(u, v){
    var d = u[0]*v[0] + u[1]*v[1] + u[2]*v[2];
    var nu = Math.sqrt(u[0]*u[0] + u[1]*u[1] + u[2]*u[2]);
    var nv = Math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
    return Math.acos(Math.max(-1, Math.min(1, d / (nu*nv)))) * R2D;
  }
  return { posicion: posicion, separacion: separacion, refraccion: refraccion, jd: jd };
})();
window.Astro = Astro;                             // para las pruebas

// =====================================================================
//  ETAPA 2 — BUSCADOR: elige un planeta y la página te dice cómo mover el tubo
// =====================================================================
var CUERPOS = [["luna","Luna"],["mercurio","Mercurio"],["venus","Venus"],["marte","Marte"],
               ["jupiter","Júpiter"],["saturno","Saturno"],["urano","Urano"],["neptuno","Neptuno"]];
var TOL_ALT = 1.0;      // grados: "altura OK" (cabe en el buscador y en un ocular de poco aumento)
var TOL_AZ  = 2.0;      // grados: "azimut OK" (cuando haya encoder)
var CERCA   = 3.0;      // grados: ya casi (se pinta ámbar)
var LUGAR_DEF = { lat: 19.60, lon: -99.05, h: 2240 };   // Ecatepec
var DIRS = ["norte","noreste","este","sureste","sur","suroeste","oeste","noroeste"];

// localStorage puede no existir o lanzar error (incógnito, permisos): siempre try.
function guardar(k, v){ try { window.localStorage.setItem(k, v); } catch(e){} }
function cargar(k){ try { return window.localStorage.getItem(k); } catch(e){ return null; } }
function lugarValido(o){ return o && isFinite(o.lat) && isFinite(o.lon) && Math.abs(o.lat) <= 90 &&
                         Math.abs(o.lon) <= 180 && isFinite(o.h); }
function cargarLugar(){
  try { var o = JSON.parse(cargar("tpx_lugar")); if (lugarValido(o)) return o; } catch(e){}
  return { lat: LUGAR_DEF.lat, lon: LUGAR_DEF.lon, h: LUGAR_DEF.h };
}
var lugar = cargarLugar();
cargarCal();                                    // calibración guardada de otra noche
var elegido = cargar("tpx_obj");
var altSensor = null, azSensor = null;  // lo que marca el tubo AHORA (null = sin dato real)
var ultimaLista = 0;

function nombreDe(n){ for (var i = 0; i < CUERPOS.length; i++) if (CUERPOS[i][0] === n) return CUERPOS[i][1]; return null; }
function dirDe(az){ return DIRS[Math.round((((az % 360) + 360) % 360) / 45) % 8]; }
function dos(n){ return (n < 10 ? "0" : "") + n; }
function hora(ms){ var d = new Date(ms); return dos(d.getHours()) + ":" + dos(d.getMinutes()); }
function textoLugar(){
  return Math.abs(lugar.lat).toFixed(2) + "°" + (lugar.lat >= 0 ? "N " : "S ") +
         Math.abs(lugar.lon).toFixed(2) + "°" + (lugar.lon >= 0 ? "E" : "O");
}

function elegir(n){
  elegido = (n === elegido) ? null : n;        // tocar otra vez = soltar
  guardar("tpx_obj", elegido || "");
  ultimaLista = 0;                             // repinta la lista ya
  actualizarBuscador();
}

function pintarLista(ahora){
  var filas = [], i, p;
  for (i = 0; i < CUERPOS.length; i++){
    p = Astro.posicion(CUERPOS[i][0], ahora, lugar);
    filas.push({ id: CUERPOS[i][0], nombre: CUERPOS[i][1], alt: p.alt, az: p.az });
  }
  filas.sort(function(a, b){ return b.alt - a.alt; });   // los más altos primero
  var h = "";
  for (i = 0; i < filas.length; i++){
    var f = filas[i];
    h += '<button class="obj' + (f.alt < 0 ? " bajo" : "") + (f.id === elegido ? " sel" : "") +
         '" data-obj="' + f.id + '">' + f.nombre + "<span>" +
         (f.alt < 0 ? "bajo el horizonte" : Math.round(f.alt) + "° · " + cardinal(f.az)) +
         "</span></button>";
  }
  html("lista", h);
}

function pintarGuia(ahora){
  if (!elegido || !nombreDe(elegido)){ claseSi("guia", "oculto", true); return; }
  claseSi("guia", "oculto", false);
  var p = Astro.posicion(elegido, ahora, lugar);
  var sol = Astro.posicion("sol", ahora, lugar);
  txt("gNombre", nombreDe(elegido));
  txt("gCoord", "altura " + p.alt.toFixed(1) + "° · azimut " + Math.round(p.az) + "° " + cardinal(p.az));

  var avisos = [];
  // SEGURIDAD: nunca guiar hacia un planeta pegado al Sol con el Sol arriba.
  var elong = Astro.separacion(p.vec, sol.vec);
  if (elegido !== "luna" && elong < 15 && sol.alt > -6)
    avisos.push("⚠ Está a " + Math.round(elong) + "° del Sol. NO apuntes con el Sol arriba: daña el ojo.");

  if (p.alt < 0){
    claseSi("btnLoTengo", "oculto", true);
    if (Date.now() < notaHasta) avisos.unshift(nota);
    txt("gAlt", "BAJO EL HORIZONTE"); cls("gAlt", "gflecha");
    txt("gAz", "ahora no se puede ver");
    claseSi("guia", "listo", false);
    txt("gAviso", avisos.join(" "));
    return;
  }
  var altOk = false, azOk = false;
  if (altSensor === null){
    txt("gAlt", "— sin sensor —"); cls("gAlt", "gflecha");
  } else {
    var d = p.alt - altSensor;
    if (Math.abs(d) <= TOL_ALT){ altOk = true; txt("gAlt", "✓ ALTURA OK"); cls("gAlt", "gflecha ok"); }
    else {
      txt("gAlt", (d > 0 ? "▲ SUBE " : "▼ BAJA ") + Math.abs(d).toFixed(1) + "°");
      cls("gAlt", "gflecha" + (Math.abs(d) <= CERCA ? " cerca" : ""));
    }
  }
  if (azSensor !== null){
    // camino corto: -180..180 (+ = a la derecha, viendo desde atrás del tubo)
    var da = ((p.az - azSensor) % 360 + 540) % 360 - 180;
    if (Math.abs(da) <= TOL_AZ){ azOk = true; txt("gAz", "✓ AZIMUT OK"); }
    else txt("gAz", da > 0 ? "gira a la DERECHA " + Math.round(Math.abs(da)) + "° ▶"
                           : "◀ gira a la IZQUIERDA " + Math.round(Math.abs(da)) + "°");
  } else {
    // Sin encoder todavía: la dirección se da en palabras, a ojo.
    txt("gAz", "gira el tubo hacia el " + dirDe(p.az) + " (" + Math.round(p.az) + "°)");
    if (altOk) avisos.push("Altura lista: ahora barre despacio a la izquierda y derecha, sin subir ni bajar, hasta verlo.");
  }
  claseSi("btnLoTengo", "oculto", altSensor === null);
  if (Date.now() < notaHasta) avisos.unshift(nota);
  var listo = altOk && azOk;
  if (listo){ txt("gAlt", "¡AHÍ ESTÁ!"); cls("gAlt", "gflecha ok"); }
  claseSi("guia", "listo", listo);
  txt("gAviso", avisos.join(" "));
}

// Se llama en cada lectura y cada medio segundo. Nunca rompe el bucle.
function actualizarBuscador(){
  try {
    var ahora = Date.now();
    if (ahora - ultimaLista >= 5000){ pintarLista(ahora); ultimaLista = ahora; }
    pintarGuia(ahora);
    txt("lugarTxt", textoLugar() + " · " + hora(ahora));
  } catch(e){
    txt("gAviso", "error del buscador: " + e.message);
  }
}

// "¡Lo tengo!": el planeta está centrado en el ocular => lo que marca el
// sensor debería ser la posición calculada. La diferencia es el error del
// sensor/montaje, y se corrige para todo lo que sigue.
var DIF_MAX_LOTENGO = 15;   // grados: más que esto casi seguro NO es ese planeta
var nota = "", notaHasta = 0;
function avisar(t){ nota = t; notaHasta = Date.now() + 6000; actualizarBuscador(); }
function loTengo(){
  if (!elegido || !nombreDe(elegido)) return;
  if (altRaw === null || altSensor === null){ avisar("Sin lectura del sensor: espera a que diga “conectado”."); return; }
  var p = Astro.posicion(elegido, Date.now(), lugar);
  if (p.alt < 0){ avisar(nombreDe(elegido) + " está bajo el horizonte."); return; }
  var dif = altSensor - p.alt;
  if (Math.abs(dif) > DIF_MAX_LOTENGO){
    avisar("No coincide: el tubo está " + Math.abs(dif).toFixed(0) + "° " + (dif > 0 ? "arriba" : "abajo") +
           " de " + nombreDe(elegido) + ". ¿Seguro que es ese? Centra el planeta y vuelve a tocar.");
    return;
  }
  offsetAlt = altRaw - p.alt; altSensor = p.alt;
  if (azRaw !== null){ offsetAz = azRaw - p.az; azSensor = p.az; }
  calCon = nombreDe(elegido);
  guardarCal(); mostrarCal();
  avisar("Calibrado con " + calCon + " (" + (dif >= 0 ? "-" : "+") + Math.abs(dif).toFixed(1) +
         "°). Los siguientes saldrán más precisos.");
}

function cambiarLugar(){
  var r;
  try { r = window.prompt("Tu ubicación: latitud, longitud (oeste NEGATIVO), altura en m.\n" +
                          "Ejemplo: 19.60, -99.05, 2240", lugar.lat + ", " + lugar.lon + ", " + lugar.h); }
  catch(e){ return; }
  if (r === null || r === undefined) return;
  var p = String(r).split(",");
  var o = { lat: parseFloat(p[0]), lon: parseFloat(p[1]), h: p.length > 2 ? parseFloat(p[2]) : lugar.h };
  if (!lugarValido(o)){ txt("gAviso", "ubicación no válida: usa  latitud, longitud  (ej. 19.60, -99.05)"); return; }
  lugar = o; guardar("tpx_lugar", JSON.stringify(o));
  ultimaLista = 0; actualizarBuscador();
}

function engancharBuscador(){
  var l = $("lista");
  if (l) l.onclick = function(e){
    var t = e && e.target;
    while (t && t !== l && !(t.getAttribute && t.getAttribute("data-obj"))) t = t.parentNode;
    if (t && t !== l && t.getAttribute) elegir(t.getAttribute("data-obj"));
  };
  var lt = $("btnLoTengo"); if (lt) lt.onclick = loTengo;
  var c = $("cambiarLugar");
  if (c) c.onclick = function(e){ if (e && e.preventDefault) e.preventDefault(); cambiarLugar(); };
  ultimaLista = 0; actualizarBuscador();
}

// Botón y video se enganchan cuando el DOM existe (y otra vez en "load").
function enganchar(){
  var b = $("btnCero"); if (b) b.onclick = ponerCero;
  mostrarCal();
  txt("ver", "pág " + VERSION);
  engancharBuscador();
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

    <section class="buscador" id="buscador">
      <div class="etiqueta">Buscar planeta</div>
      <div class="guia oculto" id="guia">
        <div class="gnombre" id="gNombre">—</div>
        <div class="gcoord" id="gCoord"></div>
        <div class="gflecha" id="gAlt">—</div>
        <div class="gaz" id="gAz"></div>
        <div class="gaviso" id="gAviso"></div>
        <button id="btnLoTengo" class="btncero lotengo oculto">¡Lo tengo! (está centrado)</button>
      </div>
      <div class="lista" id="lista"></div>
      <div class="lugar"><span id="lugarTxt">—</span> · <a id="cambiarLugar" href="#">cambiar ubicación</a></div>
    </section>
  </main>

  <footer>
    <span id="infoIzq">—</span>
    <span id="hz">— Hz</span>
    <span id="ver" class="pill">pág v8</span>
  </footer>

  <!-- Video diminuto, mudo e invisible: mantiene la pantalla despierta en http. -->
  <video id="nosleep" muted playsinline loop preload="auto" tabindex="-1" aria-hidden="true">
    <source type="video/webm" src="data:video/webm;base64,GkXfo59ChoEBQveBAULygQRC84EIQoKEd2VibUKHgQJChYECGFOAZwEAAAAAAAH9EU2bdLpNu4tTq4QVSalmU6yBoU27i1OrhBZUrmtTrIHYTbuMU6uEElTDZ1OsggEeTbuMU6uEHFO7a1OsggHn7AEAAAAAAABZAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAVSalmsirXsYMPQkBNgI1MYXZmNjAuMTYuMTAwV0GNTGF2ZjYwLjE2LjEwMESJiECPQAAAAAAAFlSua8GuAQAAAAAAADjXgQFzxYgulFmPBXBje5yBACK1nIN1bmSIgQCGhVZfVlA4g4EBI+ODhDuaygDgibCBgLqBgJqBAhJUw2f8c3OgY8CAZ8iaRaOHRU5DT0RFUkSHjUxhdmY2MC4xNi4xMDBzc9ZjwItjxYgulFmPBXBje2fIoUWjh0VOQ09ERVJEh5RMYXZjNjAuMzEuMTAyIGxpYnZweGfIoUWjiERVUkFUSU9ORIeTMDA6MDA6MDEuMDAwMDAwMDAwAB9DtnXD54EAo76BAACAkAUAnQEqgACAAAPHCIWFiJmEiBUCAAYoDwh1VJruIdVSa7iHVUmu4h1VJruIdVSa7iHVUfgA/vcIgBxTu2uRu4+zgQC3iveBAfGCAZ/wgQM=">
    <source type="video/mp4" src="data:video/mp4;base64,AAAAIGZ0eXBpc29tAAACAGlzb21pc28yYXZjMW1wNDEAAAMPbW9vdgAAAGxtdmhkAAAAAAAAAAAAAAAAAAAD6AAAA+gAAQAAAQAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgAAAjl0cmFrAAAAXHRraGQAAAADAAAAAAAAAAAAAAABAAAAAAAAA+gAAAAAAAAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAIAAAACAAAAAAAAkZWR0cwAAABxlbHN0AAAAAAAAAAEAAAPoAAAAAAABAAAAAAGxbWRpYQAAACBtZGhkAAAAAAAAAAAAAAAAAABAAAAAQABVxAAAAAAALWhkbHIAAAAAAAAAAHZpZGUAAAAAAAAAAAAAAABWaWRlb0hhbmRsZXIAAAABXG1pbmYAAAAUdm1oZAAAAAEAAAAAAAAAAAAAACRkaW5mAAAAHGRyZWYAAAAAAAAAAQAAAAx1cmwgAAAAAQAAARxzdGJsAAAAuHN0c2QAAAAAAAAAAQAAAKhhdmMxAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAAIAAgABIAAAASAAAAAAAAAABFUxhdmM2MC4zMS4xMDIgbGlieDI2NAAAAAAAAAAAAAAAGP//AAAALmF2Y0MBQsAK/+EAF2dCwAraCBGwEQAAAwABAAADAAIPEiagAQAEaM48gAAAABBwYXNwAAAAAQAAAAEAAAAUYnRydAAAAAAAABYIAAAWCAAAABhzdHRzAAAAAAAAAAEAAAABAABAAAAAABxzdHNjAAAAAAAAAAEAAAABAAAAAQAAAAEAAAAUc3RzegAAAAAAAALBAAAAAQAAABRzdGNvAAAAAAAAAAEAAAM/AAAAYnVkdGEAAABabWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAbWRpcmFwcGwAAAAAAAAAAAAAAAAtaWxzdAAAACWpdG9vAAAAHWRhdGEAAAABAAAAAExhdmY2MC4xNi4xMDAAAAAIZnJlZQAAAsltZGF0AAACegYF//923EXpvebZSLeWLNgg2SPu73gyNjQgLSBjb3JlIDE2NCByMzEwOCAzMWUxOWY5IC0gSC4yNjQvTVBFRy00IEFWQyBjb2RlYyAtIENvcHlsZWZ0IDIwMDMtMjAyMyAtIGh0dHA6Ly93d3cudmlkZW9sYW4ub3JnL3gyNjQuaHRtbCAtIG9wdGlvbnM6IGNhYmFjPTAgcmVmPTEgZGVibG9jaz0xOjA6MCBhbmFseXNlPTB4MToweDEgbWU9aGV4IHN1Ym1lPTIgcHN5PTEgcHN5X3JkPTEuMDA6MC4wMCBtaXhlZF9yZWY9MCBtZV9yYW5nZT0xNiBjaHJvbWFfbWU9MSB0cmVsbGlzPTAgOHg4ZGN0PTAgY3FtPTAgZGVhZHpvbmU9MjEsMTEgZmFzdF9wc2tpcD0xIGNocm9tYV9xcF9vZmZzZXQ9MCB0aHJlYWRzPTMgbG9va2FoZWFkX3RocmVhZHM9MSBzbGljZWRfdGhyZWFkcz0wIG5yPTAgZGVjaW1hdGU9MSBpbnRlcmxhY2VkPTAgYmx1cmF5X2NvbXBhdD0wIHN0aXRjaGFibGU9MSBjb25zdHJhaW5lZF9pbnRyYT0wIGJmcmFtZXM9MCB3ZWlnaHRwPTAga2V5aW50PTI1MCBrZXlpbnRfbWluPTEgc2NlbmVjdXQ9NDAgaW50cmFfcmVmcmVzaD0wIHJjX2xvb2thaGVhZD0xMCByYz1jcmYgbWJ0cmVlPTEgY3JmPTIzLjAgcWNvbXA9MC42MCBxcG1pbj0wIHFwbWF4PTY5IHFwc3RlcD00IGlwX3JhdGlvPTEuNDAgYXE9MToxLjAwAIAAAAA/ZYiEBj///w9FAAFC3ycnJycnJyddddddddddddddddddddddddddddddddddddddddddddddddddddddddeA">
  </video>

</body>
</html>
)PAGINA";
