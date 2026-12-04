## Irradiance Sensor

Estimates solar irradiance (W/m²) from a small reference panel mounted beside the main 445 W panel at the same angle.

A 10 W panel (Waveshare 18 V, Isc 0.60 A) is held near short circuit by a 1 Ω load, so its current is roughly proportional to sunlight. An INA228 measures that current, and an ESP32 calculates:

```
G ≈ 1000 × I_INA228 / 0.60 A   [W/m²]
```

The result is labelled *estimated* irradiance. It isn't yet calibrated against a reference meter, and there is no temperature correction (`CAL_FACTOR = 1.0`).

### Wiring

See [schematic.pdf](schematic.pdf).

| From | To |
|---|---|
| Panel + | INA228 VIN+ (jumper VBUS → VIN+) |
| INA228 VIN− | 1 Ω 10 W resistor → Panel − |
| Panel − | ESP32 GND |
| INA228 VIN | ESP32 3V3 (not 5V) |
| INA228 GND | ESP32 GND |
| INA228 SDA | GPIO21 (plain ESP32) / GPIO8 (S3, C3) |
| INA228 SCL | GPIO22 (plain ESP32) / GPIO9 (S3, C3) |

Expected at full sun: ≈ 0.60 A, 9 mV across the 15 mΩ shunt, 0.61 V panel voltage, 0.36 W in the load.

### Files

- `esp32_irradiance/main.cpp`: ESP32 firmware (Arduino). It prints readable output and, every second, a `DATA,<current_mA>,<panel_V>,<irradiance_Wm2>,<main_panel_potential_W>` line.
- `send_data.py`: runs on the Raspberry Pi. It reads the `DATA` lines over USB and publishes irradiance and current to Adafruit IO, like the other sensors.
- `schematic.pdf`: one-page wiring schematic.

### Uploading the firmware (VS Code + PlatformIO)

1. Open the `irradiance_sensor` folder itself in VS Code with the PlatformIO extension installed.
2. In `platformio.ini`, set `default_envs` to match the chip: `esp32dev`, `esp32s3` or `esp32c3`.
3. Click **Upload** (→) in the bottom bar, then **Serial Monitor** (plug icon). The INA228 library installs automatically.

### Uploading the firmware (Arduino IDE 2)

1. Install ESP32 support: Boards Manager → **esp32 by Espressif Systems**.
2. Library Manager → **Adafruit INA228** (install with dependencies).
3. Make a new sketch, paste in the contents of `esp32_irradiance/main.cpp`, and pick the board that matches the chip: **ESP32 Dev Module**, **ESP32S3 Dev Module** or **ESP32C3 Dev Module**. The I²C pins follow automatically.
4. On S3 and C3 boards, set Tools → **USB CDC On Boot → Enabled**.
5. Upload. If it hangs at "Connecting…", hold **BOOT**. Open the Serial Monitor at 115200 baud.

Live web page: with `WIFI_SSID` empty the ESP32 makes its own network. Join **Irradiance-Sensor** (password `solar1234`) and open http://192.168.4.1. To use a 2.4 GHz hotspot instead, set `WIFI_SSID`/`WIFI_PASS`, but don't commit them.

### Sending to Adafruit IO (Raspberry Pi)

1. Create the feeds `irradiance` and `irradiance-current` in Adafruit IO.
2. Plug the ESP32 into the Pi and check its port (`/dev/ttyUSB0` or `/dev/ttyACM0`), then set `SERIAL_PORT` in `send_data.py`.
3. Put `ADAFRUIT_KEY=...` in a `.env` file next to the script.
4. `pip install pyserial paho-mqtt python-dotenv`, then `python send_data.py`.
