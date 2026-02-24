import paho.mqtt.client as mqtt
import time

# Configuration
BROKER_IP = "192.168.137.233" 
TOPIC = "device/boolean_status"  # Changed name to be more generic

def on_connect(client, userdata, flags, reason_code, properties):
    if reason_code == 0:
        print(f"✅ SUCCESS: Connected to {BROKER_IP}")
    else:
        print(f"❌ FAILED: Connection error code {reason_code}")

# Initialize with Callback Version 2
client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="PC_Brain")
client.on_connect = on_connect

try:
    print(f"Connecting to {BROKER_IP}...")
    client.connect(BROKER_IP, 1883, keepalive=60) 
    client.loop_start()

    print("--- MQTT Terminal Ready ---")
    print("Type your message and press Enter to send. Type 'exit' to quit.")
    
    while True:
        # Get raw input from the user
        payload = input("Enter payload to send: ")
        
        if payload.lower() == 'exit':
            break
            
        # Send the exact string entered
        client.publish(TOPIC, payload)
        print(f"📤 Sent: '{payload}' to {TOPIC}\n")
        
except KeyboardInterrupt:
    print("\nStopping...")
except Exception as e:
    print(f"⚠️ Connection Error: {e}")
finally:
    client.loop_stop()
    client.disconnect()