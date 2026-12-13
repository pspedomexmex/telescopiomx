#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
push_to.py — Núcleo del telescopio push-to con guía en vivo.

Toda la astronomía vive aquí (Python); el ESP32 solo mide y envía az/alt
"crudos". Este archivo:
  - calcula dónde está un objeto para tu lugar y hora (astropy),
  - calibra la montura con 2 o más estrellas (algoritmo de Kabsch),
  - estima el cero de altura con 3 o más estrellas,
  - te dice cuánto mover el tubo (indicación de guía),
  - valida de forma segura todo lo que llega del ESP32 (serie o WiFi),
  - trae un simulador para practicar sin hardware.

Diseñado para funcionar SIN internet una vez instalado.

Prácticas de seguridad incluidas (ver README):
  - toda entrada externa se valida por tamaño, tipo y rango antes de usarse;
  - una calibración guardada se verifica al cargarla (rotación válida);
  - sin claves en el código.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
import time
from dataclasses import dataclass, field
from typing import Optional

import numpy as np

# ------------------------------------------------------------------
# astropy es la única dependencia "pesada". Se importa de forma perezosa
# para que las pruebas de geometría puedan correr aunque no esté instalado,
# y para que el arranque del simulador sea más rápido.
# ------------------------------------------------------------------
_ASTROPY = None


def _astropy():
    """Importa astropy una sola vez y lo cachea."""
    global _ASTROPY
    if _ASTROPY is None:
        import astropy.units as u
        from astropy.coordinates import SkyCoord, EarthLocation, AltAz, get_body
        from astropy.time import Time
        _ASTROPY = dict(u=u, SkyCoord=SkyCoord, EarthLocation=EarthLocation,
                        AltAz=AltAz, get_body=get_body, Time=Time)
    return _ASTROPY


# ==================================================================
#  LÍMITES DE VALIDACIÓN (defensa en profundidad)
# ==================================================================
MAX_LINEA_BYTES = 256       # una línea JSON del ESP32 no debería pasar esto
AZ_MIN, AZ_MAX = -720.0, 720.0   # tolera varias vueltas antes de normalizar
ALT_MIN, ALT_MAX = -100.0, 100.0


# ==================================================================
#  GEOMETRÍA ESFÉRICA (sin dependencias externas)
# ==================================================================
def normalizar_az(az: float) -> float:
    """Lleva un azimut a [0, 360)."""
    return az % 360.0


def altaz_a_vector(az: float, alt: float) -> np.ndarray:
    """(azimut, altura) en grados -> vector unitario.

    x al norte, y al este, z al cenit. Con vectores, las rotaciones son una
    multiplicación de matrices y desaparecen los saltos entre 0° y 360°.
    """
    A = math.radians(az)
    h = math.radians(alt)
    return np.array([math.cos(h) * math.cos(A),
                     math.cos(h) * math.sin(A),
                     math.sin(h)])


def vector_a_altaz(v: np.ndarray) -> tuple[float, float]:
    """Vector (no necesariamente unitario) -> (azimut en [0,360), altura)."""
    x, y, z = float(v[0]), float(v[1]), float(v[2])
    r = math.sqrt(x * x + y * y + z * z)
    if r == 0.0:
        return 0.0, 0.0
    alt = math.degrees(math.asin(max(-1.0, min(1.0, z / r))))
    az = normalizar_az(math.degrees(math.atan2(y, x)))
    return az, alt


def diferencia_angular(a: float, b: float) -> float:
    """a - b llevado al rango (-180, 180]. Evita el salto 359°->0°."""
    d = (a - b + 180.0) % 360.0 - 180.0
    return d


def separacion(az1: float, alt1: float, az2: float, alt2: float) -> float:
    """Separación angular (grados) entre dos direcciones del cielo."""
    v1 = altaz_a_vector(az1, alt1)
    v2 = altaz_a_vector(az2, alt2)
    c = max(-1.0, min(1.0, float(np.dot(v1, v2))))
    return math.degrees(math.acos(c))


def _Rz(theta_deg: float) -> np.ndarray:
    """Rotación alrededor del eje vertical (cenit)."""
    t = math.radians(theta_deg)
    c, s = math.cos(t), math.sin(t)
    return np.array([[c, -s, 0.0],
                     [s,  c, 0.0],
                     [0.0, 0.0, 1.0]])


