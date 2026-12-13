#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
modelo_errores.py — Modelo que aprende los defectos de TU montura.

Después de la calibración de Kabsch (push_to.py) quedan errores pequeños que
dependen de hacia dónde apuntas: el tubo no está exactamente a 90° de su eje,
los ejes no son perfectamente perpendiculares, el tubo se flexiona con su peso,
el engrane no es perfectamente redondo. Cada objeto que centras es un ejemplo
de entrenamiento: dónde estaba (azimut A, altura h) y cuánto se equivocó el
sistema (ΔA, Δh).

Ajustamos una regresión lineal con los mismos términos que el software
profesional de telescopios (TPOINT):

    ΔA = IA + CA·sec(h) + NPAE·tan(h) + Σ_{k=1,2} (a_k sin kA + b_k cos kA)
    Δh = IE + TF·cos(h)              + Σ_{k=1,2} (c_k sin kA + d_k cos kA)

Términos FÍSICOS (no se penalizan):
    IA, IE  -> cero del azimut y de la altura
    CA      -> colimación: el tubo no está a 90° del eje de altura (∝ sec h)
    NPAE    -> ejes de azimut y altura no perpendiculares (∝ tan h)
    TF      -> el tubo se flexiona con su peso (∝ cos h)
Términos ARMÓNICOS (se penalizan con λ):
    a,b,c,d -> errores que se repiten en cada vuelta (p. ej. engrane excéntrico)

Tres detalles de ML:
  1. Regularización ridge: los armónicos pueden memorizar el ruido, así que se
     penalizan con λ. Los términos físicos NO se penalizan.
  2. Validación cruzada "deja uno fuera" en forma cerrada: el error de cada
     punto, dejándolo fuera, es r_i / (1 − H_ii), donde H es la matriz
     "sombrero" (hat matrix). Así se elige λ sin reentrenar N veces.
  3. Ponderación por cos²(altura): cerca del cenit, un grado de azimut es una
     distancia angular real muy pequeña (∝ cos h). Sin este peso el modelo se
     obsesionaría con los puntos altos.

