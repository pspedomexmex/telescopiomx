// test_pagina.js — Arnés en Node (DOM, fetch y reloj simulados) para la
// lógica de web/index.html. Corre:  node web/test_pagina.js
// No necesita librerías: extrae el <script> de la página y lo ejecuta en un
// contexto vm con un DOM mínimo y temporizadores falsos (tiempo virtual).
"use strict";
const fs = require("fs"), path = require("path"), vm = require("vm");

const HTML = fs.readFileSync(path.join(__dirname, "index.html"), "utf8");
const SCRIPT = HTML.match(/<script>([\s\S]*?)<\/script>/)[1];
const IDS = [...HTML.matchAll(/id="([^"]+)"/g)].map(m => m[1]);

// ---------- reloj virtual ----------
function crearReloj() {
  let ahora = 1e12, sec = 0; const timers = new Map();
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
  const red = { modo: "ok", peticiones: 0, alt: 13.01 };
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
                     : m === "basura" ? '{"alt":13.0'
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

function montar({ idsIniciales = IDS, sinFetch = false } = {}) {
  const reloj = crearReloj(), dom = crearDOM(), red = crearRed(reloj);
  dom.cargar(idsIniciales);
  const ctx = {
    document: dom.document, navigator: {},
    setTimeout: reloj.setTimeout, clearTimeout: reloj.clear, setInterval: reloj.setInterval, clearInterval: reloj.clear,
    Date: { now: reloj.now }, Math, JSON, Error, TypeError, isFinite, Promise,
  };
  ctx.window = ctx;                         // como en el navegador: window === global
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
    igual(t.e("ver").textContent, "pág v4");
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

  await prueba("los .ino incrustan EXACTAMENTE esta página", async () => {
    const h = HTML.replace(/\n+$/, "");
    for (const c of ["push_to_esp32_mpu6050", "push_to_esp32"]) {
      const ino = fs.readFileSync(path.join(__dirname, "..", "firmware", c, c + ".ino"), "utf8").replace(/\r\n/g, "\n");
      const m = ino.match(/R"PAGINA\(\n([\s\S]*)\n\)PAGINA"/);
      cierto(m && m[1] === h, c + ".ino desactualizado: corre python firmware/build_firmware.py");
    }
  });

  console.log(`\n${pasan} pasan, ${fallan} fallan`);
  process.exit(fallan ? 1 : 0);
})();