def _Rx(theta_deg: float) -> np.ndarray:
    t = math.radians(theta_deg)
    c, s = math.cos(t), math.sin(t)
    return np.array([[1.0, 0.0, 0.0],
                     [0.0, c, -s],
                     [0.0, s,  c]])


def _Ry(theta_deg: float) -> np.ndarray:
    t = math.radians(theta_deg)
    c, s = math.cos(t), math.sin(t)
    return np.array([[c, 0.0, s],
                     [0.0, 1.0, 0.0],
                     [-s, 0.0, c]])


# ==================================================================
#  LUGAR DEL OBSERVADOR
# ==================================================================
@dataclass
class Lugar:
    lat: float          # grados, norte positivo
    lon: float          # grados, este positivo (oeste negativo)
    altura_m: float = 0.0


def presion_estandar_hpa(altura_m: float) -> float:
    """Presión atmosférica aproximada (hPa) según la altitud (modelo ISA).

    Importa para la refracción: en CDMX (~2240 m) la presión es bastante
    menor que a nivel del mar, y astropy la usa para corregir cuánto
    "levanta" la atmósfera a los objetos cerca del horizonte.
    """
    return 1013.25 * (1.0 - 2.25577e-5 * altura_m) ** 5.25588


# ==================================================================
#  CATÁLOGO
# ==================================================================
# 18 estrellas brillantes (RA/Dec J2000, grados). mag = magnitud visual.
ESTRELLAS = {
    "sirio":      (101.28715, -16.71612, -1.46),
    "arturo":     (213.91530,  19.18241, -0.05),
    "arcturus":   (213.91530,  19.18241, -0.05),
    "vega":       (279.23473,  38.78369,  0.03),
    "capella":    ( 79.17232,  45.99799,  0.08),
    "rigel":      ( 78.63446,  -8.20164,  0.13),
    "procion":    (114.82549,   5.22499,  0.34),
    "betelgeuse": ( 88.79294,   7.40706,  0.50),
    "altair":     (297.69582,   8.86832,  0.76),
    "aldebaran":  ( 68.98017,  16.50930,  0.85),
    "spica":      (201.29825, -11.16132,  0.97),
    "antares":    (247.35192, -26.43200,  1.09),
    "polux":      (116.32896,  28.02620,  1.14),
    "fomalhaut":  (344.41269, -29.62224,  1.16),
    "deneb":      (310.35798,  45.28034,  1.25),
    "regulus":    (152.09296,  11.96721,  1.35),
    "castor":     (113.64947,  31.88828,  1.58),
    "bellatrix":  ( 81.28276,   6.34970,  1.64),
    "polar":      ( 37.95456,  89.26411,  1.98),
    "polaris":    ( 37.95456,  89.26411,  1.98),
}

# 5 objetos de cielo profundo fáciles para un 60 mm.
OBJETOS = {
    "m42": ( 83.82208,  -5.39111, "Nebulosa de Orión"),
    "m45": ( 56.75000,  24.11667, "Pléyades"),
    "m31": ( 10.68471,  41.26875, "Galaxia de Andrómeda"),
    "m44": (130.10000,  19.66700, "El Pesebre"),
    "m13": (250.42346,  36.46132, "Cúmulo de Hércules"),
}

# Cuerpos del Sistema Solar que astropy calcula con su efeméride integrada.
CUERPOS = {"luna", "mercurio", "venus", "marte", "jupiter", "saturno",
           "sol", "urano", "neptuno"}
_CUERPO_EN = {"luna": "moon", "mercurio": "mercury", "venus": "venus",
              "marte": "mars", "jupiter": "jupiter", "saturno": "saturn",
              "sol": "sun", "urano": "uranus", "neptuno": "neptune"}


def ra_dec_de(nombre: str) -> Optional[tuple[float, float]]:
    """RA/Dec J2000 (grados) de una estrella u objeto del catálogo, o None."""
    n = nombre.strip().lower()
    if n in ESTRELLAS:
        return ESTRELLAS[n][0], ESTRELLAS[n][1]
    if n in OBJETOS:
        return OBJETOS[n][0], OBJETOS[n][1]   # (ra, dec)
    return None


