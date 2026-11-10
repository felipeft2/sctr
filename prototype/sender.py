import random as rand
import socket

UDP_IP = '0.0.0.0'
UDP_PORT = 5005
MSG = f'{rand.randint()}\n{rand.randint()}'

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.sendto(bytes(MSG, 'utf-8'), (UDP_IP, UDP_PORT))
