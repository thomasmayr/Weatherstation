# Fritzing-Style Weather Station Sketch

![Weather station wiring sketch](./weatherstation-sketch.svg)

This sketch shows the proposed first build:

- A Raspberry Pi with an indoor SHT31-D sensor connected directly over I2C
- An ESP32 with an outdoor SHT31-D sensor connected over a short I2C cable
- Wi-Fi communication between the ESP32 and Raspberry Pi
- An HTTPS connection from the Raspberry Pi to the web server
- A server-side database and web dashboard

## Why there are two controllers

The Raspberry Pi is the central collector. It should stay indoors and remain
connected to the power supply and network.

The ESP32 is the outdoor sensor node. It reads the outdoor sensor, where the
Raspberry Pi is too large or difficult to power, and sends readings over
Wi-Fi. This also avoids extending ordinary I2C wiring over a long distance.

## Breadboard wiring

### Raspberry Pi to indoor SHT31-D

Use 3.3 V logic only.

| Raspberry Pi physical pin | GPIO function | SHT31-D pin |
| ---: | --- | --- |
| 1 | 3.3 V power | VIN/VCC |
| 3 | GPIO2 / SDA1 | SDA |
| 5 | GPIO3 / SCL1 | SCL |
| 6 | Ground | GND |

Some breakout boards label their power pin `VCC`, `VIN`, or `3V3`. Confirm that
the board supports 3.3 V before connecting it. Connect power last and check the
wiring before applying power.

### ESP32 to outdoor SHT31-D

GPIO assignments shown here use the common ESP32 DevKit layout. GPIO numbers
can be changed in the ESP32 firmware if a different board is selected.

| ESP32 pin | Function | SHT31-D pin |
| --- | --- | --- |
| 3V3 | 3.3 V power | VIN/VCC |
| GPIO21 | I2C SDA | SDA |
| GPIO22 | I2C SCL | SCL |
| GND | Ground | GND |

Keep the I2C connection inside the protected enclosure and as short as
practical. The actual SHT31-D sensor should sit in a ventilated radiation shield
outside the enclosure. It must be protected from direct rain while still
receiving moving air.

## Powering the outdoor ESP32

The safest default is to keep the mains-powered USB adapter indoors and route a
protected low-voltage USB/DC cable to the outdoor equipment:

```text
Indoor 230 V socket
        |
Safety-approved USB power supply
        |
Outdoor-rated low-voltage cable
        |
Weatherproof IP65/IP66 box
└─ 5 V power connection → ESP32
```

Requirements:

- Put the ESP32 and any USB/DC connections inside an IP65/IP66 electrical box.
- Use proper cable glands and drip loops at every enclosure entry.
- Use a regulated, safety-approved 5 V USB supply and a suitable USB cable.
- Keep a normal indoor USB charger out of outdoor weather and condensation.
- Keep the SHT31-D in its ventilated radiation shield outside the electronics box.
- Allow the sensor to receive moving air while protecting it from direct rain
  and sunlight.
- Check voltage drop if the cable is longer than approximately 3–5 metres.
  A longer installation may need approved 12 V DC cabling and a protected 5 V
  converter near the ESP32.
- Add suitable fuses and surge protection according to the selected supply
  arrangement.

Do not modify mains wiring unless qualified. Outdoor mains sockets, wall
penetrations, grounding, RCD/GFCI protection, and compliance with local
electrical rules should be handled by a qualified electrician. An alternative
for a small unit is an approved outdoor-rated low-voltage lighting or power
supply system designed for this environment.

## Before testing the electronics

1. Confirm the exact breakout-board pin labels.
2. Confirm that every I2C board uses 3.3 V-compatible logic.
3. Build with all power disconnected.
4. Inspect power and ground connections before switching the boards on.
5. Use one verified I2C address per bus. The SHT31-D typically uses `0x44` or
   `0x45`.
6. Protect all outdoor power supplies and controllers from weather.
7. Do not place the temperature sensor in direct sunlight or a sealed box.

## Using this drawing in Fritzing

The SVG is an editable visual reference. It can be opened in a web browser,
vector editor, or imported as an image into a Fritzing sketch while placing
real Raspberry Pi, ESP32, and SHT31-D parts on the breadboard.

Use the pin table above as the authoritative connection reference. Before
ordering or wiring, verify the physical pinout of the exact boards you buy,
because vendor breakout boards with the same sensor may label or arrange pins
differently.

## Data flow

```text
Indoor SHT31-D --I2C--> Raspberry Pi --HTTPS--> Web server API
                                ^
                                |
Outdoor SHT31-D --I2C--> ESP32 --Wi-Fi/LAN

Web server API --> database --> daily/monthly/yearly dashboard
```

The ESP32 must be able to reach the Raspberry Pi on the local network. The
Raspberry Pi will periodically collect, validate, queue, and upload readings.
Database credentials remain on the server and are not stored on the ESP32 or
in public client-side code.