# ==================================================================
#  POSICIÓN DE UN OBJETO (astropy)
# ==================================================================
def posicion_objeto(nombre: str, lugar: Lugar, instante=None,
                    ra_dec: Optional[tuple[float, float]] = None,
                    refraccion: bool = True) -> tuple[float, float]:
    """(azimut, altura) aparentes del objeto para tu lugar e instante.

    - nombre: estrella/objeto del catálogo, o un cuerpo del sistema solar.
    - ra_dec: alternativa para dar coordenadas J2000 a mano (ra, dec) en grados.
    - refraccion: si True, astropy corrige la refracción con presión/temp.
    """
    ap = _astropy()
    u = ap["u"]
    t = ap["Time"].now() if instante is None else instante

    ubic = ap["EarthLocation"](lat=lugar.lat * u.deg, lon=lugar.lon * u.deg,
                               height=lugar.altura_m * u.m)

    kw = dict(obstime=t, location=ubic)
    if refraccion:
        kw.update(pressure=presion_estandar_hpa(lugar.altura_m) * u.hPa,
                  temperature=10 * u.deg_C, relative_humidity=0.5,
                  obswl=0.55 * u.micron)
    marco = ap["AltAz"](**kw)

    n = nombre.strip().lower()
    if ra_dec is not None:
        obj = ap["SkyCoord"](ra=ra_dec[0] * u.deg, dec=ra_dec[1] * u.deg,
                             frame="icrs")
    elif n in CUERPOS:
        obj = ap["get_body"](_CUERPO_EN[n], t, ubic)
    else:
        rd = ra_dec_de(n)
        if rd is None:
            raise ValueError(f"objeto desconocido: {nombre}")
        obj = ap["SkyCoord"](ra=rd[0] * u.deg, dec=rd[1] * u.deg, frame="icrs")

    aa = obj.transform_to(marco)
    return normalizar_az(float(aa.az.deg)), float(aa.alt.deg)


# ==================================================================
#  CALIBRACIÓN
# ==================================================================
@dataclass
class Calibracion:
    """Relaciona cielo real <-> lectura de los sensores.

        v_montura = R . v_cielo      y      alt_montura = alt_cruda + offset_alt

    R absorbe hacia dónde quedó el norte del encoder y la inclinación del
    trípode. offset_alt absorbe el cero del eje de altura (con acelerómetro ~0).
    """
    R: np.ndarray = field(default_factory=lambda: np.eye(3))
    offset_alt: float = 0.0
    error_rms: float = 0.0
    n_estrellas: int = 0

    def cielo_a_crudo(self, az: float, alt: float) -> tuple[float, float]:
        """Dónde deben marcar los sensores para un objeto del cielo."""
        az_m, alt_m = vector_a_altaz(self.R @ altaz_a_vector(az, alt))
        return az_m, alt_m - self.offset_alt

    def crudo_a_cielo(self, az_c: float, alt_c: float) -> tuple[float, float]:
        """A qué parte del cielo apunta ahora el tubo (según los sensores)."""
        v = altaz_a_vector(az_c, alt_c + self.offset_alt)
        return vector_a_altaz(self.R.T @ v)   # R ortogonal: R^-1 = R^T

    def es_valida(self) -> bool:
        """Una calibración legítima tiene R como rotación propia."""
        R = np.asarray(self.R, dtype=float)
        if R.shape != (3, 3):
            return False
        if not np.allclose(R @ R.T, np.eye(3), atol=1e-6):
            return False
        if not math.isclose(float(np.linalg.det(R)), 1.0, abs_tol=1e-6):
            return False
        return True


def _kabsch(cielo: np.ndarray, montura: np.ndarray) -> np.ndarray:
    """Mejor rotación R con  montura ~= R . cielo  (vectores N x 3).

    Solución de Wahba por SVD. La matriz diag(1,1,d) evita que salga un
    "espejo" (reflexión) en lugar de una rotación propia.
    """
    H = cielo.T @ montura                       # 3x3 = sum c_i m_i^T
    U, _, Vt = np.linalg.svd(H)
    d = np.sign(np.linalg.det(Vt.T @ U.T))
    return Vt.T @ np.diag([1.0, 1.0, d]) @ U.T


def _rms_rotacion(R: np.ndarray, cielo: np.ndarray, montura: np.ndarray,
                  pesos: Optional[np.ndarray] = None) -> float:
    """Error RMS (grados) entre montura y R.cielo, ponderado opcionalmente."""
    pred = (R @ cielo.T).T
    cosang = np.clip(np.sum(pred * montura, axis=1), -1.0, 1.0)
    ang = np.degrees(np.arccos(cosang))
    if pesos is None:
        return float(np.sqrt(np.mean(ang ** 2)))
    w = np.asarray(pesos, dtype=float)
    return float(np.sqrt(np.sum(w * ang ** 2) / np.sum(w)))


