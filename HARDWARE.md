# Lista de compras del hardware (opción C — híbrido)

Precios de referencia en **MXN**, México, diciembre 2026. Varían por tienda y
día; tómalos como orden de magnitud, no como cotización. Tiendas usadas:
UNIT Electronics (uelectronics.com), MercadoLibre México, Amazon México,
Steren/Intercompras.

> **Recordatorio del diseño:** la opción C (híbrido) pone un **encoder en el
> azimut** (donde una brújula falla) y el **BNO055 por gravedad para la
> altura**. Es el mejor equilibrio precisión/costo/dificultad.

## Compra en dos pasos (plan celular-primero)

Vamos a usarlo con el **celular**, no con la laptop, así que **el GPS NO hace
falta**: el celular da la hora y el lugar. Y no compres todo de golpe:

**Paso 1 — lo mínimo para tener algo funcionando (~$410 – 800 MXN):**

| Pieza | Precio aprox. (MXN) |
|---|---|
| ESP32 DevKit 38 pines (con shield de expansión) | $188 – 218 |
| BNO055 | $160 (clon) – 550 (bueno) |
| Cables dupont (si no tienes) | $60 |

Con solo eso corres la **Etapa 1** (ver altura/azimut en el celular) y la
**Etapa 2** (apuntar a estrellas en modo brújula, ~1–3° de azimut). Cero riesgo
eléctrico, cero mecánica. Si con esa precisión te alcanza, ya terminaste barato.

**Paso 2 — solo si quieres el salto a <0.5° (encoder híbrido):**

| Pieza | Precio aprox. (MXN) |
|---|---|
| Encoder LPD3806-600BM | $349 |
| Convertidor de nivel lógico 5 V↔3.3 V | $40 |
| Resistencias 4.7 kΩ (kit) | $50 |
| Transmisión (engrane impreso 3D = $0, o kit GT2) | $0 – 180 |
| Caja + abrazaderas + tornillería M3 | $150 |
| Power bank USB 5 V (para alimentar el ESP32 en el campo, si no tienes) | $0 – 300 |

## Componentes principales

| Pieza | Cant. | Para qué | Precio aprox. (MXN) | Dónde |
|---|---|---|---|---|
| **ESP32 DevKit** (38 pines, USB-C o micro) | 1 | Leer sensores y enviar datos | **$180 – 280** | [Steren/Intercompras](https://intercompras.com/p/placa-programacion-steren-esp32-microcontrolador-wi-fi-bluetooth-445847) ($224), UNIT, MercadoLibre |
| **Encoder incremental LPD3806-600BM** (600 PPR, colector abierto, 5–24 V, eje 6 mm) | 1 | Medir el giro del azimut | **$349 – 499** | [UNIT Electronics](https://uelectronics.com/producto/encoder-incremental-600-pulsos-lpd3806-600bm-5-24v-dc/) ($349, el más barato), Amazon MX ($416–432), MercadoLibre (~$459) |
| **BNO055** (IMU 9 ejes en placa) | 1 | Altura del tubo por gravedad | **$160 (clon) – 650 (bueno)** | [MercadoLibre BNO055](https://listado.mercadolibre.com.mx/bno055), Adafruit (~$550 el genuino) |
| **Transmisión del azimut:** engrane 120T + piñón 20T (módulo 1) **o** kit polea GT2 60T/20T + banda | 1 juego | Multiplicar la resolución ×6 | **$0 (impreso 3D) – 200** | Impresión 3D propia, o kit GT2 en MercadoLibre/UNIT |

## Pasivos y accesorios

| Pieza | Cant. | Para qué | Precio aprox. (MXN) |
|---|---|---|---|
| Resistencias 4.7 kΩ (kit surtido) | 2 (ten 10) | Pull-up de las señales del encoder a 3.3 V | $30 – 80 |
| Cables dupont (macho-hembra, surtido) | 1 juego | Conexiones | $50 – 90 |
| Caja pequeña + abrazaderas de tubo + tornillería M3 | varios | Montaje del BNO055 y del encoder | $100 – 200 |
| Power bank USB 5 V | 1 | Alimentar todo en el campo | $0 si ya tienes / $150 – 300 |

## Opcional

| Pieza | Para qué | Precio aprox. (MXN) | Nota |
|---|---|---|---|
| **GPS NEO-6M** con antena | Hora y lugar sin celular ni internet | **$120 – 190** · [UNIT](https://uelectronics.com/producto/mdulo-gps-neo6m-v2/), [MercadoLibre](https://listado.mercadolibre.com.mx/neo-6m) | **No lo compres:** en el plan celular, el teléfono da la hora y el lugar |
| Convertidor de nivel lógico 5 V↔3.3 V | Proteger el ESP32 si el encoder saca 5 V | $30 – 60 | Ver nota de seguridad abajo |

## Alternativas más baratas (si quieres ahorrar)

- **Para la altura**, en lugar del BNO055 puedes usar un **MPU-6050** o
  **ADXL345** (~$125 – 200). Pierdes la fusión de sensores de Bosch, pero para
  la altura por gravedad un acelerómetro simple basta. El código de altura solo
  necesita el vector de gravedad.
- **Para la transmisión**, imprimir los engranes en 3D es gratis si tienes o
  consigues acceso a una impresora; el kit GT2 perdona más errores de centrado.

## Dos escenarios de presupuesto

**Mínimo funcional** (clon BNO055, engranes impresos, sin GPS):

| | MXN |
|---|---|
| ESP32 | 224 |
| Encoder LPD3806-600BM | 349 |
| BNO055 (clon) | 160 |
| Resistencias + dupont + caja/abrazaderas | 250 |
| **Total aprox.** | **≈ $985** |

**Recomendado** (BNO055 de mejor calidad, kit GT2, con GPS):

| | MXN |
|---|---|
| ESP32 | 224 |
| Encoder LPD3806-600BM | 349 |
| BNO055 (bueno) | 550 |
| Kit polea GT2 + banda | 180 |
| Resistencias + dupont + caja/abrazaderas | 250 |
| GPS NEO-6M | 150 |
| **Total aprox.** | **≈ $1,703** |

## Notas de compra importantes

1. **El voltaje del encoder es el riesgo #1.** El LPD3806-600BM es de colector
   abierto 5–24 V. Antes de conectarlo al ESP32, **mide con multímetro** las
   salidas A y B girándolo a mano:
   - Si hunden a tierra y las lees con pull-up a 3.3 V → directo, seguro.
   - Si entregan 5 V → pon un **convertidor de nivel** o un divisor de voltaje
     antes del GPIO. El ESP32 solo tolera 3.3 V en sus pines.
2. **ESP32 de 38 pines** mejor que el de 30: te deja libres los GPIO 25/26 por
   si algún día quieres el encoder de altura (opción A).
3. **Evita el BNO055 pegado a tornillos de acero** y al enfocador: su
   magnetómetro se desvía. En la opción C solo lo usas por gravedad, así que el
   problema es menor, pero cuida el montaje igual.
4. **El power bank probablemente ya lo tienes.** Cualquiera de 5 V/1 A sirve.
5. **GPS: solo si vas a observar sin laptop/celular con internet.** Un minuto de
   error de reloj mueve el cielo 0.25°, pero la hora del sistema ya viene
   sincronizada; el GPS añade costo sin mejorar mucho si usas la laptop.

## Lo que NO necesitas comprar todavía

Puedes empezar con **solo ESP32 + BNO055** (Fase 1: probar la altura en la mesa,
sin riesgo eléctrico) y comprar el encoder después, cuando confirmes que el
firmware lee bien el sensor. Así divides el gasto y el riesgo.
