#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Pruebas de modelo_errores.py (regresión tipo TPOINT).

Todo con defectos sintéticos conocidos: no necesita hardware ni cielo real.

Correr:  python -m pytest test_modelo_errores.py -v
"""

import math

import numpy as np
import pytest

import modelo_errores as me


def _datos_sinteticos(verdad, N=40, ruido=0.02, semilla=0):
    """Genera N observaciones con defectos conocidos + ruido gaussiano."""
    rng = np.random.default_rng(semilla)
    A = rng.uniform(0, 360, N)
    h = rng.uniform(15, 80, N)
    hr, Ar = np.radians(h), np.radians(A)
    dA = (verdad["IA"] + verdad["CA"] / np.cos(hr) + verdad["NPAE"] * np.tan(hr)
          + verdad["gear"] * np.sin(Ar) + rng.normal(0, ruido, N))
    dh = (verdad["IE"] + verdad["TF"] * np.cos(hr) + rng.normal(0, ruido, N))
    return A, h, dA, dh


# ==================================================================
# 1. Dimensiones de las características.
# ==================================================================
def test_dimensiones_features():
    assert me.features_az(45, 30).shape == (7,)
    assert me.features_alt(45, 30).shape == (6,)
    # El término constante (índice del cero) siempre vale 1.
    assert me.features_az(123, 45)[0] == 1.0
    assert me.features_alt(123, 45)[0] == 1.0


# ==================================================================
# 2. sec(h) y tan(h) se recortan y no explotan en el cenit.
# ==================================================================
def test_features_estables_en_cenit():
    f = me.features_az(10, 89.9)       # casi en el cenit
    assert np.all(np.isfinite(f))
    assert f[1] < 25.0                 # sec h recortado


# ==================================================================
# 3. Recuperación de IE y TF (los términos más identificables) con
#    error < 0.05°, a partir de 40 puntos con engrane excéntrico de
#    0.2° y 0.02° de ruido. (Prueba del documento.)
# ==================================================================
def test_recupera_IE_y_TF():
    verdad = dict(IA=0.3, CA=0.15, NPAE=-0.1, IE=-0.25, TF=0.2, gear=0.2)
    A, h, dA, dh = _datos_sinteticos(verdad, N=40, ruido=0.02, semilla=0)
    m = me.ajustar_modelo(A, h, dA, dh)
    assert abs(m.alt.coef("IE") - verdad["IE"]) < 0.05
    assert abs(m.alt.coef("TF") - verdad["TF"]) < 0.05


# ==================================================================
# 4. Error de apuntado FINAL (tras corregir) < 0.05° en todo el cielo.
# ==================================================================
def test_error_final_bajo():
    verdad = dict(IA=0.3, CA=0.15, NPAE=-0.1, IE=-0.25, TF=0.2, gear=0.2)
    A, h, dA, dh = _datos_sinteticos(verdad, N=40, ruido=0.02, semilla=1)
    m = me.ajustar_modelo(A, h, dA, dh)

    peor = 0.0
    for az in range(0, 360, 15):
        for alt in range(15, 81, 10):
            hr, ar = math.radians(alt), math.radians(az)
            dA_true = (verdad["IA"] + verdad["CA"] / math.cos(hr)
                       + verdad["NPAE"] * math.tan(hr)
                       + verdad["gear"] * math.sin(ar))
            dh_true = verdad["IE"] + verdad["TF"] * math.cos(hr)
            dA_pred, dh_pred = m.corregir(az, alt)
            # error angular REAL: la componente de azimut se escala por cos h
            cross = (dA_true - dA_pred) * math.cos(hr)
            along = dh_true - dh_pred
            peor = max(peor, math.hypot(cross, along))
    assert peor < 0.05, f"peor error final {peor:.3f}°"


# ==================================================================
# 5. La validación cruzada elige un λ > 0 cuando hay ruido (no sobreajusta).
# ==================================================================
def test_loocv_elige_lambda_positivo():
    verdad = dict(IA=0.3, CA=0.15, NPAE=-0.1, IE=-0.25, TF=0.2, gear=0.2)
    A, h, dA, dh = _datos_sinteticos(verdad, N=40, ruido=0.05, semilla=2)
    m = me.ajustar_modelo(A, h, dA, dh)
    # Con bastante ruido, penalizar los armónicos ayuda: λ no debería ser 0.
    assert m.az.lam > 0.0
    assert m.alt.lam > 0.0


# ==================================================================
# 6. El LOOCV en forma cerrada coincide con el LOOCV por fuerza bruta.
#    (Valida la fórmula r_i / (1 − H_ii).)
# ==================================================================
def test_loocv_forma_cerrada_vs_fuerza_bruta():
    verdad = dict(IA=0.3, CA=0.15, NPAE=-0.1, IE=-0.25, TF=0.2, gear=0.2)
    A, h, dA, dh = _datos_sinteticos(verdad, N=25, ruido=0.03, semilla=3)
    X = np.array([me.features_alt(a, hh) for a, hh in zip(A, h)])
    y = np.asarray(dh)
    w = np.ones(len(y))
    lam = 1.0
    Gamma = me._matriz_penalizacion(X.shape[1], me.PENALIZADOS_ALT, lam)

    # Forma cerrada
    A_ = X.T @ (w[:, None] * X) + Gamma
    Ainv = np.linalg.inv(A_)
    beta = Ainv @ (X.T @ (w * y))
    hdiag = w * np.einsum("ij,jk,ik->i", X, Ainv, X)
    loo_cerrada = (y - X @ beta) / (1 - hdiag)

    # Fuerza bruta: reajustar dejando cada punto fuera
    loo_fb = np.zeros(len(y))
    for i in range(len(y)):
        idx = [j for j in range(len(y)) if j != i]
        Xi, yi = X[idx], y[idx]
        Ai = Xi.T @ Xi + Gamma
        bi = np.linalg.inv(Ai) @ (Xi.T @ yi)
        loo_fb[i] = y[i] - X[i] @ bi

    assert np.allclose(loo_cerrada, loo_fb, atol=1e-8)


# ==================================================================
# 7. Pocos puntos -> se rechaza (no se ajusta un modelo sin sustento).
# ==================================================================
def test_rechaza_pocos_puntos():
    with pytest.raises(ValueError):
        me.ajustar_modelo([1, 2, 3], [10, 20, 30], [0.1, 0.1, 0.1], [0, 0, 0])
