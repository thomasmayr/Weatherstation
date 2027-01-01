# ESP32 outdoor sensor program

This PlatformIO project is an initial Arduino/C++ implementation for an ESP32
connected to an outdoor SHT31-D temperature and humidity sensor and an SDS011
particulate matter sensor.

It:

- reads the SHT31-D once per minute
- reads SDS011 PM2.5 and PM10 once per minute
- synchronizes time with NTP
- checks sensor values for plausible ranges
- queues measurements in ESP32 flash using LittleFS
- sends queued values as JSON to the Raspberry Pi
- retries when Wi-Fi or the receiver is temporarily unavailable
- retains the correct queue, up to 120 samples, after a restart

## Hardware

| ESP32 DevKit | SHT31-D breakout |
| --- | --- |
| 3V3 | VCC or VIN |
| GND | GND |
| GPIO21 | SDA |
| GPIO22 | SCL |

Disconnect USB power before changing the wiring. Use 3.3 V logic and keep
these I2C wires short. Verify the pin labels and I2C address of the exact
SHT31-D breakout board before connecting it. Do not connect sensor wires to
the ESP32's SD/flash pins.

| SDS011 | ESP32 DevKit |
| --- | --- |
| 5V / VCC | Regulated 5 V supply |
| GND | GND (shared with ESP32) |
| TX | GPIO16 (UART RX) |
| RX | GPIO17 (UART TX) |

Use a supply capable of powering both devices. Do not power the SDS011 from the
ESP32's 3.3 V pin. Check the connector and UART voltage levels for your sensor:
ESP32 GPIOs are not 5 V tolerant, so use appropriate level shifting if needed.
Verify that GPIO16 and GPIO17 are free on your particular ESP32 board. The
firmware's UART pins are defined near the top of `src/main.cpp`.

The firmware configures the SDS011 for continuous operation at 9600 baud.
The sensor runs continuously, including between measurements; this consumes
power and wears the fan and laser. It needs 30 seconds to warm up after boot,
so the initial sample may contain only SHT31 data. Each sensor can report
independently when the other is unavailable.

## Software setup

1. Install Visual Studio Code and the PlatformIO extension.
2. Open the `esp32` directory as a PlatformIO project.
3. Copy `src/config.example.h` to `src/config.h`.
4. Enter the Wi-Fi name, Wi-Fi password, Raspberry Pi address, and receiver
   token in the private `src/config.h`.
5. Connect the ESP32 over USB.
6. Select **PlatformIO: Build**.
7. Select **PlatformIO: Upload**.
8. Open the serial monitor at `115200` baud.

`src/config.h` is ignored by Git. Do not commit Wi-Fi passwords or API tokens.

## Compiling `main.cpp`

Do not compile `main.cpp` directly with `g++`. The file depends on the ESP32
Arduino framework and the libraries declared in `platformio.ini`. PlatformIO
selects the ESP32 cross-compiler, framework, linker, and board settings and
then builds the complete firmware.

### With VS Code and PlatformIO

1. Install the **PlatformIO IDE** extension in VS Code.
2. Open the `esp32` directory itself as the project folder, not only the
   repository root.
3. Wait until PlatformIO has installed the ESP32 platform and libraries from
   `platformio.ini`.
4. Copy `src/config.example.h` to `src/config.h` and configure it.
5. Open the PlatformIO sidebar and select **Build** for the `esp32dev`
   environment.

The output should end with:

```text
========================= [SUCCESS] =========================
```

The compiled firmware is created at:

```text
.pio/build/esp32dev/firmware.bin
```

Build the project after every code or configuration change before uploading.

The SDS011 frame parser can also be tested from the repository root with a
C++ compiler:

```bash
c++ -std=c++11 -Wall -Wextra -Werror esp32/test/test_sds011.cpp -o /tmp/weatherstation-sds011-test
/tmp/weatherstation-sds011-test
```

### From the command line

Install PlatformIO Core or the VS Code PlatformIO extension. On macOS, if the
extension has installed PlatformIO but `pio` is not on your path, run:

```bash
export PATH="$HOME/.platformio/penv/bin:$PATH"
```

