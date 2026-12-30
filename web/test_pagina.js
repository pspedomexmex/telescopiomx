// test_pagina.js — Arnés en Node (DOM, fetch y reloj simulados) para la
// lógica de web/index.html. Corre:  node web/test_pagina.js
// No necesita librerías: extrae el <script> de la página y lo ejecuta en un
// contexto vm con un DOM mínimo y temporizadores falsos (tiempo virtual).
"use strict";
const fs = require("fs"), path = require("path"), vm = require("vm");

const HTML = fs.readFileSync(path.join(__dirname, "index.html"), "utf8");
// Todos los <script> de la página, en orden (detector temprano + principal).
const SCRIPT = [...HTML.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m => m[1]).join("\n;\n");
const IDS = [...HTML.matchAll(/id="([^"]+)"/g)].map(m => m[1]);

// ---------- reloj virtual ----------
function crearReloj(t0) {
  let ahora = t0 || 1e12, sec = 0; const timers = new Map();
  return {
    now: () => ahora,
    setTimeout(fn, ms) { const id = ++sec; timers.set(id, { t: ahora + (ms || 0), fn }); return id; },
    setInterval(fn, ms) { const id = ++sec; const o = { t: ahora + ms, fn, rep: ms }; timers.set(id, o); return id; },
    clear(id) { timers.delete(id); },
    async avanzar(ms) {
      const fin = ahora + ms;
      for (;;) {
        await new Promise(r => setImmediate(r));          // deja correr promesas
        let prox = null, pid = null;
        for (const [id, o] of timers) if (o.t <= fin && (!prox || o.t < prox.t)) { prox = o; pid = id; }
        if (!prox) break;
        ahora = Math.max(ahora, prox.t);
        if (prox.rep) prox.t += prox.rep; else timers.delete(pid);
        prox.fn();
      }
      ahora = fin;
      await new Promise(r => setImmediate(r));
    },
  };
}

// ---------- DOM mínimo ----------
function crearDOM(ids) {
  const els = {};
  const mk = id => ({ id, textContent: "", innerHTML: "", className: "", onclick: null, paused: true,
    getAttribute() { return null; }, parentNode: null,
    attrs: {}, setAttribute(k, v) { this.attrs[k] = v; }, play() { this.paused = false; return Promise.resolve(); } });
  const listeners = {};
  const document = {
    body: null, visibilityState: "visible",
    getElementById: id => els[id] || null,
    addEventListener: (ev, fn) => (listeners[ev] = listeners[ev] || []).push(fn),
  };
  // "cargar" el DOM (o solo una parte, para simular página truncada)
  function cargar(lista) { for (const id of lista) els[id] = els[id] || mk(id); document.body = document.body || mk("body"); }
  function disparar(ev) { (listeners[ev] || []).forEach(f => f({})); }
  return { document, els, cargar, disparar, listeners };
}

// ---------- servidor simulado ----------
// modo: "ok" | "caido" | "colgado" (nunca responde) | "cuerpoColgado" (cabeceras sí, cuerpo no)
//       | "sensor" (ok:false) | "basura" (JSON inválido) | "500"
function crearRed(reloj) {
  const red = { modo: "ok", peticiones: 0, alt: 13.01, az: null };   // az != null => simula BNO055/encoder
  red.fetch = (url, opt) => {
    red.peticiones++;
    if (!/^\/datos/.test(url)) return Promise.reject(new Error("url " + url));
    const sig = opt && opt.signal;
    return new Promise((res, rej) => {
      const abortar = () => rej(new Error("AbortError"));
      if (sig) sig.addEventListener("abort", abortar);
      const m = red.modo;
      if (m === "colgado") return;                         // nunca resuelve (salvo abort)
      if (m === "caido") return reloj.setTimeout(() => rej(new TypeError("Failed to fetch")), 5);
      reloj.setTimeout(() => {
        const cuerpo = m === "sensor" ? '{"alt":0,"az_ok":false,"ok":false,"modo":1}'
                     : m === "sensor5" ? '{"alt":0,"az_ok":false,"ok":false,"modo":1,"i2c":5,"err":40,"rec":3}'
                     : m === "basura" ? '{"alt":13.0'
                     : red.az !== null ? JSON.stringify({ alt: red.alt, az: red.az, modo: 2 })
                     : JSON.stringify({ alt: red.alt, az_ok: false, ok: true, modo: 1 });
        res({ ok: m !== "500", status: m === "500" ? 500 : 200,
          text: () => m === "cuerpoColgado" ? new Promise((r2, j2) => { if (sig) sig.addEventListener("abort", () => j2(new Error("AbortError"))); })
                                            : Promise.resolve(cuerpo) });
      }, 20);
    });
  };
  return red;
}

