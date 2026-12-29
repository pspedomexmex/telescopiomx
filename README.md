# Telescopio push-to con IA — Fase 0 (núcleo validable sin hardware)

Esta es la primera pieza del proyecto: **la astronomía y la calibración en
Python**, con sus pruebas. No necesita ESP32 ni sensores todavía. El objetivo
de esta fase es que corras el simulador, entiendas el flujo de una sesión y
confirmes que la matemática pasa sus pruebas en tu máquina, **antes de gastar
en hardware**.

## Qué incluye

| Archivo | Para qué |
|---|---|
| `push_to.py` | Núcleo: posición de objetos (astropy), calibración Kabsch, cero de altura, guía en vivo, parser seguro del ESP32, simulador y CLI. |
| `modelo_errores.py` | Modelo tipo TPOINT que aprende los defectos de la montura: ridge con penalización selectiva, validación cruzada LOO en forma cerrada, ponderación por cos²(altura). |
| `test_push_to.py` | Pruebas de la matemática y de la validación de entradas. |
| `test_modelo_errores.py` | Pruebas del modelo de errores con defectos sintéticos conocidos. |
| `HARDWARE.md` | Lista de compras (opción C) con precios de México y presupuesto. |
| `web/index.html` | Página del celular (orientación en vivo). Ábrela en el navegador para ver la interfaz; cae a simulación sin hardware. |
| `firmware/push_to_esp32_mpu6050/` | Firmware Etapa 1 para **MPU-6050** (altura; azimut con encoder). El ESP32 crea su WiFi y sirve la página. |
| `firmware/push_to_esp32/` | Firmware Etapa 1 alternativo para **BNO055** (altura + azimut por brújula). |
| `firmware/build_firmware.py` | Genera los dos `.ino` incrustando `web/index.html`. Ver `firmware/README.md`. |
| `guia/armado_etapa1.html` | Guía visual paso a paso (soldadura, cableado con diagramas, carga y prueba). Ábrela en el navegador. |
| `guia/instalacion_windows.md` | Instalación del software desde cero en **Windows** (driver CH340, Arduino, carga). |
| `guia/instalacion_kali.md` | Instalación del software desde cero en **Kali/Linux** (permisos, brltty, carga). |
| `config.example.json` | Plantilla de tu lugar (lat/lon/altura). |
| `requirements.txt` | Dependencias (astropy, numpy, pyserial, pytest). |

## Instalación

```bash
python -m venv venv && source venv/bin/activate      # Windows: venv\Scripts\activate
pip install -r requirements.txt
cp config.example.json config.json                   # pon tu lat/lon/altura
```

## Correr las pruebas

```bash
python -m pytest -v
```

Deben pasar todas. Cubren:

- altura de la Polar ≈ tu latitud (< 1° de diferencia);
- astropy contra una fórmula clásica de trigonometría esférica (la diferencia
  de ~0.3° es la precesión 2000→2026, un buen indicio de que el transform está bien);
- calibración de 2 estrellas con montura simulada (trípode inclinado, norte
  girado): error en un tercer objeto < 1e-6°;
- calibración de 3+ estrellas que recupera el cero de altura (offset de 1.5°);
- 5 estrellas con 0.1° de ruido por lectura: peor error de apuntado ~0.03°;
- cruce del norte (355°→5°): indica 10° a la derecha, no 350°;
- rechazo de toda entrada inválida del puerto serie (JSON malo, NaN, valores
  enormes, bytes inválidos, líneas larguísimas) sin tumbar el programa;
- guardado/carga de calibración con verificación de que R es una rotación válida.

## Practicar con el simulador

```bash
python push_to.py --config config.json --simulador
```

Flujo de una sesión (el tubo "virtual" lo mueves con `sim` y `mover`):

```
push-to> visibles                 # estrellas arriba ahora mismo
push-to> sim 47 29                 # finge que el tubo apunta a az 47°, alt 29°
push-to> alinear capella           # registra esa estrella
push-to> sim 312 34
push-to> alinear deneb
push-to> calcular                  # calcula la calibración
push-to> sim 83 35
push-to> ir aldebaran              # te dice cuánto mover (Ctrl-C para parar)
push-to> donde                     # a qué cielo apunta el tubo ahora
```

> En el simulador tú pones las lecturas "crudas" a mano, así que la calibración
> saldrá con el error que tú introduzcas. Sirve para entender el ciclo
> `alinear → calcular → ir`, no para medir precisión real.

## Seguridad (lo que ya trae el núcleo)

- Toda entrada externa (puerto serie, `config.json`, `calibracion.json`) se
  valida por **tamaño, tipo y rango** antes de usarse; un dato malo se descarta
  y el programa sigue vivo.
- Los comandos al ESP32 son una **lista cerrada** (`CERO_ALT`, `CERO_AZ`).
- Una calibración guardada se **verifica al cargarla**: R debe ser una rotación
  propia (`R·Rᵀ = I` y `det = +1`). Un archivo corrupto o manipulado se rechaza.
- Escritura **atómica** de la calibración (archivo temporal + `os.replace`).
- Sin claves en el código.

## El modelo de errores (parte de IA, sin hardware)

Después de la calibración de Kabsch quedan errores pequeños que dependen de
hacia dónde apuntas (colimación, no perpendicularidad de ejes, flexión del
tubo, engrane excéntrico). `modelo_errores.py` los aprende con una regresión
lineal de términos físicos (IA, IE, CA, NPAE, TF) más armónicos:

```bash
python modelo_errores.py          # demo con defectos sintéticos
```

En la prueba con 40 puntos (engrane excéntrico de 0.2° y 0.02° de ruido),
recupera IE y TF con error < 0.05° y deja un error final de apuntado < 0.05°.
Es un buen punto de partida para un proyecto de maestría: comparar esta
regresión "de caja blanca" contra un proceso gaussiano o gradient boosting
sobre los mismos datos y la misma validación cruzada.

## Arquitectura: celular primero

El objetivo es usarlo en el campo **solo con el celular**, sin laptop y sin
internet. El ESP32 crea su propia red WiFi y sirve la página; el celular aporta
la hora y el lugar. Esto se construye por etapas:

- **Etapa 1 (lista):** el ESP32 sirve una página con la altura/azimut en vivo.
  Prueba sensor + WiFi + celular. Firmware en `firmware/`.
- **Etapa 2 (pendiente):** portar el cálculo de posiciones (estrellas) de Python
  a C para que el ESP32 calcule el "ir a" sin laptop.
- **Etapa 3 (pendiente):** Luna, planetas y calibración de dos estrellas en C.

El núcleo en Python (`push_to.py`, `modelo_errores.py`) sigue siendo la
referencia validada de la que se porta la matemática.

## Lo que falta (próximas fases)

- Etapas 2 y 3 del firmware (astronomía en C sobre el ESP32).
- `plate_solve.py` — reconocimiento del cielo por foto (astrometry.net / ASTAP).
- `firmware/push_to_esp32/push_to_esp32.ino` — firmware del ESP32.
- Lista de piezas y guía de armado por etapas.
```
