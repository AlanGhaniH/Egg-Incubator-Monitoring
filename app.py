from socket_server import dictionary, start_server
from dotenv import load_dotenv
import os
import threading
from flask import Flask, jsonify, render_template

# Load environment variables
load_dotenv()
host = os.getenv("HOST", "127.0.0.1")
socket_port = int(os.getenv("SOCKET_PORT", 2000))
web_port = int(os.getenv("WEB_PORT", 5000))


# Flask App
app = Flask(__name__)

@app.route('/')
def index():
    return render_template('index.html')

@app.route('/data')
def get_data(dictionary=dictionary):
    
    return jsonify({
        "temps": [float(t) for t in dictionary['temp']],
        "hums": [float(h) for h in dictionary['hum']],
        "thermostatTemps" : [float(h) for h in dictionary['thermostatTemp']],
        "timestamps": dictionary.get("time", [str(i+1) for i in range(len(dictionary['temp']))])
    })

def run_flask():
    app.run(host=host, port=web_port,debug=False, use_reloader=False)

if __name__ == "__main__":
    flask_thread = threading.Thread(target=run_flask)
    flask_thread.daemon = True
    flask_thread.start()

    start_server(host=host, port=socket_port)