From the repository root, create the private configuration **only if it does
not already exist**:

```bash
cp esp32/src/config.example.h esp32/src/config.h
```

Edit `esp32/src/config.h` and set your Wi-Fi name and password. Set the
receiver URL and token when the Raspberry Pi receiver is available; until then,
the example receiver settings can remain in place. Never commit or share the
private configuration or the compiled firmware, which contains those values.

Compile the firmware:

```bash
pio run -d esp32
```

If `pio` is not available but Python PlatformIO Core is installed as a Python
module, use the following instead. Replace `pio` with `python3 -m platformio`
in the later commands as well:

```bash
python3 -m platformio run -d esp32
```

To erase only the local project build output and perform a clean build:

```bash
pio run -d esp32 --target clean
pio run -d esp32
```

The first build can take several minutes because PlatformIO downloads the
ESP32 compiler, Arduino framework, SHT31 library, and ArduinoJson. Later
incremental builds are much faster.

### Uploading and monitoring the compiled firmware

1. Connect the ESP32 using a USB **data** cable. Find its serial port:

   ```bash
   pio device list
   ```

   On macOS, it may appear as a CP2102 USB-to-UART adapter at a port such as
   `/dev/cu.usbserial-0001`. The exact name varies; use the port for your
   board, not the Bluetooth or debug-console port.

2. Upload the firmware, replacing the example port with your own:

   ```bash
   pio run -d esp32 --target upload --upload-port /dev/cu.usbserial-0001
   ```

   PlatformIO builds as needed, writes and verifies the firmware, and resets the
   board. The program then starts automatically; no separate run command is
   needed.

3. Open the serial monitor using the same port:

   ```bash
   pio device monitor -d esp32 --port /dev/cu.usbserial-0001 --baud 115200
   ```

   If startup messages are missing, press the ESP32's reset/EN button. Press
   **Ctrl+C** to exit the monitor; close it before uploading again.

A successful startup and reading look like this (values will differ):

```text
Wi-Fi connected: <IP address>
Clock synchronized: <Unix timestamp>
Starting with 0 queued measurements.
SHT31: 23.32 C, 45.32 %
SDS011: PM2.5 12.3, PM10 45.6 ug/m3
Queued sample (1 waiting)
```

Without a running Raspberry Pi receiver, `Upload failed (HTTP -1)` can be
expected. Readings are queued in flash for retry; the queue holds 120 samples
and discards the oldest when full. Other network or receiver problems can also
cause an upload failure.

### Build errors

- `Copy src/config.example.h to src/config.h...`: create the private
  `src/config.h` from the template.
- Missing `Adafruit_SHT31` or `ArduinoJson`: run the build again and allow
  PlatformIO to install the dependencies.
- The wrong board was selected: confirm `board = esp32dev` in `platformio.ini`
  matches the actual ESP32 board.
- A serial upload error: check the cable and port, close other serial monitor
  programs, and use the board's Boot button if its automatic upload mode fails.
- `SHT31 was not found`: disconnect power and check the sensor's wiring,
  solder joints, and configured I2C address.
- Repeated `flash read err`: disconnect power and check for incorrect wiring,
  especially connections to the ESP32's SD/flash pins. Test the board with only
  USB connected to help isolate the problem.

## Example request

The ESP32 sends requests containing up to 20 queued sampling intervals:

```json
{
  "device_id": "weather-outdoor-01",
  "measurements": [
    {
      "id": "weather-outdoor-01-1787702460",
      "sensor_id": "outdoor-sht31",
      "measured_at": 1787702460,
      "temperature_c": 12.34,
      "humidity_percent": 67.89
    },
    {
      "id": "weather-outdoor-01-1787702460-sds011",
      "sensor_id": "weather-outdoor-01-sds011",
      "measured_at": 1787702460,
      "pm2_5_ug_m3": 12.3,
      "pm10_ug_m3": 45.6
    }
  ]
}
```

The SDS011 sensor ID is the configured device ID followed by `-sds011`. Each
sensor is sent as a separate measurement, and either may be absent from an
interval if its reading failed.