def _resolver_R_para_delta(cielo_az_alt, crudo_az_alt, delta: float):
    """Dado un offset de altura delta, arma los vectores y calcula R y su RMS.

    El crudo observado cumple:  altaz_a_vector(az_c, alt_c + delta) = R . v_cielo
    así que para cada delta probamos esa hipótesis y medimos cuánto encaja.
    """
    cielo = np.array([altaz_a_vector(a, h) for a, h in cielo_az_alt])
    montura = np.array([altaz_a_vector(ac, hc + delta) for ac, hc in crudo_az_alt])
    R = _kabsch(cielo, montura)
    return R, _rms_rotacion(R, cielo, montura)


def calibrar(pares_cielo, pares_crudo, estimar_offset=None) -> Calibracion:
    """Calcula la calibración a partir de estrellas alineadas.

    - pares_cielo: lista de (az, alt) reales (de astropy).
    - pares_crudo: lista de (az, alt) que marcaron los sensores.
    - estimar_offset: None => automático (se estima con 3+ estrellas).

    Con 2 estrellas se asume offset_alt = 0 (caso acelerómetro o tubo nivelado).
    Con 3+ se busca el offset_alt que minimiza el error.
    """
    if len(pares_cielo) != len(pares_crudo):
        raise ValueError("listas de distinto largo")
    n = len(pares_cielo)
    if n < 2:
        raise ValueError("se necesitan al menos 2 estrellas")

    if estimar_offset is None:
        estimar_offset = n >= 3

    if not estimar_offset:
        R, rms = _resolver_R_para_delta(pares_cielo, pares_crudo, 0.0)
        return Calibracion(R=R, offset_alt=0.0, error_rms=rms, n_estrellas=n)

    # Búsqueda gruesa de delta en [-15, 15] cada 0.5°, luego sección dorada.
    mejor_d, mejor_rms = 0.0, float("inf")
    d = -15.0
    while d <= 15.0 + 1e-9:
        _, rms = _resolver_R_para_delta(pares_cielo, pares_crudo, d)
        if rms < mejor_rms:
            mejor_rms, mejor_d = rms, d
        d += 0.5

    # Afinado por sección dorada alrededor del mejor delta grueso.
    lo, hi = mejor_d - 0.5, mejor_d + 0.5
    gr = (math.sqrt(5.0) - 1.0) / 2.0
    c = hi - gr * (hi - lo)
    dd = lo + gr * (hi - lo)
    fc = _resolver_R_para_delta(pares_cielo, pares_crudo, c)[1]
    fd = _resolver_R_para_delta(pares_cielo, pares_crudo, dd)[1]
    for _ in range(40):
        if fc < fd:
            hi, dd, fd = dd, c, fc
            c = hi - gr * (hi - lo)
            fc = _resolver_R_para_delta(pares_cielo, pares_crudo, c)[1]
        else:
            lo, c, fc = c, dd, fd
            dd = lo + gr * (hi - lo)
            fd = _resolver_R_para_delta(pares_cielo, pares_crudo, dd)[1]
    delta = (lo + hi) / 2.0
    R, rms = _resolver_R_para_delta(pares_cielo, pares_crudo, delta)
    return Calibracion(R=R, offset_alt=delta, error_rms=rms, n_estrellas=n)


def guardar_calibracion(cal: Calibracion, ruta: str) -> None:
    """Guarda la calibración en JSON."""
    datos = {"R": np.asarray(cal.R, dtype=float).tolist(),
             "offset_alt": float(cal.offset_alt),
             "error_rms": float(cal.error_rms),
             "n_estrellas": int(cal.n_estrellas)}
    tmp = ruta + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(datos, f)
    os.replace(tmp, ruta)   # escritura atómica


def cargar_calibracion(ruta: str) -> Calibracion:
    """Carga y VALIDA una calibración guardada.

    Se rechaza si R no es una rotación propia (R.R^T = I y det = +1) o si
    algún valor no es finito. Un archivo manipulado o corrupto no se usa.
    """
    with open(ruta, "r", encoding="utf-8") as f:
        datos = json.load(f)
    if not isinstance(datos, dict) or "R" not in datos:
        raise ValueError("archivo de calibración inválido")
    R = np.asarray(datos["R"], dtype=float)
    offset = float(datos.get("offset_alt", 0.0))
    if R.shape != (3, 3) or not np.all(np.isfinite(R)) or not math.isfinite(offset):
        raise ValueError("calibración con valores no finitos o mal formada")
    cal = Calibracion(R=R, offset_alt=offset,
                      error_rms=float(datos.get("error_rms", 0.0)),
                      n_estrellas=int(datos.get("n_estrellas", 0)))
    if not cal.es_valida():
        raise ValueError("R no es una rotación válida; calibración rechazada")
    return cal


