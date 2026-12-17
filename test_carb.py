import serial
import time

# Ajusta el puerto si aparece como /dev/ttyACM1
ser = serial.Serial('/dev/ttyACM0', 115200, timeout=0.5)
time.sleep(2)  # Esperar a que la placa salga del reset tras abrir el puerto
ser.write(b'\r')  # descarta restos que hayan quedado en el buffer de la placa
time.sleep(0.1)
ser.reset_input_buffer()

def probar_comando(cmd):
    ser.write((cmd + '\r').encode('ascii'))
    time.sleep(0.1)
    respuesta = ser.read_all()
    print(f"Enviado: {cmd!r:18} -> Recibido: {respuesta!r}")

# 1. REL debe devolver b'BR\r' incluso sin bus CAN conectado
probar_comando("REL")

# 2. Estos comandos deben mantener silencio absoluto sin SAR conectado (b'')
probar_comando("VER")
probar_comando("CAP")
probar_comando("Q")
probar_comando("#0 P1500 T1000")

time.sleep(1.5)  # deja terminar el movimiento
probar_comando("REL")

ser.close()