The Raspberry Pi receiver endpoint must accept both measurement shapes in
`POST` requests with the
`Content-Type: application/json` and
`Authorization: Bearer <token>` headers. It must return HTTP `2xx` only after
accepting the payload. The measurement `id` lets the receiver safely ignore a
retry of the same value.

## Current limitations

The Raspberry Pi receiving service does not exist yet. Configure and build
this project first, but the uploads will continue to be queued until that
service is implemented.

The proposed local connection uses HTTP because it remains inside the home
network. The Raspberry Pi will use HTTPS when forwarding hourly data to the
web server. A production Pi receiver should still use a long random token, an
isolated port, and firewall rules allowing only trusted local devices.

## How the program works

The firmware has two Arduino entry points:

- `setup()` runs once when the ESP32 starts or restarts.
- `loop()` then runs continuously for the lifetime of the device.

The complete flow is:

```text
startup
  ├─ initialize serial output
  ├─ open LittleFS and restore queued measurements
  ├─ start I2C and initialize the SHT31-D
  ├─ start UART and configure the SDS011 for continuous reporting
  ├─ connect to Wi-Fi
  ├─ synchronize the clock with NTP
  └─ take and upload an initial sample

loop
  ├─ reconnect Wi-Fi and clock if required
  ├─ wait until the next sampling interval
  ├─ read both sensors independently and queue valid readings
  ├─ create a JSON request from up to 20 queued intervals
  ├─ send the request to the Raspberry Pi
  └─ remove the sent intervals only after HTTP 2xx
```

### Configuration

`main.cpp` includes the private `src/config.h`. If that file is missing,
compilation stops with a clear error. The template `config.example.h` contains:

- `WIFI_SSID` and `WIFI_PASSWORD`: local Wi-Fi access
- `RECEIVER_URL`: Raspberry Pi endpoint receiving the measurements
- `RECEIVER_TOKEN`: secret bearer token checked by that endpoint
- `DEVICE_ID`: unique identity of this ESP32
- `SENSOR_ID`: identity of the connected SHT31-D
- `SAMPLE_INTERVAL_MS`: delay between samples, initially one minute
- `WIFI_CONNECT_TIMEOUT_MS`: maximum duration of one connection attempt
- `HTTP_TIMEOUT_MS`: maximum duration of one receiver request
- `I2C_SDA_PIN` and `I2C_SCL_PIN`: ESP32 I2C pins
- `SHT31_I2C_ADDRESS`: normally `0x44`, sometimes `0x45`

These values are compiled into the firmware. Updating them requires building
and uploading the firmware again.

### Startup with `setup()`

1. Serial output starts at 115200 baud for diagnostics.
2. LittleFS, the ESP32 flash filesystem, is initialized. If it cannot be
   initialized, the program formats it because `LittleFS.begin(true)` uses
   formatting as a recovery fallback.
3. `readQueue()` restores measurements saved before a reboot.
4. I2C starts on GPIO21/GPIO22.
5. `sensor.begin(...)` initializes the Adafruit SHT31-D driver.
6. UART starts on GPIO16/GPIO17, and the SDS011 is configured for continuous
   active reporting.
7. `connectWifi()` connects the ESP32 as a Wi-Fi client.
8. `configureClock()` requests UTC time from NTP.
9. `lastSampleAt` is initialized and `sampleSensor()` takes the first reading.

If the SHT31-D is missing, the firmware currently continues running and future
reads report invalid values. This is useful for diagnosing wiring, but a failed
sensor still must be visible in the serial log.

### Continuous operation with `loop()`

The loop first checks the Wi-Fi connection. If Wi-Fi is unavailable,
`connectWifi()` waits for at most `WIFI_CONNECT_TIMEOUT_MS`. Once Wi-Fi returns,
the clock is synchronized again if necessary.

The expression:

```cpp
now - lastSampleAt >= SAMPLE_INTERVAL_MS
```

compares elapsed milliseconds. Subtracting the old timestamp first is safe when
the `millis()` counter wraps after approximately 49 days.

