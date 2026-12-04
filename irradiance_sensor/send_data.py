import serial
import time
import paho.mqtt.client as mqtt
from dotenv import load_dotenv
import os

load_dotenv()

# Config
# Plain ESP32 (CH340/CP2102 USB chip) shows up as /dev/ttyUSB0.
# ESP32-S3 / C3 (native USB) shows up as /dev/ttyACM0.
# Run `ls /dev/tty*` with the board unplugged and plugged in to check.
SERIAL_PORT       = '/dev/ttyUSB0'
BAUD_RATE         = 115200
MQTT_BROKER       = "io.adafruit.com"
ADAFRUIT_USERNAME = "SustaingineeringElec"
ADAFRUIT_KEY      = os.getenv('ADAFRUIT_KEY')
PUBLISH_INTERVAL  = 30  # seconds

# Adafruit IO feeds (create these in Adafruit IO first)
FEED_IRRADIANCE = "irradiance"          # W/m^2 (estimated)
FEED_CURRENT    = "irradiance-current"  # mA through the 10 W reference panel

# Client setup
client = mqtt.Client()
client.username_pw_set(ADAFRUIT_USERNAME, ADAFRUIT_KEY)

print("Connecting...")
rc = client.connect(MQTT_BROKER, 1883, 60)
print("connect() returned:", rc == 0)

client.loop_start()


def clean_and_send(data_string):
    # ESP32 line format: DATA,<current_mA>,<panel_V>,<irradiance_Wm2>,<main_panel_potential_W>
    try:
        data_parts = data_string.strip().split(",")
        current_mA = data_parts[1]
        panel_V    = data_parts[2]
        irradiance = data_parts[3]

        print("Connected:", client.is_connected())

        r1 = client.publish(f"{ADAFRUIT_USERNAME}/feeds/{FEED_IRRADIANCE}", irradiance)
        r2 = client.publish(f"{ADAFRUIT_USERNAME}/feeds/{FEED_CURRENT}", current_mA)

        print(f"Publishing result: {r1.rc}, {r2.rc}")  # 0 means publication is successful
        print(f"Sent: Irradiance: {irradiance} W/m2, Current: {current_mA} mA, Panel: {panel_V} V")
    except Exception as e:
        print(f"Error occurred: {type(e).__name__}: {e}")


# Main loop
with serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=1) as ser:
    last_send = 0
    while True:
        line = ser.readline().decode('utf-8', errors='ignore')

        # The ESP32 also prints human-readable lines; only DATA lines are sent
        if line.startswith("DATA,") and (time.monotonic() - last_send) > PUBLISH_INTERVAL:
            clean_and_send(line)
            last_send = time.monotonic()