# ==================================================================
#  INDICACIÓN DE GUÍA
# ==================================================================
@dataclass
class Indicacion:
    d_az: float      # + = girar a la derecha
    d_alt: float     # + = subir
    falta: float     # separación angular restante (grados)


def indicacion(cal: Calibracion, az_obj: float, alt_obj: float,
               az_crudo: float, alt_crudo: float) -> Indicacion:
    """Cuánto mover el tubo: +d_az = derecha, +d_alt = subir."""
    az_meta, alt_meta = cal.cielo_a_crudo(az_obj, alt_obj)
    d_az = diferencia_angular(az_meta, az_crudo)   # camino corto, sin salto 359->0
    d_alt = alt_meta - alt_crudo
    az_ahora, alt_ahora = cal.crudo_a_cielo(az_crudo, alt_crudo)
    falta = separacion(az_obj, alt_obj, az_ahora, alt_ahora)
    return Indicacion(d_az, d_alt, falta)


# ==================================================================
#  PARSER SEGURO DE LA LÍNEA DEL ESP32
# ==================================================================
def parsear_linea(linea) -> Optional[tuple[float, float]]:
    """Valida {"az":..,"alt":..} del ESP32; None si algo no cuadra.

    Rechaza: líneas demasiado largas, JSON mal formado, tipos incorrectos,
    NaN/infinito y valores fuera de rango físico. Nunca lanza excepción:
    un dato malo se descarta y el programa sigue.
    """
    if isinstance(linea, str):
        linea = linea.encode("utf-8", "replace")
    if not isinstance(linea, (bytes, bytearray)):
        return None
    if len(linea) > MAX_LINEA_BYTES:
        return None
    try:
        d = json.loads(linea.decode("utf-8"))
        az, alt = float(d["az"]), float(d["alt"])
    except (ValueError, KeyError, TypeError, UnicodeDecodeError, json.JSONDecodeError):
        return None
    if not (math.isfinite(az) and math.isfinite(alt)):
        return None
    if not (AZ_MIN <= az <= AZ_MAX and ALT_MIN <= alt <= ALT_MAX):
        return None
    return normalizar_az(az), alt


# ==================================================================
#  FUENTES DE LECTURA (hardware o simulador)
# ==================================================================
class FuenteSimulada:
    """Simula el ESP32: tú mueves un tubo "virtual" con el teclado.

    Guarda una posición cruda (az, alt) y la expone como parsear_linea.
    El comando 'sim AZ ALT' la fija; 'mover dAZ dALT' la cambia.
    """
    def __init__(self, az=0.0, alt=0.0):
        self.az = normalizar_az(az)
        self.alt = alt

    def leer(self) -> Optional[tuple[float, float]]:
        return normalizar_az(self.az), self.alt

    def fijar(self, az, alt):
        self.az, self.alt = normalizar_az(az), alt

    def mover(self, d_az, d_alt):
        self.az = normalizar_az(self.az + d_az)
        self.alt = max(-90.0, min(90.0, self.alt + d_alt))


class FuenteSerie:
    """Lee líneas JSON del ESP32 por USB (pyserial)."""
    def __init__(self, puerto, baud=115200, timeout=1.0):
        import serial  # import perezoso: solo si se usa hardware real
        self.ser = serial.Serial(puerto, baud, timeout=timeout)
        self.ultimo = None

    def leer(self) -> Optional[tuple[float, float]]:
        try:
            linea = self.ser.readline()
        except Exception:
            return self.ultimo
        r = parsear_linea(linea)
        if r is not None:
            self.ultimo = r
        return self.ultimo

    def enviar_comando(self, cmd: str):
        """Solo comandos de la lista cerrada; el ESP32 ignora lo demás."""
        if cmd in ("CERO_ALT", "CERO_AZ"):
            self.ser.write((cmd + "\n").encode("ascii"))