Este módulo no depende de astropy ni de hardware: entra y sale en grados.
"""

from __future__ import annotations

import math
from dataclasses import dataclass, field
from typing import Optional

import numpy as np


# ==================================================================
#  DISEÑO DE CARACTERÍSTICAS (features)
# ==================================================================
# Para evitar que sec(h) y tan(h) exploten cerca del cenit, limitamos la
# altura usada en esos términos. 87° deja sec(h) ~ 19, suficiente y estable.
_H_MAX = math.radians(87.0)


def _clip_h(h_rad: float) -> float:
    return max(-_H_MAX, min(_H_MAX, h_rad))


def features_az(A_deg: float, h_deg: float) -> np.ndarray:
    """Fila de características para ΔA. Orden:
       [IA, CA·sec h, NPAE·tan h, sin A, cos A, sin 2A, cos 2A]
    """
    A = math.radians(A_deg)
    h = _clip_h(math.radians(h_deg))
    return np.array([1.0,
                     1.0 / math.cos(h),          # sec h  -> CA
                     math.tan(h),                # tan h  -> NPAE
                     math.sin(A), math.cos(A),   # armónico k=1
                     math.sin(2 * A), math.cos(2 * A)])  # armónico k=2


def features_alt(A_deg: float, h_deg: float) -> np.ndarray:
    """Fila de características para Δh. Orden:
       [IE, TF·cos h, sin A, cos A, sin 2A, cos 2A]
    """
    A = math.radians(A_deg)
    h = _clip_h(math.radians(h_deg))
    return np.array([1.0,
                     math.cos(h),                # cos h  -> TF
                     math.sin(A), math.cos(A),
                     math.sin(2 * A), math.cos(2 * A)])


# Índices de los términos ARMÓNICOS (los que sí se penalizan con λ).
PENALIZADOS_AZ = [3, 4, 5, 6]
PENALIZADOS_ALT = [2, 3, 4, 5]

# Nombres para reportar los coeficientes físicos.
NOMBRES_AZ = ["IA", "CA", "NPAE", "a1", "b1", "a2", "b2"]
NOMBRES_ALT = ["IE", "TF", "c1", "d1", "c2", "d2"]


# ==================================================================
#  AJUSTE: RIDGE PONDERADO + SELECCIÓN DE λ POR VALIDACIÓN CRUZADA LOO
# ==================================================================
@dataclass
class AjusteLineal:
    """Resultado de un ajuste ridge ponderado de una sola salida (ΔA o Δh)."""
    beta: np.ndarray
    lam: float
    loocv_rms: float
    nombres: list
    idx_penalizados: list

    def coef(self, nombre: str) -> float:
        """Coeficiente físico por su nombre (p. ej. 'IE', 'TF')."""
        return float(self.beta[self.nombres.index(nombre)])

    def predecir(self, X: np.ndarray) -> np.ndarray:
        return X @ self.beta


def _matriz_penalizacion(n: int, idx: list, lam: float) -> np.ndarray:
    """Γ = diag(λ) solo en los términos armónicos; 0 en los físicos."""
    g = np.zeros(n)
    for i in idx:
        g[i] = lam
    return np.diag(g)


def _ajustar_una_salida(X, y, w, idx_penalizados, nombres,
                        lambdas=None) -> AjusteLineal:
    """Ridge ponderado  β = (XᵀWX + Γ)⁻¹ XᵀWy, con λ elegido por LOOCV.

    El error LOO de cada punto se obtiene en forma cerrada como
    r_i / (1 − H_ii), con H = X (XᵀWX + Γ)⁻¹ XᵀW la matriz sombrero y
    H_ii = w_i · x_iᵀ (XᵀWX + Γ)⁻¹ x_i. No hace falta reentrenar N veces.
    """
    X = np.asarray(X, dtype=float)
    y = np.asarray(y, dtype=float)
    w = np.asarray(w, dtype=float)
    n, p = X.shape
    if lambdas is None:
        lambdas = np.concatenate(([0.0], np.logspace(-6, 1.5, 40)))

    XtW = X.T * w                      # (p x n): cada columna j escalada por w_j
    XtWX = XtW @ X                     # XᵀWX
    XtWy = XtW @ y                     # XᵀWy

    mejor = None
    for lam in lambdas:
        A = XtWX + _matriz_penalizacion(p, idx_penalizados, lam)
        try:
            Ainv = np.linalg.inv(A)
        except np.linalg.LinAlgError:
            continue
        beta = Ainv @ XtWy
        # H_ii = w_i · x_iᵀ Ainv x_i
        hdiag = w * np.einsum("ij,jk,ik->i", X, Ainv, X)
        resid = y - X @ beta
        denom = 1.0 - hdiag
        denom = np.where(np.abs(denom) < 1e-9, 1e-9, denom)
        loo = resid / denom
        rms = math.sqrt(float(np.sum(w * loo ** 2) / np.sum(w)))
        if mejor is None or rms < mejor[0]:
            mejor = (rms, lam, beta)

    rms, lam, beta = mejor
    return AjusteLineal(beta=beta, lam=lam, loocv_rms=rms,
                        nombres=nombres, idx_penalizados=idx_penalizados)


# ==================================================================
#  EL MODELO
# ==================================================================
@dataclass
class ModeloErrores:
    """Dos regresiones (azimut y altura) que corrigen el apuntado residual."""
    az: Optional[AjusteLineal] = None
    alt: Optional[AjusteLineal] = None
    n_puntos: int = 0

    def corregir(self, A_deg: float, h_deg: float) -> tuple[float, float]:
        """Error residual predicho (ΔA, Δh) en grados para una dirección.

        Se interpreta como (crudo − meta): cuánto se desvía el sistema al
        apuntar a (A, h). Para corregir, se RESTA del objetivo.
        """
        dA = float(features_az(A_deg, h_deg) @ self.az.beta) if self.az else 0.0
        dh = float(features_alt(A_deg, h_deg) @ self.alt.beta) if self.alt else 0.0
        return dA, dh

    def resumen(self) -> str:
        """Texto con los coeficientes físicos y el error LOOCV."""
        if not self.az or not self.alt:
            return "modelo sin ajustar"
        lineas = [f"Modelo de errores con {self.n_puntos} puntos."]
        lineas.append(f"  Azimut  (LOOCV {self.az.loocv_rms:.3f}°, λ={self.az.lam:.1e}): "
                      f"IA={self.az.coef('IA'):+.3f}° "
                      f"CA={self.az.coef('CA'):+.3f}° "
                      f"NPAE={self.az.coef('NPAE'):+.3f}°")
        lineas.append(f"  Altura  (LOOCV {self.alt.loocv_rms:.3f}°, λ={self.alt.lam:.1e}): "
                      f"IE={self.alt.coef('IE'):+.3f}° "
                      f"TF={self.alt.coef('TF'):+.3f}°")
        return "\n".join(lineas)


def ajustar_modelo(A, h, dA, dh, lambdas=None) -> ModeloErrores:
    """Ajusta el modelo a partir de observaciones.

    - A, h: azimut y altura (grados) de cada objeto centrado.
    - dA, dh: error medido en cada uno (crudo − meta), en grados.

    La regresión de azimut se pondera por cos²(h) para que minimice el error
    angular REAL (un grado de azimut cerca del cenit es poca distancia).
    """
    A = np.asarray(A, dtype=float)
    h = np.asarray(h, dtype=float)
    dA = np.asarray(dA, dtype=float)
    dh = np.asarray(dh, dtype=float)
    if not (len(A) == len(h) == len(dA) == len(dh)):
        raise ValueError("A, h, dA, dh deben tener el mismo largo")
    n = len(A)
    if n < 8:
        raise ValueError("se necesitan al menos ~8 puntos para un modelo útil")

    Xaz = np.array([features_az(a, hh) for a, hh in zip(A, h)])
    Xalt = np.array([features_alt(a, hh) for a, hh in zip(A, h)])

    w_az = np.cos(np.radians(np.clip(h, -87, 87))) ** 2   # peso angular real
    w_alt = np.ones(n)                                     # la altura no se comprime

    aj_az = _ajustar_una_salida(Xaz, dA, w_az, PENALIZADOS_AZ, NOMBRES_AZ, lambdas)
    aj_alt = _ajustar_una_salida(Xalt, dh, w_alt, PENALIZADOS_ALT, NOMBRES_ALT, lambdas)
    return ModeloErrores(az=aj_az, alt=aj_alt, n_puntos=n)


# ==================================================================
#  AYUDA: construir las observaciones desde una calibración de push_to
# ==================================================================
def residuos_desde_calibracion(cal, objetos_cielo, lecturas_crudas):
    """Convierte (objeto en el cielo, lectura cruda) en residuos (A,h,dA,dh).

    Para cada objeto centrado: dónde debería marcar el sensor según la
    calibración (meta) vs lo que marcó (crudo). El residuo es crudo − meta.
    Devuelve listas A, h, dA, dh listas para ajustar_modelo().
    """
    A, h, dA, dh = [], [], [], []
    for (az_cielo, alt_cielo), (az_crudo, alt_crudo) in zip(objetos_cielo,
                                                            lecturas_crudas):
        az_meta, alt_meta = cal.cielo_a_crudo(az_cielo, alt_cielo)
        # usamos la posición de cielo como variable independiente
        A.append(az_cielo)
        h.append(alt_cielo)
        # diferencia angular corta para el azimut (evita salto 359->0)
        dA.append(((az_crudo - az_meta + 180.0) % 360.0) - 180.0)
        dh.append(alt_crudo - alt_meta)
    return A, h, dA, dh


if __name__ == "__main__":
    # Demostración rápida con defectos sintéticos.
    rng = np.random.default_rng(0)
    verdad = dict(IA=0.3, CA=0.15, NPAE=-0.1, IE=-0.25, TF=0.2, gear=0.2)
    N = 40
    A = rng.uniform(0, 360, N)
    h = rng.uniform(15, 80, N)
    dA = (verdad["IA"] + verdad["CA"] / np.cos(np.radians(h))
          + verdad["NPAE"] * np.tan(np.radians(h))
          + verdad["gear"] * np.sin(np.radians(A)) + rng.normal(0, 0.02, N))
    dh = (verdad["IE"] + verdad["TF"] * np.cos(np.radians(h))
          + rng.normal(0, 0.02, N))
    m = ajustar_modelo(A, h, dA, dh)
    print(m.resumen())
    print(f"  (verdad: IE={verdad['IE']:+.3f}°  TF={verdad['TF']:+.3f}°)")