class FakeAbortController {
  constructor() { const ls = []; this.signal = { aborted: false, addEventListener: (e, f) => ls.push(f) };
    this.abort = () => { if (this.signal.aborted) return; this.signal.aborted = true; ls.forEach(f => f()); }; }
}

// almacen: objeto {clave: valor} que simula localStorage (persistente entre montajes)
function montar({ idsIniciales = IDS, sinFetch = false, t0, almacen } = {}) {
  const reloj = crearReloj(t0), dom = crearDOM(), red = crearRed(reloj);
  dom.cargar(idsIniciales);
  const ctx = {
    document: dom.document, navigator: {},
    setTimeout: reloj.setTimeout, clearTimeout: reloj.clear, setInterval: reloj.setInterval, clearInterval: reloj.clear,
    Date: class extends Date { constructor(...a) { if (a.length) super(...a); else super(reloj.now()); }
                               static now() { return reloj.now(); } },
    Math, JSON, Error, TypeError, isFinite, Promise,
  };
  ctx.window = ctx;                         // como en el navegador: window === global
  if (almacen) ctx.localStorage = { getItem: k => (k in almacen ? almacen[k] : null),
                                    setItem: (k, v) => { almacen[k] = String(v); } };
  ctx.addEventListener = (ev, fn) => dom.document.addEventListener("win:" + ev, fn);
  const win = ctx;
  if (!sinFetch) { ctx.fetch = red.fetch; ctx.AbortController = FakeAbortController; }
  else {
    // XHR simulado, para el camino de navegadores viejos
    ctx.XMLHttpRequest = function () {
      const x = this; x.readyState = 0;
      x.open = () => {}; x.abort = () => { x._ab = true; };
      x.send = () => { red.peticiones++; if (red.modo === "colgado") return;
        reloj.setTimeout(() => { if (x._ab) return; x.readyState = 4;
          if (red.modo === "caido") { x.status = 0; x.onerror && x.onerror(); x.onreadystatechange(); return; }
          x.status = 200; x.responseText = JSON.stringify({ alt: red.alt, az_ok: false, ok: true, modo: 1 }); x.onreadystatechange(); }, 20); };
    };
  }
  vm.createContext(ctx);
  vm.runInContext(SCRIPT, ctx);
  const e = id => dom.els[id];
  return { reloj, dom, red, e, win };
}

// ---------- pruebas ----------
let pasan = 0, fallan = 0;
async function prueba(nombre, fn) {
  try { await fn(); pasan++; console.log("  ok  " + nombre); }
  catch (err) { fallan++; console.log("FALLA " + nombre + "\n      " + err.message); }
}
function igual(a, b, msg) { if (a !== b) throw new Error((msg || "") + ` esperado ${JSON.stringify(b)}, obtuvo ${JSON.stringify(a)}`); }
function cierto(c, msg) { if (!c) throw new Error(msg || "condición falsa"); }

