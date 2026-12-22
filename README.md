# RIOS Remote Access · Control remoto de un brazo robótico por bus CAN

![C++](https://img.shields.io/badge/C%2B%2B-firmware-00599C?logo=cplusplus&logoColor=white)
![Mbed OS](https://img.shields.io/badge/Mbed%20OS-framework-0091BD)
![PlatformIO](https://img.shields.io/badge/PlatformIO-build-F5822A?logo=platformio&logoColor=white)
![STM32](https://img.shields.io/badge/STM32-NUCLEO--F103RB-03234B?logo=stmicroelectronics&logoColor=white)
![CAN](https://img.shields.io/badge/CAN%202.0-250%20kbps-444444)

Firmware en C++ para una placa **NUCLEO-F103RB** que permite manejar a distancia un brazo robótico **RIOS** (Lynxmotion, controladora SSC-32U) a través de un **bus CAN**. La placa traduce los comandos de texto que envía el PC a tramas CAN, y convierte las respuestas en texto.

Práctica 3 de *Integración de Equipos*, Grado en Ingeniería en Tecnologías de la Telecomunicación (EITE · ULPGC).

## Qué problema resuelve

La controladora del brazo se maneja por un puerto serie, lo que obliga a conectar el PC directamente a ella. Este proyecto sustituye esa conexión por un bus CAN compartido:

- El operador envía desde el PC los mismos comandos de texto de estilo SSC-32 (por ejemplo, desde LynxDDE).
- Varios nodos pueden convivir en el bus, y un sistema de **captura y liberación** determina cuál controla el brazo.
- El firmware **valida y limita** las órdenes de movimiento antes de enviarlas.

## Arquitectura

```mermaid
flowchart LR
    PC["PC<br/>LynxDDE o terminal serie"]
    CAR["<b>CAR</b> · NUCLEO-F103RB<br/>Cliente de Acceso Remoto<br/>(este repositorio)"]
    SAR["<b>SAR</b> · CANbridge<br/>Servidor de Acceso Remoto"]
    ARM["Brazo RIOS<br/>SSC-32U"]

    PC <-->|"UART<br/>115200 bps"| CAR
    CAR <-->|"Bus CAN<br/>250 kbps"| SAR
    SAR <-->|"UART"| ARM

    style CAR fill:#03234B,color:#fff,stroke:#03234B
```

Este repositorio contiene **solo el firmware del CAR**. El SAR es un nodo externo, necesario para mover el brazo.

### Flujo de una sesión

```mermaid
sequenceDiagram
    participant PC
    participant CAR as CAR (nodo 2)
    participant SAR

    PC->>CAR: CAP
    CAR->>SAR: 0x752 (petición remota)
    SAR-->>CAR: 0x752, dato 1
    CAR-->>PC: BC1 (control concedido)
    PC->>CAR: Comando de movimiento
    CAR->>SAR: 0x782 (posiciones y tiempo)
    PC->>CAR: Q
    SAR-->>CAR: 0x647 (estado)
    CAR-->>PC: + en movimiento, . parado
    PC->>CAR: REL
    CAR->>SAR: 0x732 (petición remota)
    CAR-->>PC: BR
```

### Cómo funciona el firmware

Un único bucle principal alterna dos tareas mediante sondeo:

1. **CAN → UART:** lee las tramas del SAR, actualiza el estado de captura y responde al PC.
2. **UART → CAN:** acumula caracteres hasta el retorno de carro, interpreta el comando y envía la trama correspondiente.

Decisiones de diseño:

- **Sin control no hay movimiento:** los comandos `#` se ignoran si el nodo no ha capturado el brazo.
- **Sincronización con el SAR:** si su broadcast indica que el brazo está libre, el nodo da por perdido el control.
- **Uso moderado del bus:** sin captura, el estado se solicita como máximo una vez cada 250 ms.
- **Entrada acotada:** el búfer admite 127 caracteres por comando y descarta los sobrantes.

## Tecnologías

| Área | Tecnología |
|---|---|
| Lenguajes | C++ (firmware), Python (script de prueba) |
| Framework | Mbed OS (`CAN`, `BufferedSerial`, `Timer`) |
| Compilación y carga | PlatformIO |
| Comunicaciones | CAN con identificadores estándar de 11 bits, UART |
| Hardware | ST NUCLEO-F103RB, Lynxmotion RIOS con SSC-32U |

## Instalación

### Requisitos

- [PlatformIO Core](https://docs.platformio.org/en/latest/core/index.html) o su extensión para VS Code.
- Una placa NUCLEO-F103RB y un transceptor CAN.
- Un SAR compatible con CANbridge conectado al brazo.

### Conexiones

| Señal | Pin | Configuración |
|---|---|---|
| CAN RX | `D15` | 250 kbps |
| CAN TX | `D14` | 250 kbps |
| UART TX | `PA_2` | 115200 bps |
| UART RX | `PA_3` | 115200 bps |

### Compilar y cargar

```bash
git clone https://github.com/0xaleberleon/RIOS-remote-access.git
cd RIOS-remote-access

pio run                    # compilar
pio run --target upload    # cargar en la placa
pio device monitor         # abrir la consola serie
```

El número de nodo se define en `src/main.cpp` con `const int n = 2` y admite valores de 1 a 6. Cada CAR del bus debe usar uno distinto.

## Uso

Los comandos no distinguen mayúsculas de minúsculas y terminan con un retorno de carro (`\r`).

| Comando | Acción | Respuesta |
|---|---|---|
| `CAP` | Solicita el control del brazo | `BC1` concedido, `BC0` rechazado |
| `#<canal> P<µs> ... T<ms>` | Mueve uno o varios motores (requiere control) | Ninguna |
| `Q` | Pregunta si el brazo se está moviendo | `+` en movimiento, `.` parado |
| `VER` | Pide la versión de la controladora | `BSSC32-1.06XE` o `BSSC32-1.2-USB` |
| `REL` | Libera el control | `BR` siempre |

### Parámetros de movimiento

| Parámetro | Rango | Comportamiento |
|---|---|---|
| Canal `#` | 0 a 5 | Los canales fuera de rango se ignoran |
| Pulso `P` | 500 a 2500 µs | Se limita al rango y se convierte a una posición de 0 a 100 % |
| Tiempo `T` | 500 a 3000 ms | Opcional; se limita al rango. Si falta, el SAR aplica 1000 ms |

### Ejemplo: de texto a trama CAN

```text
#0 P1500 #1 P2000 T1000
```

El nodo 2 lo convierte en esta trama:

```text
ID 0x782   Datos: 32 4B 80 80 80 80 03 E8
                  │  │  └────┬────┘ └─┬─┘
                  │  │       │        └─ tiempo: 1000 ms
                  │  │       └────────── motores 2 a 5: sin cambios (0x80)
                  │  └────────────────── motor 1: 75 %
                  └───────────────────── motor 0: 50 %
```

## Protocolo CANbridge

`n` es el número de nodo del CAR.

| Identificador | Sentido | Función |
|---|---|---|
| `0x541` | SAR → CAR | Broadcast con el estado del SAR |
| `0x647` | CAR ↔ SAR | Estado de los motores |
| `0x730 + n` | CAR → SAR | Liberación del control |
| `0x750 + n` | CAR ↔ SAR | Petición y respuesta de captura |
| `0x780 + n` | CAR → SAR | Movimiento: 6 bytes de posición y 2 opcionales de tiempo |
| `0x7FF` | CAR ↔ SAR | Versión de la controladora |

## Pruebas

`test_carb.py` envía comandos por el puerto serie y muestra las respuestas para revisarlas a mano. Está pensado para ejecutarse con la placa conectada y **sin SAR**:

```bash
pip install pyserial
python test_carb.py
```

El puerto por defecto es `/dev/ttyACM0`; en Windows, cámbialo en el script por el `COMx` correspondiente.

| Comando | Resultado esperado sin SAR |
|---|---|
| `REL` | `BR` |
| `VER`, `CAP`, `Q`, `#0 P1500 T1000` | Sin respuesta |

## Estructura del repositorio

```text
.
├── src/main.cpp       Firmware del CAR
├── test_carb.py       Script de prueba por puerto serie
└── platformio.ini     Configuración de la placa y del framework
```

## Autor

**Alejandro Bermúdez de León** · [@0xaleberleon](https://github.com/0xaleberleon)
