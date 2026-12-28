#include "mbed.h"                                        
#include <string.h>                                      
#include <ctype.h>                                      

#define BROADCAST   0x541                                // ID CAN: broadcast del SAR (identificador y estado)
#define CAPTURA     0x750                                // ID base de captura 
#define STATUS      0x647                                // ID CAN: estado de los motores
#define VERSION     0x7FF                                // ID CAN: versión del controlador del brazo
#define RELEASE     0x730                                // ID base de liberación 
#define MOVE        0x780                                // ID base de movimiento 


// Inicializacion de la interfaz UART para la consola de usuario (pines PA_2, PA_3 a 115200 baudios)
static BufferedSerial pc(PA_2, PA_3, 115200);            // UART con el PC: TX=PA_2, RX=PA_3, 115200 bps
static CAN can_bus(D15, D14, 250000);                    // Bus CAN: RX=D15, TX=D14, 250 kbps

const int n = 2;                                         // Número de nodo de este CARb (admite 1..6)
bool peticion_status = false;                            // true tras recibir Q: hay que contestar al próximo status
bool captura = false;                                    // true mientras este CARb tiene el control del brazo

// Prototipo de la función para enviar un comando de movimiento a través del bus CAN
void enviarMovimiento(const char *cadena, int nodo_n, CAN &bus); // Declaración: la función se define al final del fichero


