# Weather Station: Hardware and Project Suggestions

## Recommended starting setup

The Raspberry Pi should stay indoors. It will collect local sensor readings,
store a short local backup, and send one validated hourly reading to the web
server. The web server should expose a small password-protected HTTPS endpoint;
the Raspberry Pi should not connect directly to the database.

### Raspberry Pi

For a reliable, easy-to-maintain first system, buy:

- **Raspberry Pi 5, 2 GB RAM**, preferably as an official starter kit
- Official Raspberry Pi 5 USB-C power supply
- 32 GB or larger application-rated microSD card
- Raspberry Pi case with passive cooling or a quiet fan
- Ethernet cable if a wired connection is available

The 4 GB version is fine if the price difference is small, but the 2 GB model
is enough for a headless Python collector. A Raspberry Pi 4 with 2 GB RAM is
also adequate if it is available for substantially less.

Do not use the Raspberry Pi 5 desktop power connector or a generic phone
charger. An unstable power supply commonly causes random SD-card and sensor
problems. An uninterruptible power supply (UPS) is a useful later addition, not
a requirement.

## Indoor sensors

### Indoor module

Use one **Sensirion SHT31-D module** for indoor temperature and humidity. Choose
an I2C version on a documented 3.3 V breakout board.

The SHT31-D does not measure air pressure. Add a separate pressure sensor later
if pressure is desired. Keep the indoor sensor away from direct sunlight, the
Raspberry Pi power supply, radiators, windows, and vents.

### Recommended air-quality addition

A useful indoor upgrade is a **Sensirion SCD41 or SCD40 module**. It measures:

- CO2
- Temperature
- Humidity

CO2 is a good indication of ventilation in an occupied room, but these modules
need periodic calibration in fresh air. If indoor air quality is a priority,
the SCD41 can replace a basic temperature/humidity module.

A PM2.5 sensor such as the **PMS5003** can be added later. It consumes more
power, produces noise, and requires regular air flow and maintenance, so it is
not recommended for the first version.

## Outdoor sensors

### Temperature and humidity

Recommended outdoor sensor:

- **Sensirion SHT31-D module**, installed in a louvered radiation
  shield
- Waterproof but breathable enclosure; the actual sensor must remain exposed
  to moving air

Do not use a DHT11 or DHT22 for the permanent station. They are inexpensive but
less stable, slower, and more awkward to validate than the proposed modern
digital sensors.

### Recommended outdoor measurement node

For a balcony or a sensor several metres from the Raspberry Pi, buy a small
**ESP32 development board** and connect the outdoor sensor to that board. The
ESP32 can read the sensor and send values to the Raspberry Pi over the home
Wi-Fi network. The Raspberry Pi remains the central collector.

This is more reliable than running a long I2C cable outdoors:

```text
Outdoor SHT31-D -> short I2C wire -> ESP32
                                           |
                                           | Wi-Fi/LAN
                                           v
Raspberry Pi -> HTTPS -> Web server -> Database -> Website
```

Power the ESP32 with a regulated USB supply in a weather-protected location.
Only the sensor and radiation shield need to be exposed to the outside air.

If the outdoor sensor is very close to the Raspberry Pi, a short 3.3 V I2C
cable (approximately one metre or less) can connect it directly during an
initial prototype. For longer runs, use the ESP32 approach or an RS-485 sensor
rather than extending ordinary I2C wiring.

### Useful later weather instruments

After temperature and humidity work, consider:

- **Tipping-bucket rain gauge** (reed switch or pulse output)
- **Cup anemometer** (wind speed)
- **Wind vane** (wind direction)
- **UV/light sensor**, such as a VEML6075 or equivalent outdoor-rated unit
- **Ambient light sensor**, such as a BH1750, behind suitable protection

A matched weather-meter set for wind and rain is easier to mount and calibrate
than mixing unrelated mechanical instruments. Check that the chosen set
documents its pulse counts, switch contacts, and wiring. These instruments can
connect to the ESP32 GPIO pins; electrical protection and suitable enclosure
entries are required.