When the interval has elapsed, `sampleSensor()` is called. Otherwise, an
existing queue is retried approximately every five seconds. `delay(100)` at the
end of the loop keeps the ESP32 from repeatedly executing without a pause.

### Reading a measurement

`sampleSensor()` first requires a valid clock. It considers the clock usable
only when the Unix timestamp is newer than 2023. A sample without a trustworthy
timestamp is skipped rather than stored with an incorrect time.

It then asks the SHT31-D for temperature and humidity up to three times. A
reading is accepted only when:

- both values are finite numbers
- temperature is between -40 °C and 80 °C
- humidity is between 0% and 100%

The SDS011 is read after its 30-second warm-up. Buffered UART data is discarded
before waiting up to three seconds for a fresh frame. The firmware checks its
header, command, checksum, trailer, and measurement range; invalid or missing
frames are reported in the serial log. Zero is a valid particulate reading.

Valid readings from either sensor and a Unix timestamp are placed in one
`Measurement` structure. An invalid reading from one sensor does not prevent
the other from being queued. The timestamp is the sampling time, not the later
upload time.

### Local measurement queue

`enqueue()` puts every accepted measurement into RAM. If 120 entries are
already present, the oldest entry is removed before adding the newest one.

`saveQueue()` then writes the following binary structure into
`/measurement-queue.bin`:

```text
format marker | number of entries | fixed measurement array
```

The marker identifies the file version. During startup, `readQueue()` checks:

- that the file has exactly the expected size
- that the format marker matches
- that the stored count is not greater than 120

This persistence is how measurements survive an ESP32 reboot or power failure.
Flash writes are suitable for this small queue, but frequently powering the
device off is still less reliable than providing stable power.
The previous SHT31-only queue format is restored and converted in memory.
Its existing measurement IDs remain unchanged; the next queue save writes the
new format. Do not downgrade the firmware with unsent new-format readings:
the older firmware cannot read them.

### Building and sending JSON

`uploadQueue()` converts up to 20 queued intervals to an ArduinoJson document
and sends them in one HTTP `POST` request. Remaining intervals stay queued for
subsequent requests. Bounding the batch limits memory use when both sensors
have readings.

The request contains:

```text
Authorization: Bearer <RECEIVER_TOKEN>
Content-Type: application/json
```

Each SHT31 item has a deterministic ID built from the device ID and timestamp:

```text
weather-outdoor-01-1787702460
```

The SDS011 item for the same interval uses the same ID with `-sds011` appended.
This ID allows the Raspberry Pi receiver to safely detect duplicates. A retry
must not create the same measurement twice.

### Success and retry behavior

The queue is kept when:

- Wi-Fi cannot connect
- the HTTP client cannot be initialized
- the request times out
- the receiver returns an HTTP error

Only an HTTP status from 200 through 299 counts as successful. After success,
the acknowledged intervals are removed and the remaining queue is written to
flash. If the server accepted the data but the response was lost, the next
attempt can resend it; this is why duplicate IDs are required.

The queue is bounded at 120 minute-by-minute measurements, so it covers about
two hours. An outage longer than that loses the oldest values.

### Security boundary

The ESP32 sends data to the Raspberry Pi over the home network. The bearer
token prevents an accidental request from another local device, but HTTP does
not encrypt the token or measurements. Do not expose the receiver to the
internet. Keep the Raspberry Pi receiver on a separate local port protected by
firewall rules.

The Raspberry Pi, not the ESP32, performs the authenticated HTTPS upload to the
public web server. Its database credentials are never compiled into the ESP32.

Wind, rain, light, or UV sensors need their own polling or pulse-counting code.

## Expected serial output

```text
SHT31 was not found...
```

The serial message refers to the SHT31-D driver. This means the board wiring,
voltage, I2C pins, or address must be
checked. `No valid SDS011 reading` indicates that the particulate sensor did
not return a valid fresh frame; check its supply, UART voltage levels, and
crossed RX/TX wiring. A working start should show a connected Wi-Fi address,
synchronized clock, and queued samples. The SDS011 reading may first appear
at the next interval after its warm-up. Uploads succeed once a compatible
receiver is running.
