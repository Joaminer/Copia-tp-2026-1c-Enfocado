import socket
import struct
import time

# Opcodes exactos extraídos de tu estructuras.h
HANDSHAKE_KM_OPERACIONES = 5
HANDSHAKE_KM_ALERTAS = 6
MEMORIA_CORRUPTA = 34

PUERTO_KM = 8000 # Puerto donde el Scheduler espera encontrar a la memoria

def main():
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    # Permite reusar el puerto instantáneamente si cortás el script
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1) 
    server.bind(('127.0.0.1', PUERTO_KM))
    server.listen(2)

    print(f"🖥️  Simulador de Kernel Memory escuchando en el puerto {PUERTO_KM}...")
    print("⏳ Levantá ahora el Kernel Scheduler con Valgrind...")

    socket_operaciones = None
    socket_alertas = None

    # Atajamos las dos conexiones que hace el Scheduler al arrancar
    for _ in range(2):
        conn, addr = server.accept()
        handshake = struct.unpack('<i', conn.recv(4))[0]
        
        if handshake == HANDSHAKE_KM_OPERACIONES:
            print("✅ Hilo de OPERACIONES conectado.")
            socket_operaciones = conn
        elif handshake == HANDSHAKE_KM_ALERTAS:
            print("✅ Hilo de ALERTAS conectado.")
            socket_alertas = conn

    if not socket_alertas:
        print("❌ Error: No se conectó el hilo de alertas.")
        return

    input("\n🔥 Presioná ENTER para enviar MEMORIA_CORRUPTA al Scheduler y detonar el BSOD...")
    
    # Enviamos el opcode fatal estrictamente por el socket de alertas
    socket_alertas.sendall(struct.pack('<i', MEMORIA_CORRUPTA))
    print("💥 Opcode 34 (MEMORIA_CORRUPTA) enviado. Revisá la terminal de Valgrind.")

    time.sleep(1) # Le damos un segundito al Scheduler para que lo lea antes de cerrar
    socket_operaciones.close()
    socket_alertas.close()
    server.close()

if __name__ == '__main__':
    main()