int main(void)                                           
{                                                        

    char buffer[128] = {};                               // Aquí se acumula el comando recibido por serie (hasta 127 caracteres)
    int i = 0;                                           // Número de caracteres guardados en buffer

    Timer reloj_status;                                  // Tiempo desde la última petición de status
    reloj_status.start();

    while(1) {                                           
        
        // ZONA 1: LECTURA DEL BUS CAN / RESPUESTA A LYNXDDE  //
        
        CANMessage msg_rx;                                    // Variable donde se guardará la trama CAN recibida
        if (can_bus.read(msg_rx) && msg_rx.type == CANData) { // Si ha llegado una trama y es de datos (RTR = 0), se procesa
            
            // 1. Broadcast del SAR (ID: 541hex)
            if (msg_rx.id == BROADCAST) {                // ¿Es el broadcast del SAR?
                if (msg_rx.data[1] == 0) {               // 2.º byte = 0: el brazo está libre
                    captura = false;                     // Por tanto, ya no tenemos el control
                }                                        
            }                                            
            // 2. Respuesta a captura (ID: 750hex + n)
            else if (msg_rx.id == (CAPTURA + n)) {       // ¿Es la respuesta a nuestra petición de captura?
                if (msg_rx.data[0] == 1) {               // 1er byte = 1: captura aceptada
                    captura = true;                      // Se confirma la captura
                    pc.write("BC1\r", 4);                // Avisa a LynxDDE: BC1 (4 bytes)
                } else {                                 // Cualquier otro valor: captura rechazada
                    captura = false;                     // No tenemos el control
                    pc.write("BC0\r", 4);                // Avisa a LynxDDE: BC0 (4 bytes)
                }                                        
            }                                            
            // 3. Status de motores (ID: 647hex)
            else if (msg_rx.id == STATUS) {              // ¿Es una trama de estado de motores?
                if (peticion_status) {                   // Solo se contesta si LynxDDE lo pidió con Q
                    if (msg_rx.data[0] == 0) {           // 0: motores detenidos
                        pc.write(".", 1);                // Responde "." (movimiento terminado)
                    } else if (msg_rx.data[0] == 1) {    // 1: motores en movimiento
                        pc.write("+", 1);                // Responde "+" (aún moviéndose)
                    }                                    
                    peticion_status = false;             // Petición atendida: no se contesta al próximo status salvo que haya otra Q
                }                                        
            }                                            
            // 4. Versión de firmware (ID: 7FFhex)
            else if (msg_rx.id == VERSION) {             // ¿Es la respuesta con la versión?
                if (msg_rx.data[0] == 0x01) {            // Código 01
                    pc.write("BSSC32-1.06XE\r", 14);     // Responde la versión con el prefijo B de puente (14 bytes)
                } else if (msg_rx.data[0] == 0x02) {     // Código 02
                    pc.write("BSSC32-1.2-USB\r", 15);    // Responde la versión con el prefijo B de puente (15 bytes)
                }                                        
            }                                            
        }                                                

        
        // Sin captura el SAR no emite status: se pide, como mucho cada 250 ms para no saturarlo
        if (peticion_status && !captura && reloj_status.elapsed_time() >= std::chrono::milliseconds(250)) {
            CANMessage trama;
            trama.id = STATUS;               // Identificador 647hex
            trama.type = CANRemote;          // Petición remota (RTR = 1)
            trama.format = CANStandard;
            trama.len = 0;
            can_bus.write(trama);
            reloj_status.reset();
        }

        // ZONA 2: LECTURA DE LA UART  //
        
        
        if (pc.readable()) {                             // Verifica si hay datos disponibles en la UART
            char caracter;                               // Variable para un carácter
            pc.read(&caracter, 1);                       // Lee un carácter de la UART

            // Detección de fin de comando mediante retorno de carro (ASCII 13)
            if (caracter == 13) {                        // El retorno de carro (ASCII 13) marca el fin del comando
                buffer[i] = '\0';                        // Cierra la cadena con el terminador nulo

                // Conversión de toda la cadena a mayúsculas para ignorar mayúsculas/minúsculas al procesar
                for (int j = 0; j < i; j++) {            // Recorre todos los caracteres recibidos
                    buffer[j] = toupper(buffer[j]);      // Pasa a mayúsculas para no distinguir mayúsculas/minúsculas
                }                                        // Fin del bucle de conversión

                if (i > 0) {                             // Solo se procesa si el comando no está vacío
                    
                    if (strcmp(buffer, "CAP") == 0) {    // Comando CAP: pedir el control del brazo
                        if (captura) {                    // Ya es nuestro: un rechazo del SAR nos haría perder el control
                            pc.write("BC1\r", 4);
                        } else {
                            //1. Formamos la trama de petición de captura (ID: 750hex + N)
                            CANMessage trama;                // Trama CAN a enviar
                            trama.id = CAPTURA + n;          // Identificador 750hex + N
                            trama.type = CANRemote;          // Petición remota (RTR = 1)
                            trama.format = CANStandard;      // ID estándar de 11 bits
                            trama.len = 0;                   // Sin datos
                            can_bus.write(trama);            // Envía la trama; la respuesta se trata arriba, en la parte CAN
                        }
                    }                                    
                    else if (strcmp(buffer, "REL") == 0) { // Comando REL: liberar el control
                        if(captura){                     // La trama CAN solo se envía si teníamos el control

                            //2. Formamos la trama de petición de liberación (ID: 730hex + N)
                            CANMessage trama;            // Trama CAN a enviar
                            trama.id = RELEASE + n;      // Identificador 730hex + N
                            trama.type = CANRemote;      // Petición remota (RTR = 1)
                            trama.format = CANStandard;  // ID estándar de 11 bits
                            trama.len = 0;               // Sin datos
                            can_bus.write(trama);        // Envía la liberación al SAR

                            captura = false;             // Dejamos de tener el control
                        
                        }                                
                        pc.write("BR\r", 3);             // Responde BR siempre, tuviéramos o no el control
                    }                                    
                    
                    else if (strcmp(buffer, "VER") == 0) { // Comando VER: pedir la versión
                        CANMessage trama;                // Trama CAN a enviar
                        trama.id = VERSION;              // Identificador 7FFhex
                        trama.type = CANRemote;          // Petición remota (RTR = 1)
                        trama.format = CANStandard;      // ID estándar de 11 bits
                        trama.len = 0;                   // Sin datos
                        can_bus.write(trama);            // Envía la petición de versión
                    }                                    
                    else if (strcmp(buffer, "Q") == 0) { // Comando Q: preguntar si el brazo se está moviendo
                        peticion_status = true;          // Se contesta con el próximo status que llegue
                    }                                    
                    else if (buffer[0] == '#') {         // Comando de movimiento: empieza por #
                       if(captura){                      // Solo se mueve si tenemos el control
                            enviarMovimiento(buffer, n, can_bus); // Traduce el texto a una trama CAN y la envía
                       }                                
                    }                                                      
                }                                        
                i = 0;                                   // Se reinicia el índice para el próximo comando
            }                                            
            
            // Si el carácter es imprimible (ASCII >= 32), se agrega al buffer
            else if (caracter >= 32){                    // Carácter imprimible (ASCII >= 32): forma parte del comando
                if (i < (int)(sizeof(buffer) - 1)) {     // Si queda sitio (reservando el terminador nulo)
                    buffer[i] = caracter;                // Guarda el carácter
                    i++;                                 // Avanza la posición
                }                                        
            }                                            
        }                                                
    }                                                    
}                                                        

