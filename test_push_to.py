#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Pruebas del núcleo push_to.py.

Las pruebas de geometría y calibración NO necesitan hardware ni cielo real:
validan la matemática con monturas simuladas. Las dos que usan astropy
comprueban la astronomía contra referencias independientes.

Correr:  python -m pytest -v
"""

import json
import math

import numpy as np
import pytest

import push_to as pt


# ------------------------------------------------------------------
# Utilidades para simular una montura con defectos conocidos.
# ------------------------------------------------------------------
def montura_cruda(R_true, cielo_az_alt, offset_true=0.0):
    """Genera las lecturas 'crudas' que daría una montura real.

    Replica el modelo de Calibracion.cielo_a_crudo: aplica la rotación
    verdadera y luego resta el offset de altura verdadero.
    """
    crudo = []
    for az, alt in cielo_az_alt:
        v = pt.altaz_a_vector(az, alt)
        az_m, alt_m = pt.vector_a_altaz(R_true @ v)
        crudo.append((az_m, alt_m - offset_true))
    return crudo


def R_defectuosa(norte_deg, tilt_ns_deg, tilt_ew_deg):
    """Rotación que mezcla norte mal puesto + trípode inclinado en dos ejes."""
    return pt._Rz(norte_deg) @ pt._Rx(tilt_ns_deg) @ pt._Ry(tilt_ew_deg)


# ==================================================================
# 1. Geometría básica: ida y vuelta ángulos <-> vector.
# ==================================================================
@pytest.mark.parametrize("az,alt", [(0, 0), (90, 30), (359.9, -10),
                                     (180, 89), (270, 45)])
def test_vector_ida_y_vuelta(az, alt):
    az2, alt2 = pt.vector_a_altaz(pt.altaz_a_vector(az, alt))
    assert pt.diferencia_angular(az2, az) == pytest.approx(0.0, abs=1e-9)
    assert alt2 == pytest.approx(alt, abs=1e-9)


# ==================================================================
# 2. diferencia_angular evita el salto 359° -> 0°.
# ==================================================================
def test_diferencia_angular_wrap():
    assert pt.diferencia_angular(5, 355) == pytest.approx(10.0, abs=1e-9)
    assert pt.diferencia_angular(355, 5) == pytest.approx(-10.0, abs=1e-9)
    assert pt.diferencia_angular(0, 180) == pytest.approx(-180.0, abs=1e-9)


# ==================================================================
# 3. Separación angular conocida.
# ==================================================================
def test_separacion():
    assert pt.separacion(0, 0, 90, 0) == pytest.approx(90.0, abs=1e-9)
    assert pt.separacion(0, 0, 0, 90) == pytest.approx(90.0, abs=1e-9)
    assert pt.separacion(10, 20, 10, 20) == pytest.approx(0.0, abs=1e-9)


# ==================================================================
# 4. Altura de la Polar ≈ latitud del observador (diferencia < 1°).
# ==================================================================
@pytest.mark.parametrize("lat", [19.43, 32.5, 45.0])
def test_polar_vs_latitud(lat):
    from astropy.time import Time
    lugar = pt.Lugar(lat=lat, lon=-99.13, altura_m=2240)
    t = Time("2026-12-13 06:00:00")
    _, alt = pt.posicion_objeto("polar", lugar, instante=t)
    assert abs(alt - lat) < 1.0


# ==================================================================
# 5. astropy contra una fórmula clásica independiente de trigonometría
#    esférica (Sirio, Capella, Aldebarán, Betelgeuse). La diferencia
#    pequeña corresponde a precesión 2000->2026 (la clásica usa J2000).
# ==================================================================
@pytest.mark.parametrize("estrella", ["sirio", "capella", "aldebaran", "betelgeuse"])
def test_astropy_vs_formula_clasica(estrella):
    import astropy.units as u
    from astropy.time import Time

    lugar = pt.Lugar(lat=19.43, lon=-99.13, altura_m=2240)
    t = Time("2026-12-13 06:00:00")

    # astropy, sin refracción para aislar la diferencia de precesión.
    az_a, alt_a = pt.posicion_objeto(estrella, lugar, instante=t, refraccion=False)

    # Fórmula clásica con coordenadas J2000 y tiempo sidéreo local.
    ra, dec = pt.ra_dec_de(estrella)
    lst = t.sidereal_time("mean", longitude=lugar.lon * u.deg).deg
    H = math.radians((lst - ra))          # ángulo horario
    phi = math.radians(lugar.lat)
    d = math.radians(dec)
    alt_c = math.degrees(math.asin(math.sin(d) * math.sin(phi) +
                                   math.cos(d) * math.cos(phi) * math.cos(H)))
    az_c = math.degrees(math.atan2(-math.cos(d) * math.sin(H),
                                   math.sin(d) * math.cos(phi) -
                                   math.cos(d) * math.sin(phi) * math.cos(H)))
    az_c = pt.normalizar_az(az_c)

    sep = pt.separacion(az_a, alt_a, az_c, alt_c)
    # Debe coincidir salvo precesión/nutación/aberración (~décimas de grado).
    assert sep < 0.6, f"{estrella}: diferencia {sep:.3f}° demasiado grande"
    assert sep > 0.01, f"{estrella}: diferencia {sep:.3f}° sospechosamente nula"


# ==================================================================
# 6. Calibración con 2 estrellas y montura simulada (trípode inclinado
#    2° y 1.3°, norte girado 37°): el error en un TERCER objeto es ~0.
# ==================================================================
def test_calibracion_2_estrellas_exacta():
    R_true = R_defectuosa(norte_deg=37.0, tilt_ns_deg=2.0, tilt_ew_deg=1.3)
    cielo = [(50.0, 40.0), (200.0, 55.0), (300.0, 25.0)]   # 2 para calibrar, 1 prueba
    crudo = montura_cruda(R_true, cielo, offset_true=0.0)

    cal = pt.calibrar(cielo[:2], crudo[:2])        # solo 2 estrellas
    assert cal.es_valida()

    # Tercer objeto: predecir dónde debería estar en el cielo desde el crudo.
    az_pred, alt_pred = cal.crudo_a_cielo(*crudo[2])
    sep = pt.separacion(az_pred, alt_pred, *cielo[2])
    assert sep < 1e-6, f"error en tercer objeto {sep:.2e}° demasiado grande"


# ==================================================================
# 7. Con 3 estrellas se encuentra el cero de altura (offset de 1.5°).
# ==================================================================
def test_calibracion_encuentra_offset_altura():
    R_true = R_defectuosa(norte_deg=20.0, tilt_ns_deg=1.0, tilt_ew_deg=0.5)
    cielo = [(40.0, 30.0), (160.0, 50.0), (280.0, 35.0), (100.0, 60.0)]
    offset_true = 1.5
    crudo = montura_cruda(R_true, cielo, offset_true=offset_true)

    cal = pt.calibrar(cielo, crudo)                # 4 estrellas -> estima offset
    assert cal.offset_alt == pytest.approx(offset_true, abs=0.01)
    assert cal.error_rms < 0.01


# ==================================================================
# 8. 5 estrellas con 0.1° de ruido por lectura: el peor error en todo
#    el cielo se mantiene bajo (promediar entre estrellas reduce el ruido).
# ==================================================================
def test_calibracion_con_ruido():
    rng = np.random.default_rng(42)
    R_true = R_defectuosa(norte_deg=37.0, tilt_ns_deg=2.0, tilt_ew_deg=1.3)
    cielo = [(30.0, 35.0), (110.0, 60.0), (190.0, 40.0),
             (250.0, 25.0), (330.0, 50.0)]
    crudo_limpio = montura_cruda(R_true, cielo, offset_true=0.0)
    crudo = [(az + rng.normal(0, 0.1), alt + rng.normal(0, 0.1))
             for az, alt in crudo_limpio]

    cal = pt.calibrar(cielo, crudo, estimar_offset=False)

    # Barrer todo el cielo y medir el peor error de apuntado.
    peor = 0.0
    for az in range(0, 360, 20):
        for alt in range(10, 85, 15):
            az_crudo_real, alt_m = pt.vector_a_altaz(
                R_true @ pt.altaz_a_vector(az, alt))
            az_pred, alt_pred = cal.crudo_a_cielo(az_crudo_real, alt_m)
            peor = max(peor, pt.separacion(az_pred, alt_pred, az, alt))
    assert peor < 0.3, f"peor error {peor:.3f}° demasiado grande"


# ==================================================================
# 9. Cruce del norte: objeto en az 5°, tubo en az 355° -> gira 10° a la
#    derecha, no 350° a la izquierda.
# ==================================================================
def test_indicacion_cruce_norte():
    cal = pt.Calibracion()                 # identidad
    ind = pt.indicacion(cal, az_obj=5.0, alt_obj=30.0,
                        az_crudo=355.0, alt_crudo=30.0)
    assert ind.d_az == pytest.approx(10.0, abs=1e-6)
    assert ind.d_az > 0            # positivo = derecha


# ==================================================================
# 10. El parser acepta una línea válida y normaliza el azimut.
# ==================================================================
def test_parser_valido():
    r = pt.parsear_linea(b'{"az":123.45,"alt":-6.7,"t":1000,"modo":3,"cm":3}')
    assert r is not None
    az, alt = r
    assert az == pytest.approx(123.45, abs=1e-6)
    assert alt == pytest.approx(-6.7, abs=1e-6)
    # azimut con varias vueltas se normaliza a [0,360)
    r2 = pt.parsear_linea(b'{"az":370.0,"alt":10.0}')
    assert r2[0] == pytest.approx(10.0, abs=1e-6)


# ==================================================================
# 11. El parser rechaza TODO lo inválido sin lanzar excepción.
# ==================================================================
@pytest.mark.parametrize("entrada", [
    b'',                                   # vacío
    b'no soy json',                        # texto suelto
    b'{"az":1.0}',                         # falta alt
    b'{"az":"hola","alt":2.0}',            # tipo incorrecto
    b'{"az":NaN,"alt":2.0}',               # NaN
    b'{"az":1e9,"alt":2.0}',               # valor enorme fuera de rango
    b'{"az":1.0,"alt":2.0}' + b' ' * 300,  # línea demasiado larga
    b'\xff\xfe\x00\x01',                   # bytes inválidos
    b'{"az":1.0,"alt":500.0}',             # altura imposible
    None,                                  # ni siquiera bytes
])
def test_parser_rechaza_invalido(entrada):
    assert pt.parsear_linea(entrada) is None


# ==================================================================
# 12. Una calibración se guarda y se vuelve a cargar idéntica.
# ==================================================================
def test_guardar_y_cargar(tmp_path):
    R_true = R_defectuosa(15.0, 1.0, 0.7)
    cielo = [(40.0, 30.0), (160.0, 50.0), (280.0, 35.0)]
    crudo = montura_cruda(R_true, cielo, offset_true=0.8)
    cal = pt.calibrar(cielo, crudo)

    ruta = tmp_path / "calibracion.json"
    pt.guardar_calibracion(cal, str(ruta))
    cal2 = pt.cargar_calibracion(str(ruta))

    assert np.allclose(cal.R, cal2.R, atol=1e-9)
    assert cal2.offset_alt == pytest.approx(cal.offset_alt, abs=1e-9)


# ==================================================================
# 13. Una calibración manipulada (R que no es rotación) se RECHAZA.
# ==================================================================
def test_cargar_calibracion_corrupta_se_rechaza(tmp_path):
    ruta = tmp_path / "mala.json"
    datos = {"R": [[2.0, 0, 0], [0, 1, 0], [0, 0, 1]],   # det != 1, no ortogonal
             "offset_alt": 0.0}
    ruta.write_text(json.dumps(datos), encoding="utf-8")
    with pytest.raises(ValueError):
        pt.cargar_calibracion(str(ruta))
