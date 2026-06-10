import socket
import json
from datetime import datetime

dictionary_file = "Iotdata.json"
dictionary = {}

try:
    with open(dictionary_file, "r") as f:
        dictionary = json.load(f)
except (FileNotFoundError, json.JSONDecodeError):
    dictionary = {'temp': [], 'hum': [], 'time': [], 'thermostatTemp': []}
    
def save_dictionary():
    with open(dictionary_file, "w") as f:
        json.dump(dictionary, f, indent=4)

def handle_client(client_socket):
    try:
        data = client_socket.recv(1024).decode().strip()
        parse = data.split(',')
        
        now = datetime.now().strftime('%H:%M:%S')
        print(f"{parse[0]}°C\t{parse[1]}%\t{parse[2]}\t{now}")
        dictionary['temp'].append(parse[0])
        dictionary['hum'].append(parse[1])
        dictionary['thermostatTemp'].append(parse[2])
        dictionary['time'].append(now)
        save_dictionary()
        
        
    except Exception as e:
        print("Client error:", e)
    finally:
        client_socket.close()

def start_server(host='0.0.0.0', port=2040):
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.bind((host, port))
    server.listen(5)
    print(f"[✓] Socket server listening on {host}:{port}")
    while True:
        client_socket, addr = server.accept()
        print(f"[+] Data from {addr}")
        handle_client(client_socket)
        