# ==================================================================
#  CAMPO DEL OCULAR (para traducir "falta" a campos visuales)
# ==================================================================
def campo_ocular_grados(focal_mm: float, ocular_mm: float,
                        campo_aparente: float = 50.0) -> float:
    """Campo real aproximado del ocular (grados)."""
    if ocular_mm <= 0 or focal_mm <= 0:
        return 1.0
    aumento = focal_mm / ocular_mm
    return campo_aparente / aumento


# ==================================================================
#  INTERFAZ DE LÍNEA DE COMANDOS
# ==================================================================
AYUDA = """Comandos:
  visibles                 estrellas del catálogo visibles ahora (alt > 10°)
  alinear NOMBRE           registra la estrella actual para calibrar
  calcular                 calcula la calibración con lo alineado
  ir NOMBRE                guía hacia un objeto (en bucle hasta Ctrl-C)
  donde                    a qué parte del cielo apunta el tubo ahora
  guardar / cargar         guarda o carga la calibración
  sim AZ ALT               (simulador) fija la posición cruda del tubo
  mover DAZ DALT           (simulador) mueve el tubo
  cero_az / cero_alt       (hardware) pone a cero el sensor
  ayuda  /  salir
"""


def _imprimir_visibles(lugar, limite_alt=10.0, maximo=12):
    vistos = []
    for nombre in list(ESTRELLAS):
        if nombre in ("arcturus", "polaris"):   # alias duplicados
            continue
        try:
            az, alt = posicion_objeto(nombre, lugar)
        except Exception:
            continue
        if alt > limite_alt:
            mag = ESTRELLAS[nombre][2]
            vistos.append((alt, nombre, az, mag))
    vistos.sort(reverse=True)
    print(f"  {'objeto':<12}{'mag':>6}  {'az':>8}  {'alt':>7}")
    for alt, nombre, az, mag in vistos[:maximo]:
        print(f"  {nombre:<12}{mag:>6.2f}  {az:>7.1f}°  {alt:>6.1f}°")