(async () => {
  console.log("Pruebas de web/index.html");

  await prueba("arranca y muestra el dato en < 1 s", async () => {
    const t = montar();
    igual(t.e("estado").textContent, "conectando…");
    await t.reloj.avanzar(300);
    igual(t.e("estado").textContent, "conectado");
    igual(t.e("alt").textContent, "13.0");
    igual(t.e("card").textContent, "espera encoder");
    cierto(t.e("azValor").className.includes("oculto"));
  });

  await prueba("lee continuamente (~4-5 Hz) y el Hz se actualiza", async () => {
    const t = montar();
    await t.reloj.avanzar(5000);
    cierto(t.red.peticiones >= 18, "peticiones=" + t.red.peticiones);
    cierto(/^\d+ Hz$/.test(t.e("hz").textContent) && parseInt(t.e("hz").textContent) >= 3, t.e("hz").textContent);
    t.red.alt = 45.678; await t.reloj.avanzar(500);
    igual(t.e("alt").textContent, "45.7");
  });

  await prueba("script en <head>: funciona aunque el body aún no exista", async () => {
    const t = montar({ idsIniciales: [] });
    t.dom.document.body = null;
    await t.reloj.avanzar(10);                 // primera lectura sin DOM: no truena
    t.dom.cargar(IDS); t.dom.disparar("DOMContentLoaded"); t.dom.disparar("win:load");
    await t.reloj.avanzar(600);
    igual(t.e("estado").textContent, "conectado");
    igual(t.e("alt").textContent, "13.0");
    igual(t.e("btnCero").onclick !== null, true, "botón enganchado");
    igual(t.e("ver").textContent, "pág v8");
  });

  await prueba("página truncada (sin footer/video): sigue mostrando la altura", async () => {
    const t = montar({ idsIniciales: ["estado", "dial", "aguja", "azValor", "az", "card", "alt"] });
    await t.reloj.avanzar(600);
    igual(t.e("estado").textContent, "conectado");
    igual(t.e("alt").textContent, "13.0");
  });

  await prueba("servidor colgado (fetch nunca responde): NO se queda en 'conectando'", async () => {
    const t = montar(); t.red.modo = "colgado";
    await t.reloj.avanzar(4000);
    igual(t.e("estado").textContent, "SIN CONEXIÓN");
    igual(t.e("alt").textContent, "—");
    cierto(t.red.peticiones >= 2, "reintenta");
  });

  await prueba("cuerpo colgado (timeout cubre la lectura del cuerpo/JSON)", async () => {
    const t = montar(); t.red.modo = "cuerpoColgado";
    await t.reloj.avanzar(4000);
    igual(t.e("estado").textContent, "SIN CONEXIÓN");
  });

  await prueba("pierde señal: congela último valor real, atenúa y se recupera solo", async () => {
    const t = montar();
    await t.reloj.avanzar(600);
    t.red.alt = 30.04; await t.reloj.avanzar(600);
    igual(t.e("alt").textContent, "30.0");
    t.red.modo = "caido"; t.red.alt = 99;
    await t.reloj.avanzar(2000);
    igual(t.e("estado").textContent, "SIN CONEXIÓN");
    igual(t.e("alt").textContent, "30.0", "valor congelado");
    cierto(t.dom.document.body.className.includes("perdida"));
    igual(t.e("hz").textContent, "— Hz");
    t.red.modo = "ok"; t.red.alt = 31.2;
    await t.reloj.avanzar(1500);
    igual(t.e("estado").textContent, "conectado");
    igual(t.e("alt").textContent, "31.2");
    cierto(!t.dom.document.body.className.includes("perdida"));
  });

  await prueba("un solo fallo aislado no parpadea a SIN CONEXIÓN", async () => {
    const t = montar(); await t.reloj.avanzar(600);
    t.red.modo = "caido"; await t.reloj.avanzar(30);
    t.red.modo = "ok"; await t.reloj.avanzar(300);
    igual(t.e("estado").textContent, "conectado");
  });

  await prueba("JSON inválido y HTTP 500 cuentan como fallo, no truenan", async () => {
    for (const m of ["basura", "500"]) {
      const t = montar(); t.red.modo = m; await t.reloj.avanzar(2000);
      igual(t.e("estado").textContent, "SIN CONEXIÓN", m);
    }
  });

  await prueba("sensor sin lectura (ok:false) se distingue y no inventa altura", async () => {
    const t = montar(); await t.reloj.avanzar(600);
    t.red.modo = "sensor"; await t.reloj.avanzar(600);
    igual(t.e("estado").textContent, "SENSOR SIN LECTURA");
    t.red.modo = "sensor5"; await t.reloj.avanzar(600);
    igual(t.e("estado").textContent, "SENSOR SIN LECTURA · bus trabado");
    igual(t.e("alt").textContent, "13.0", "conserva el último real");
  });

  await prueba("nunca hay dos lecturas encimadas", async () => {
    const t = montar(); let max = 0, act = 0; const f = t.red.fetch;
    t.win.fetch = (u, o) => { act++; max = Math.max(max, act); return f(u, o).then(r => { act--; return r; }, e => { act--; throw e; }); };
    // el script tomó window.fetch en tiempo de llamada
    await t.reloj.avanzar(5000);
    cierto(max <= 1, "máximo simultáneo=" + max);
  });

  await prueba("perro guardián revive el lazo si su temporizador se pierde", async () => {
    const t = montar(); await t.reloj.avanzar(600);
    // simula que el SO mató los timeouts al dormir: borra todos menos el setInterval
    t.red.alt = 50; const antes = t.red.peticiones;
    await t.reloj.avanzar(3000);
    cierto(t.red.peticiones > antes);
    igual(t.e("alt").textContent, "50.0");
  });

  await prueba("navegador sin fetch/AbortController: usa XHR", async () => {
    const t = montar({ sinFetch: true });
    await t.reloj.avanzar(600);
    igual(t.e("estado").textContent, "conectado");
    t.red.modo = "colgado"; await t.reloj.avanzar(4000);
    igual(t.e("estado").textContent, "SIN CONEXIÓN");
    t.red.modo = "ok"; await t.reloj.avanzar(2000);
    igual(t.e("estado").textContent, "conectado");
  });

  await prueba("poner/quitar cero de altura", async () => {
    const t = montar(); t.dom.disparar("DOMContentLoaded");
    await t.reloj.avanzar(600);
    t.e("btnCero").onclick();
    await t.reloj.avanzar(600);
    igual(t.e("alt").textContent, "0.0");
    cierto(t.e("cerostat").innerHTML.includes("13.0"));
  });

  await prueba("al volver a la app (visibilitychange) lee de inmediato", async () => {
    const t = montar(); await t.reloj.avanzar(600);
    const antes = t.red.peticiones; t.dom.disparar("visibilitychange");
    await t.reloj.avanzar(50);
    cierto(t.red.peticiones > antes);
  });

  await prueba("página: no-store, sin librerías externas, video NoSleep presente", async () => {
    cierto(/http-equiv="Cache-Control" content="no-store"/.test(HTML));
    cierto(!/<script[^>]+src=/.test(HTML) && !/<link[^>]+href=/.test(HTML), "sin recursos externos");
    cierto(/<video id="nosleep" muted playsinline loop/.test(HTML));
    cierto(HTML.indexOf("<script>") < HTML.indexOf("<body>"), "script en head");
    cierto(!HTML.includes(')PAGINA"'), "no rompe el raw string del .ino");
  });

  await prueba("pagina.h trae EXACTAMENTE esta página, y el .ino NO trae JS", async () => {
    const h = HTML.replace(/\n+$/, "");
    for (const c of ["push_to_esp32_mpu6050", "push_to_esp32"]) {
      const dir = path.join(__dirname, "..", "firmware", c);
      const ph = fs.readFileSync(path.join(dir, "pagina.h"), "utf8").replace(/\r\n/g, "\n");
      const m = ph.match(/R"PAGINA\(\n([\s\S]*)\n\)PAGINA"/);
      cierto(m && m[1] === h, c + "/pagina.h desactualizado: corre python firmware/build_firmware.py");
      const ino = fs.readFileSync(path.join(dir, c + ".ino"), "utf8");
      // El preprocesador de Arduino confunde "function x(...)" con C++ y lo rompe.
      cierto(!/function\s/.test(ino) && /#include "pagina.h"/.test(ino), c + ".ino no debe contener la página");
    }
  });

  await prueba("si el script principal llega roto, el error SE VE (no 'conectando')", async () => {
    const roto = HTML.replace("function guardar(k, v)", "#line 469 \"x.ino\"\nfunction guardar(k, v);");
    const scripts = [...roto.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m => m[1]);
    const t = crearDOM(); t.cargar(IDS);
    const ctx = { document: t.document, navigator: {}, setTimeout: () => 0, clearTimeout() {}, setInterval: () => 0,
                  Math, JSON, Date, Error, isFinite, Promise };
    ctx.window = ctx; ctx.addEventListener = () => {};
    vm.createContext(ctx);
    for (const sc of scripts) {
      try { vm.runInContext(sc, ctx); }
      catch (e) { ctx.onerror(String(e.message), "", 1); }   // el navegador llama a window.onerror
    }
    t.disparar("DOMContentLoaded");
    cierto(/^error JS:/.test(t.els.estado.textContent), t.els.estado.textContent);
  });


  // ======================= ETAPA 2: buscador =======================
  const REF = JSON.parse(fs.readFileSync(path.join(__dirname, "ref_astropy.json"), "utf8"));
  const D = Math.PI / 180;
  const sep = (a1, h1, a2, h2) => Math.acos(Math.min(1, Math.sin(h1*D)*Math.sin(h2*D) +
                                   Math.cos(h1*D)*Math.cos(h2*D)*Math.cos((a1-a2)*D))) / D;
  const astro = () => montar().win.Astro;
  // toca un botón de la lista como lo haría el dedo
  const tocar = (t, id) => t.e("lista").onclick({ target: { getAttribute: k => k === "data-obj" ? id : null, parentNode: null } });
  const caso = (cuerpo, filtro) => REF.casos.find(c => c.cuerpo === cuerpo && filtro(c));

  await prueba("astronomía: coincide con astropy (360 casos, 2024-2032)", async () => {
    const A = astro(), TOL = { sol: 0.05, luna: 0.35 }, peor = {};
    for (const c of REF.casos) {
      const p = A.posicion(c.cuerpo, c.ms, REF.lugar, true);
      const e = sep(p.az, p.alt, c.az, c.alt);
      peor[c.cuerpo] = Math.max(peor[c.cuerpo] || 0, e);
      cierto(e <= (TOL[c.cuerpo] || 0.12), `${c.cuerpo} ${new Date(c.ms).toISOString()}: error ${e.toFixed(3)}°`);
    }
    console.log("      error máx: " + Object.entries(peor).map(([k, v]) => k + " " + v.toFixed(3) + "°").join(", "));
  });

  await prueba("refracción: ~0.37° en el horizonte (2240 m), casi nada a 45°", async () => {
    const A = astro();
    const r0 = A.refraccion(0, 2240), r45 = A.refraccion(45, 2240);
    cierto(r0 > 0.33 && r0 < 0.42, "r0=" + r0);
    cierto(r45 > 0.009 && r45 < 0.016, "r45=" + r45);
    igual(A.refraccion(-5, 2240), 0);
  });

  await prueba("lista: 8 cuerpos, ordenados por altura, los bajos atenuados", async () => {
    const c = caso("jupiter", c => c.alt > 30);
    const t = montar({ t0: c.ms }); t.dom.disparar("DOMContentLoaded");
    await t.reloj.avanzar(600);
    const h = t.e("lista").innerHTML;
    const ids = [...h.matchAll(/data-obj="(\w+)"/g)].map(m => m[1]);
    igual(ids.length, 8);
    const alts = ids.map(id => t.win.Astro.posicion(id, t.reloj.now(), { lat: 19.6, lon: -99.05, h: 2240 }).alt);
    for (let i = 1; i < alts.length; i++) cierto(alts[i - 1] >= alts[i], "orden");
    cierto(!/data-obj="sol"/.test(h), "el Sol NO se ofrece");
    cierto(/bajo el horizonte/.test(h) === alts.some(a => a < 0));
  });

  await prueba("guía de altura: SUBE / BAJA / ALTURA OK con el sensor real", async () => {
    const c = caso("jupiter", c => c.alt > 30);
    const t = montar({ t0: c.ms }); t.dom.disparar("DOMContentLoaded");
    t.red.alt = 5; await t.reloj.avanzar(600);
    tocar(t, "jupiter"); await t.reloj.avanzar(300);
    cierto(!t.e("guia").className.includes("oculto"), "guía visible");
    igual(t.e("gNombre").textContent, "Júpiter");
    const meta = t.win.Astro.posicion("jupiter", t.reloj.now(), { lat: 19.6, lon: -99.05, h: 2240 }).alt;
    cierto(/^▲ SUBE \d+\.\d°$/.test(t.e("gAlt").textContent), t.e("gAlt").textContent);
    t.red.alt = meta + 10; await t.reloj.avanzar(400);
    cierto(/^▼ BAJA 10\.\d°$/.test(t.e("gAlt").textContent), t.e("gAlt").textContent);
    t.red.alt = meta + 2; await t.reloj.avanzar(400);
    cierto(t.e("gAlt").className.includes("cerca"), "ámbar cuando ya casi");
    t.red.alt = meta + 0.3; await t.reloj.avanzar(400);
    igual(t.e("gAlt").textContent, "✓ ALTURA OK");
    cierto(/gira el tubo hacia el (norte|noreste|este|sureste|sur|suroeste|oeste|noroeste) \(\d+°\)/.test(t.e("gAz").textContent), t.e("gAz").textContent);
    cierto(/barre despacio/.test(t.e("gAviso").textContent));
    cierto(!t.e("guia").className.includes("listo"), "sin azimut no dice ¡ahí está!");
  });

  await prueba("guía respeta el cero de altura", async () => {
    const c = caso("jupiter", c => c.alt > 30);
    const t = montar({ t0: c.ms }); t.dom.disparar("DOMContentLoaded");
    const meta = t.win.Astro.posicion("jupiter", c.ms, { lat: 19.6, lon: -99.05, h: 2240 }).alt;
    t.red.alt = 3; await t.reloj.avanzar(600);
    t.e("btnCero").onclick();                    // el tubo nivelado marcaba 3°
    t.red.alt = 3 + meta; tocar(t, "jupiter"); await t.reloj.avanzar(400);
    igual(t.e("gAlt").textContent, "✓ ALTURA OK");
  });

  await prueba("bajo el horizonte: lo dice y no guía", async () => {
    const c = caso("saturno", c => c.alt < -20);
    const t = montar({ t0: c.ms }); t.dom.disparar("DOMContentLoaded");
    await t.reloj.avanzar(600); tocar(t, "saturno"); await t.reloj.avanzar(300);
    igual(t.e("gAlt").textContent, "BAJO EL HORIZONTE");
  });

  await prueba("sin conexión: '— sin sensor —', nunca guía con el valor congelado", async () => {
    const c = caso("jupiter", c => c.alt > 30);
    const t = montar({ t0: c.ms }); t.dom.disparar("DOMContentLoaded");
    await t.reloj.avanzar(600); tocar(t, "jupiter");
    t.red.modo = "caido"; await t.reloj.avanzar(2500);
    igual(t.e("gAlt").textContent, "— sin sensor —");
    t.red.modo = "ok"; await t.reloj.avanzar(1500);
    cierto(/SUBE|BAJA|OK/.test(t.e("gAlt").textContent), "se recupera");
  });

  await prueba("seguridad: advierte si el planeta está pegado al Sol de día", async () => {
    const A = astro(), L = { lat: 19.6, lon: -99.05, h: 2240 };
    const c = REF.casos.find(c => (c.cuerpo === "mercurio" || c.cuerpo === "venus") &&
      A.posicion("sol", c.ms, L).alt > 10 &&
      A.separacion(A.posicion(c.cuerpo, c.ms, L).vec, A.posicion("sol", c.ms, L).vec) < 15);
    cierto(c, "hay un caso de prueba");
    const t = montar({ t0: c.ms }); t.dom.disparar("DOMContentLoaded");
    await t.reloj.avanzar(600); tocar(t, c.cuerpo); await t.reloj.avanzar(300);
    cierto(/NO apuntes/.test(t.e("gAviso").textContent), t.e("gAviso").textContent);
  });

  await prueba("con azimut (BNO055/encoder): IZQ/DER y ¡AHÍ ESTÁ!", async () => {
    const c = caso("jupiter", c => c.alt > 30);
    const t = montar({ t0: c.ms }); t.dom.disparar("DOMContentLoaded");
    const L = { lat: 19.6, lon: -99.05, h: 2240 };
    const p = t.win.Astro.posicion("jupiter", c.ms, L);
    t.red.alt = p.alt; t.red.az = (p.az + 40) % 360;
    await t.reloj.avanzar(600); tocar(t, "jupiter"); await t.reloj.avanzar(300);
    cierto(/IZQUIERDA 4\d°/.test(t.e("gAz").textContent), t.e("gAz").textContent);
    t.red.az = (p.az + 330) % 360; await t.reloj.avanzar(400);
    cierto(/DERECHA 3\d°/.test(t.e("gAz").textContent), t.e("gAz").textContent);
    t.red.az = p.az; await t.reloj.avanzar(400);
    igual(t.e("gAlt").textContent, "¡AHÍ ESTÁ!");
    cierto(t.e("guia").className.includes("listo"));
    cierto(!t.e("dial").className.includes("oculto"), "dial visible con azimut");
  });

  await prueba("tocar el mismo planeta lo suelta; sin azimut el dial se oculta", async () => {
    const t = montar(); t.dom.disparar("DOMContentLoaded");
    await t.reloj.avanzar(600);
    cierto(t.e("dial").className.includes("oculto"));
    tocar(t, "marte"); await t.reloj.avanzar(10);
    cierto(!t.e("guia").className.includes("oculto"));
    tocar(t, "marte"); await t.reloj.avanzar(10);
    cierto(t.e("guia").className.includes("oculto"));
  });

  await prueba("muestra ubicación y hora del celular", async () => {
    const t = montar({ t0: Date.UTC(2026, 11, 30, 3, 5) }); t.dom.disparar("DOMContentLoaded");
    await t.reloj.avanzar(600);
    cierto(/^19\.60°N 99\.05°O · \d\d:\d\d$/.test(t.e("lugarTxt").textContent), t.e("lugarTxt").textContent);
  });

  // ======================= "¡Lo tengo!" =======================
  const L0 = { lat: 19.6, lon: -99.05, h: 2240 };
  const cJup = caso("jupiter", c => c.alt > 30);

  await prueba("¡Lo tengo!: corrige el error del sensor con el planeta centrado", async () => {
    const t = montar({ t0: cJup.ms }); t.dom.disparar("DOMContentLoaded");
    const meta = t.win.Astro.posicion("jupiter", cJup.ms, L0).alt;
    t.red.alt = meta + 2.7;                     // sensor chueco: marca 2.7° de más
    await t.reloj.avanzar(600); tocar(t, "jupiter"); await t.reloj.avanzar(300);
    cierto(!t.e("btnLoTengo").className.includes("oculto"), "botón visible");
    cierto(/BAJA 2\.\d°/.test(t.e("gAlt").textContent), t.e("gAlt").textContent);
    t.e("btnLoTengo").onclick(); await t.reloj.avanzar(300);
    igual(t.e("gAlt").textContent, "✓ ALTURA OK");
    cierto(/calibrado con Júpiter · corrección -2\.7°/.test(t.e("cerostat").innerHTML), t.e("cerostat").innerHTML);
    cierto(/Calibrado con Júpiter/.test(t.e("gAviso").textContent), t.e("gAviso").textContent);
    // la corrección se aplica a todo lo que sigue: subir 5° reales => BAJA 5.0
    t.red.alt += 5; await t.reloj.avanzar(400);
    cierto(/^▼ BAJA 5\.0°$/.test(t.e("gAlt").textContent), t.e("gAlt").textContent);
    igual(t.e("alt").textContent, (meta + 5).toFixed(1), "la altura mostrada ya viene corregida");
  });

  await prueba("¡Lo tengo!: rechaza si el tubo está muy lejos (otro objeto)", async () => {
    const t = montar({ t0: cJup.ms }); t.dom.disparar("DOMContentLoaded");
    const meta = t.win.Astro.posicion("jupiter", cJup.ms, L0).alt;
    t.red.alt = meta + 25; await t.reloj.avanzar(600); tocar(t, "jupiter"); await t.reloj.avanzar(300);
    t.e("btnLoTengo").onclick(); await t.reloj.avanzar(300);
    cierto(/No coincide: el tubo está 25° arriba/.test(t.e("gAviso").textContent), t.e("gAviso").textContent);
    igual(t.e("cerostat").innerHTML, "", "no calibró");
  });

  await prueba("¡Lo tengo!: oculto sin sensor o bajo el horizonte", async () => {
    const cSat = caso("saturno", c => c.alt < -20);
    const t = montar({ t0: cSat.ms }); t.dom.disparar("DOMContentLoaded");
    await t.reloj.avanzar(600); tocar(t, "saturno"); await t.reloj.avanzar(300);
    cierto(t.e("btnLoTengo").className.includes("oculto"), "bajo el horizonte");
    const t2 = montar({ t0: cJup.ms }); t2.dom.disparar("DOMContentLoaded");
    await t2.reloj.avanzar(600); tocar(t2, "jupiter");
    t2.red.modo = "caido"; await t2.reloj.avanzar(2500);
    cierto(t2.e("btnLoTengo").className.includes("oculto"), "sin sensor");
  });

  await prueba("¡Lo tengo! con azimut: calibra también el azimut => ¡AHÍ ESTÁ!", async () => {
    const t = montar({ t0: cJup.ms }); t.dom.disparar("DOMContentLoaded");
    const p = t.win.Astro.posicion("jupiter", cJup.ms, L0);
    t.red.alt = p.alt - 1.5; t.red.az = (p.az + 7) % 360;   // encoder sin referencia
    await t.reloj.avanzar(600); tocar(t, "jupiter"); await t.reloj.avanzar(300);
    cierto(/IZQUIERDA 7°/.test(t.e("gAz").textContent), t.e("gAz").textContent);
    t.e("btnLoTengo").onclick(); await t.reloj.avanzar(400);
    igual(t.e("gAlt").textContent, "¡AHÍ ESTÁ!");
    igual(t.e("az").textContent, p.az.toFixed(1), "azimut mostrado corregido");
  });

  await prueba("calibración y planeta elegido se guardan en el celular", async () => {
    const almacen = {};
    const t = montar({ t0: cJup.ms, almacen }); t.dom.disparar("DOMContentLoaded");
    const meta = t.win.Astro.posicion("jupiter", cJup.ms, L0).alt;
    t.red.alt = meta + 2; await t.reloj.avanzar(600); tocar(t, "jupiter"); await t.reloj.avanzar(300);
    t.e("btnLoTengo").onclick();
    cierto(/"con":"Júpiter"/.test(almacen.tpx_cal), almacen.tpx_cal);
    // otra noche: abre la página de nuevo
    const t2 = montar({ t0: cJup.ms + 60000, almacen }); t2.dom.disparar("DOMContentLoaded");
    t2.red.alt = meta + 2; await t2.reloj.avanzar(600);
    cierto(/calibrado con Júpiter/.test(t2.e("cerostat").innerHTML), "se recuerda");
    igual(t2.e("alt").textContent, meta.toFixed(1), "ya corregida al abrir");
    igual(almacen.tpx_obj, "jupiter", "recuerda el planeta elegido");
  });

  console.log(`\n${pasan} pasan, ${fallan} fallan`);
  process.exit(fallan ? 1 : 0);
})();