// Función para enviar un comando de movimiento a través del bus CAN
void enviarMovimiento(const char *cadena, int nodo_n, CAN &bus){ // Convierte un comando "#ch Ppw ... Ttiempo" en una trama CAN

    CANMessage trama;                                    // Trama CAN a rellenar
    trama.id = MOVE + nodo_n;                            // Identificador 780hex + N
    trama.type = CANData;                                // Trama de datos (RTR = 0)
    trama.format = CANStandard;                          // ID estándar de 11 bits

    for(int k = 0; k < 6; k++){                          // Recorre los 6 motores
        trama.data[k] = 0x80;                            // 0x80 = este motor no se mueve
    }                                                    

    bool motor_valido = false;                           // Pasa a true si hay al menos un motor correcto
    int tiempo_ms = 0;                                   // Tiempo pedido (0 = no indicado)
    const char *ptr = cadena;                            // Puntero que recorre el comando

    while (*ptr != '\0') {                               // Hasta el final de la cadena
        if(*ptr == '#'){                                 // '#' introduce un número de canal
            ptr++;                                       // Salta el '#'
            char *fin_ch = NULL;                         // strtol dejará aquí dónde termina el número
            int ch = strtol(ptr, &fin_ch, 10);           // Lee el número de canal en base 10

            if (fin_ch != ptr) {                         // Si había realmente un número
                ptr = fin_ch;                            // Salta al final del número de canal
                while (*ptr == ' ') ptr++;               // Ignora espacios entre #ch y Ppw

                if (*ptr == 'P') {                       // 'P' introduce el ancho de pulso
                    ptr++;                               // Avanza más allá de 'P'
                    char *fin_pw = NULL;                 // strtol dejará aquí dónde termina el número
                    int pw = strtol(ptr, &fin_pw, 10);   // Lee el ancho de pulso en microsegundos

                    if (fin_pw != ptr) {                 // Si había realmente un número
                        ptr = fin_pw;                    // Salta al final del ancho de pulso

                        if (ch >= 0 && ch <= 5) {        // Solo existen los motores 0..5
                            if (pw < 500)  pw = 500;     // Limita al mínimo, 500 us
                            if (pw > 2500) pw = 2500;    // Limita al máximo, 2500 us

                            // Escalar 500..2500 us -> 0..100% con redondeo
                            trama.data[ch] = (uint8_t)((pw - 500 + 10) / 20); // Guarda la posición en % en el byte del motor
                            motor_valido = true;         // Hay algo que enviar
                        }                                
                    }                                    
                }                                        
            }                                            
        } else if(*ptr == 'T'){                          

            ptr++;                                       // Salta la 'T'
            char *fin_t = NULL;                          // strtol dejará aquí dónde termina el número
            int t = strtol(ptr, &fin_t, 10);             // Lee el tiempo en milisegundos

            if (fin_t != ptr) {                          // Si había realmente un número
                ptr = fin_t;                             // Salta al final del valor de tiempo
                if (t < 500)  t = 500;                   // Mínimo 500 ms
                if (t > 3000) t = 3000;                  // Máximo 3000 ms
                tiempo_ms = t;                           // Guarda el tiempo
            }                                            // Fin del if de tiempo leído

        } else {                                         // Cualquier otro carácter (espacios, etc.)
            ptr++;                                       // se salta
        }                                                // Fin de la selección por carácter
    }                                                    // Fin del recorrido del comando
    if(!motor_valido){                                   // Si no hay ningún motor válido
        return;                                          // no se envía nada
    }                                                    // Fin de la comprobación
    if (tiempo_ms > 0) {                                 // Si se indicó tiempo
        trama.len = 8;                                   // Trama de 8 bytes: 6 motores + tiempo
        trama.data[6] = (tiempo_ms >> 8) & 0xFF;         // Byte alto del tiempo (TMSB, big-endian)
        trama.data[7] = tiempo_ms & 0xFF;                // Byte bajo del tiempo (TLSB)
    } else {                                             // Si no se indicó tiempo
        trama.len = 6;                                   // Trama de 6 bytes; el SAR aplica 1000 ms por defecto
    }                                                    // Fin del if de tiempo
    bus.write(trama);                                    // Envía la trama de movimiento
}                                                        // Fin de la función