def repl(lugar: Lugar, fuente, focal_mm=700.0, ocular_mm=20.0,
         ruta_cal="calibracion.json"):
    """Bucle interactivo de la sesión."""
    cal = Calibracion()
    alineadas_cielo, alineadas_crudo = [], []
    campo = campo_ocular_grados(focal_mm, ocular_mm)
    print(f"push-to listo. Campo del ocular ~{campo:.2f}°. Escribe 'ayuda'.")

    while True:
        try:
            linea = input("push-to> ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            break
        if not linea:
            continue
        partes = linea.split()
        cmd = partes[0].lower()

        try:
            if cmd in ("salir", "exit", "quit"):
                break
            elif cmd in ("ayuda", "help", "?"):
                print(AYUDA)
            elif cmd == "visibles":
                _imprimir_visibles(lugar)
            elif cmd == "sim" and len(partes) == 3 and hasattr(fuente, "fijar"):
                fuente.fijar(float(partes[1]), float(partes[2]))
                print(f"  tubo en az {fuente.az:.1f}° alt {fuente.alt:.1f}°")
            elif cmd == "mover" and len(partes) == 3 and hasattr(fuente, "mover"):
                fuente.mover(float(partes[1]), float(partes[2]))
                print(f"  tubo en az {fuente.az:.1f}° alt {fuente.alt:.1f}°")
            elif cmd == "cero_alt" and hasattr(fuente, "enviar_comando"):
                fuente.enviar_comando("CERO_ALT"); print("  enviado CERO_ALT")
            elif cmd == "cero_az" and hasattr(fuente, "enviar_comando"):
                fuente.enviar_comando("CERO_AZ"); print("  enviado CERO_AZ")
            elif cmd == "alinear" and len(partes) == 2:
                nombre = partes[1]
                az_c, alt_c = fuente.leer()
                az_s, alt_s = posicion_objeto(nombre, lugar)
                alineadas_cielo.append((az_s, alt_s))
                alineadas_crudo.append((az_c, alt_c))
                print(f"  {nombre}: cielo az {az_s:.2f}° alt {alt_s:.2f}° | "
                      f"crudo az {az_c:.2f}° alt {alt_c:.2f}°  "
                      f"({len(alineadas_cielo)} alineada(s))")
            elif cmd == "calcular":
                if len(alineadas_cielo) < 2:
                    print("  faltan estrellas: alinea al menos 2.")
                    continue
                cal = calibrar(alineadas_cielo, alineadas_crudo)
                print(f"  Calibración con {cal.n_estrellas} estrella(s). "
                      f"Error medio: {cal.error_rms:.2f}°  "
                      f"Cero de altura: {cal.offset_alt:+.2f}°")
                if cal.error_rms > 1.0:
                    print("  OJO: error alto. Revisa sentido de giro de los "
                          "sensores o si una estrella quedó mal centrada.")
            elif cmd == "donde":
                az_c, alt_c = fuente.leer()
                az, alt = cal.crudo_a_cielo(az_c, alt_c)
                print(f"  apuntas a az {az:.2f}° alt {alt:.2f}°")
            elif cmd == "ir" and len(partes) == 2:
                _guiar(lugar, fuente, cal, partes[1], campo)
            elif cmd == "guardar":
                guardar_calibracion(cal, ruta_cal)
                print(f"  guardada en {ruta_cal}")
            elif cmd == "cargar":
                cal = cargar_calibracion(ruta_cal)
                print(f"  cargada: {cal.n_estrellas} estrella(s), "
                      f"error {cal.error_rms:.2f}°")
            else:
                print("  comando no reconocido. Escribe 'ayuda'.")
        except ValueError as e:
            print(f"  error: {e}")
        except Exception as e:                      # nunca tumbar la sesión
            print(f"  error inesperado: {e}")


def _guiar(lugar, fuente, cal, nombre, campo, periodo=0.4):
    """Muestra en vivo cuánto mover hasta caer dentro del ocular."""
    try:
        az_obj, alt_obj = posicion_objeto(nombre, lugar)
    except ValueError as e:
        print(f"  {e}"); return
    print(f"  guiando a {nombre}. Ctrl-C para parar.")
    try:
        while True:
            az_c, alt_c = fuente.leer()
            ind = indicacion(cal, az_obj, alt_obj, az_c, alt_c)
            lado = "derecha" if ind.d_az >= 0 else "izquierda"
            campos = ind.falta / campo if campo > 0 else 0
            print(f"  Sube {ind.d_alt:+5.2f}°  |  Gira a la {lado} "
                  f"{abs(ind.d_az):5.2f}°  |  Falta {ind.falta:5.2f}° "
                  f"(≈ {campos:.1f} campos)")
            if ind.falta < 0.5:
                print("  ¡Dentro del ocular!")
                break
            time.sleep(periodo)
    except KeyboardInterrupt:
        print("\n  (guía detenida)")


# ==================================================================
#  ARRANQUE
# ==================================================================
def cargar_config(ruta: str) -> Lugar:
    """Lee config.json y valida lat/lon/altura por rango."""
    with open(ruta, "r", encoding="utf-8") as f:
        d = json.load(f)
    lat, lon = float(d["lat"]), float(d["lon"])
    altura = float(d.get("altura_m", 0.0))
    if not (-90.0 <= lat <= 90.0 and -180.0 <= lon <= 180.0):
        raise ValueError("lat/lon fuera de rango en config.json")
    if not (-500.0 <= altura <= 9000.0):
        raise ValueError("altura_m fuera de rango en config.json")
    return Lugar(lat=lat, lon=lon, altura_m=altura)


def main(argv=None):
    p = argparse.ArgumentParser(description="Telescopio push-to con guía en vivo")
    p.add_argument("--config", default="config.json", help="archivo de lugar")
    p.add_argument("--simulador", action="store_true", help="sin hardware")
    p.add_argument("--puerto", help="puerto serie del ESP32 (ej. COM3, /dev/ttyUSB0)")
    p.add_argument("--focal", type=float, default=700.0, help="focal del tubo (mm)")
    p.add_argument("--ocular", type=float, default=20.0, help="ocular (mm)")
    args = p.parse_args(argv)

    try:
        lugar = cargar_config(args.config)
    except FileNotFoundError:
        print(f"No encuentro {args.config}. Copia config.example.json "
              f"y pon tu lat/lon/altura.", file=sys.stderr)
        return 2
    except (ValueError, KeyError) as e:
        print(f"config.json inválido: {e}", file=sys.stderr)
        return 2

    if args.simulador or not args.puerto:
        fuente = FuenteSimulada()
        if not args.simulador:
            print("Sin --puerto: arranco en modo simulador.")
    else:
        fuente = FuenteSerie(args.puerto)

    repl(lugar, fuente, focal_mm=args.focal, ocular_mm=args.ocular)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
