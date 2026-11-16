import random as rand
import socket
import time

UDP_IP = '127.0.0.1'
UDP_PORT = 5005

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
for i in range(10):
    msg = f'{i}\n{rand.randint(1, 100)}'
    sock.sendto(bytes(msg, 'utf-8'), (UDP_IP, UDP_PORT))
    # time.sleep(2)