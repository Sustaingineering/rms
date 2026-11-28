import time
import board
from adafruit_dps310.basic import DPS310 #DPS310
import adafruit_sht4x #SHT45
from analogio import AnalogIn #pins for microcontroller

analog_2in = AnalogIn(board.A1)
i2c = board.I2C()

########## To Edit #####################
#True = Data read from sensor
#False = Data ignored from sensor 
print_anemometer = True
print_SHT45 = True
print_DPS310 = True

# TO CALIBRATE ANEMOMETER, MAKE SURE IT IS NOT SPINNING FOR THE FIRST 10s
# If this is not possible, change this variable to false
anemometer_calibration = True

#DPS310
if print_DPS310 == True:
    dps310 = DPS310(i2c)

#SHT45
if print_SHT45 == True:
    sht = adafruit_sht4x.SHT4x(i2c)
    sht.mode = adafruit_sht4x.Mode.NOHEAT_HIGHPRECISION

def get_voltage(pin):
    return (pin.value * 3.3) / 65536

def get_anemometer_voltage(pin):
  # max expected V is 3.3V  
    return (pin.value * 3.3) / 65536

timestart = time.time()

average_anemo_speed = 0
average_anemo_speed_count = 0

anemometer_offset = 0.0

while True:

    # Order: Wind Speed, Temperature, Humidity, Pressure

    if print_anemometer:
        # calculate anemometer offset for 10 seconds
        # IMPORTANT: MAKE SURE THE ANEMOMETER IS NOT SPINNING DURING THIS TIME
        while anemometer_calibration and (time.time() - timestart) <= 10:
            voltage = get_anemometer_voltage(analog_2in)
            curr_speed = voltage*1000*0.003 * (10/3.3)

            average_anemo_speed += curr_speed
            average_anemo_speed_count += 1

            time.sleep(0.1)

            anemometer_offset = average_anemo_speed / average_anemo_speed_count

        anemometer_calibration = False

        #anometer voltage reading
        voltage = get_anemometer_voltage(analog_2in)
        # convert 1000 V to mV and apply conversion
        # original formula: 1000 * 0.003 * voltage if our voltage is 0 - 10V
        # since voltage is 0 - 3.3V, we need to scale it up to 10V by multiplying by (10/3.3)
        curr_speed = voltage*1000*0.003 * (10/3.3) - anemometer_offset

        print(f"{curr_speed:4.5f}", end=',')

    #SHT45 Sensor
    if print_SHT45:
        sht_temp, sht_humidity = sht.measurements
        print(f"{sht_temp:.2f},{sht_humidity:.2f}", end=',')
    
    #DPS310 Sensor
    if print_DPS310:
        dps_pressure = dps310.pressure
        print(f"{dps_pressure:.2f}", end='')

    print("")
    time.sleep(1)