## Recommended first purchase

Keep the first build small and dependable:

1. Raspberry Pi 5 (2 GB), official power supply, 32 GB microSD card, and case.
2. One indoor SHT31-D breakout board.
3. One ESP32 development board.
4. One outdoor SHT31-D breakout board.
5. Outdoor louvered radiation shield and weather-resistant electrical box.
6. 3.3 V-compatible jumper wires, breadboard, and a short Ethernet cable.
7. USB power supply and cable for the ESP32.
8. Optional: Sensirion SCD40/SCD41 indoor CO2 module.

Before buying a sensor module, verify the listing states:

- Operating voltage includes **3.3 V**
- Interface is **I2C**
- Pinout and I2C address are documented
- Library or driver source is available
- The outdoor sensor board does not require an unprotected exposed PCB

## Installation and safety notes

- Never expose the Raspberry Pi, ESP32, USB power supplies, or mains equipment
  directly to rain.
- Use proper cable glands and drip loops for outdoor wiring.
- Do not route low-voltage outdoor cables beside mains wiring.
- Keep all outdoor equipment at a safe distance from roof edges and overhead
  power lines. Do not install roof equipment alone.
- An outdoor radiation shield must allow airflow; a sealed clear box will heat
  in sunlight and give incorrect temperatures.
- Use 3.3 V logic with the proposed sensors. Do not connect 5 V GPIO signals
  directly to the Raspberry Pi.

## Software plan

The project should initially have three parts:

1. **Collector:** a small Python program on the Raspberry Pi reads sensors
   and sends an hourly payload over HTTPS.
2. **Ingestion service:** a small server-side endpoint authenticates the
   Raspberry Pi, validates values, and stores them in a database.
3. **Web dashboard:** interactive charts with day, month, and year views.

The Pi program should also save a limited local queue so temporary web-server
or internet outages do not lose readings. Hourly measurements can be aggregates
of more frequent samples, such as one reading every five minutes, rather than
a single potentially noisy measurement.

The collector should record at least:

- Station/sensor ID
- Measurement type
- Value and unit
- Device timestamp including UTC offset
- Server timestamp

The dashboard should support sensor selection, indoor/outdoor separation, date
ranges, minimum/maximum/average values, missing-data indication, and timezone
correct display.

## Information needed for the next project step

Before implementing the database, server ingestion service, Raspberry Pi
collector, and dashboard, please provide the following:

1. **Web server:** hosting provider, operating system, SSH access method, and
   whether Docker is allowed.
2. **Available server stack:** for example Nginx/Apache/Caddy and PHP, Node.js,
   or Python.
3. **Database:** MySQL/MariaDB or PostgreSQL, plus its version. If none exists,
   PostgreSQL is the proposed default.
4. **Domain and HTTPS:** existing domain/subdomain and whether Let's Encrypt or
   another certificate is already configured.
5. **Deployment:** Git-based deployment, CI/CD, control panel, or manual file
   upload.
6. **Raspberry Pi:** model, OS, network connection, and whether it has a
   fixed/reserved local IP address.
7. **Outdoor location:** distance from the indoor Pi, Wi-Fi signal, available
   power, balcony exposure, and weather conditions to protect against.
8. **Measurement choices:** temperature/humidity from both SHT31-D units plus
   optional pressure, CO2, rain, wind, UV, or light.
9. **Sampling and retention:** proposed five-minute local samples, hourly
   uploads, and how many years of history should be retained.
10. **Dashboard preferences:** existing website stack, public/private access,
    preferred language, and timezone.
11. **Hardware budget and country:** useful for choosing available module brands
    and avoiding incompatible or unavailable parts.

Do not put database passwords, SSH private keys, or other secrets in the
repository. They will be supplied to the application through protected
environment or server configuration.
