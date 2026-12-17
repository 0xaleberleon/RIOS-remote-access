# CARb · Cliente de Acceso Remoto sobre CANbridge

Práctica 3 de **Integración de Equipos** (Grado en Ingeniería en Tecnologías de la Telecomunicación, EITE · ULPGC).

Firmware para una placa **NUCLEO-F103RB** que actúa como **CAR** (*Cliente de Acceso Remoto*) en un bus CAN. Permite controlar a distancia un brazo robótico **RIOS (Lynxmotion, controladora SSC-32U)** a través de un **SAR** (*Servidor de Acceso Remoto*) que sí tiene conexión serie directa con el brazo.

```
 PC (LynxDDE)         NUCLEO-F103RB (CAR)                 NUCLEO-F103RB (SAR)      Brazo RIOS
 ┌────────┐  UART   ┌─────────────────────┐   Bus CAN   ┌──────────────────┐  UART  ┌────────┐
 │ Consola│◄───────►│  Este proyecto      │◄───────────►│  CANbridge       │◄──────►│ SSC-32U│
 └────────┘ 115200  └─────────────────────┘   250 kbps  └──────────────────┘        └────────┘
```

El CAR traduce los comandos de texto que llegan por el puerto serie (formato SSC-32 / LynxDDE) a tramas CAN del protocolo **CANbridge**, y convierte las respuestas del SAR de vuelta a texto.

## Hardware

| Elemento | Detalle |
|---|---|
| Placa | ST NUCLEO-F103RB (controlador CAN 2.0B activo) |
| Bus CAN | `D15` (RX) · `D14` (TX) · 250 kbps |
| Consola serie | `PA_2` (TX) · `PA_3` (RX) · 115200 bps, comandos terminados en `\r` |
| Transceptor CAN | Necesario entre la placa y el bus |

## Tecnologías

C/C++ · Mbed OS (framework Mbed) · PlatformIO · CAN 2.0B · Python (pyserial, pruebas)

## Estructura

```
.
├── src/main.cpp         Firmware del CAR
├── test_carb.py         Prueba por serie del CAR sin SAR conectado
├── platformio.ini       Entorno nucleo_f103rb (ststm32 + mbed)
└── contenido/           Enunciados y documentación de la práctica
```

## Compilar y cargar

Con [PlatformIO Core](https://docs.platformio.org/page/core.html):

```bash
pio run                      # compilar
pio run --target upload      # cargar en la placa
pio device monitor           # consola a 115200 (fin de línea CR)
```

## Comandos de la consola

Se ignoran mayúsculas/minúsculas y cada comando termina con retorno de carro (ASCII 13).

| Comando | Acción | Respuesta |
|---|---|---|
| `CAP` | Solicita el control del brazo al SAR | `BC1` si lo concede, `BC0` si lo rechaza |
| `REL` | Libera el control (solo envía trama CAN si se tenía) | `BR` siempre |
| `VER` | Pide la versión del controlador del brazo | `BSSC32-1.06XE` o `BSSC32-1.2-USB` |
| `Q` | Pregunta si el brazo sigue en movimiento | `.` (parado) o `+` (en movimiento) |
| `#<ch> P<us> ... T<ms>` | Mueve motores (solo con control) | — |

Ejemplo de movimiento: `#0 P1500 #1 P2000 T1000`

- Canales válidos: **0 a 5**.
- Ancho de pulso `P`: 500–2500 µs, limitado y escalado a posición **0–100 %**.
- Tiempo `T`: 500–3000 ms (opcional; si no se indica, el SAR aplica 1000 ms).
- Los motores no mencionados reciben `0x80` (no se mueven).

## Protocolo CANbridge usado

| Identificador | Sentido | Función |
|---|---|---|
| `0x541` | SAR → CAR | Broadcast con estado del SAR (libre/ocupado) |
| `0x750 + n` | CAR ↔ SAR | Petición y respuesta de captura |
| `0x730 + n` | CAR → SAR | Liberación del control |
| `0x780 + n` | CAR → SAR | Movimiento (6 bytes de posición + 2 de tiempo) |
| `0x647` | CAR ↔ SAR | Estado de los motores |
| `0x7FF` | CAR ↔ SAR | Versión del controlador |

`n` es el número de nodo de esta placa (`const int n = 2` en `main.cpp`, admite 1–6).

## Pruebas

`test_carb.py` envía comandos por serie y comprueba el comportamiento **sin SAR conectado**: `REL` debe responder `BR` y el resto de comandos deben mantener silencio.

```bash
pip install pyserial
python test_carb.py          # ajusta el puerto (/dev/ttyACM0 o COMx)
```

## Autor

Alejandro Bermúdez de León · [@0xaleberleon](https://github.com/0xaleberleon)
