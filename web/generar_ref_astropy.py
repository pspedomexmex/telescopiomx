#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
generar_ref_astropy.py — Genera web/ref_astropy.json: posiciones de referencia
(alt/az GEOMÉTRICAS, sin refracción) calculadas con astropy, para verificar el
motor de planetas en JS de web/index.html (lo usa web/test_pagina.js).

Solo hace falta correrlo si cambias el motor o quieres más fechas:
    python web/generar_ref_astropy.py
Las pruebas en Node NO necesitan astropy: leen el JSON ya generado.
"""
import json
import pathlib
import random

from astropy import units as u
from astropy.coordinates import AltAz, EarthLocation, get_body
from astropy.time import Time
from astropy.utils import iers

iers.conf.auto_download = False   # offline: UT1-UTC < 1 s, irrelevante aquí

LUGAR = dict(lat=19.60, lon=-99.05, h=2240.0)   # Ecatepec (aprox.)
CUERPOS = {"sol": "sun", "luna": "moon", "mercurio": "mercury", "venus": "venus",
           "marte": "mars", "jupiter": "jupiter", "saturno": "saturn",
           "urano": "uranus", "neptuno": "neptune"}


def main():
    rnd = random.Random(20261229)                 # reproducible
    inicio = Time("2024-01-01T00:00:00", scale="utc").unix
    fin = Time("2032-12-31T00:00:00", scale="utc").unix
    instantes = sorted(rnd.uniform(inicio, fin) for _ in range(40))
    ubic = EarthLocation(lat=LUGAR["lat"] * u.deg, lon=LUGAR["lon"] * u.deg,
                         height=LUGAR["h"] * u.m)
    casos = []
    for s in instantes:
        t = Time(s, format="unix", scale="utc")
        marco = AltAz(obstime=t, location=ubic)   # presión 0 => sin refracción
        for nombre, en in CUERPOS.items():
            aa = get_body(en, t, ubic).transform_to(marco)
            casos.append(dict(ms=round(s * 1000), cuerpo=nombre,
                              alt=round(float(aa.alt.deg), 5),
                              az=round(float(aa.az.deg), 5)))
    destino = pathlib.Path(__file__).with_name("ref_astropy.json")
    destino.write_text(json.dumps(dict(lugar=LUGAR, casos=casos), indent=0),
                       encoding="utf-8")
    print(f"{len(casos)} casos -> {destino.name}")


if __name__ == "__main__":
    main()
