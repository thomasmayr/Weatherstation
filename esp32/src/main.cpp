#include <Arduino.h>
#include <Adafruit_SHT31.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <time.h>

#include "sds011.h"

#if __has_include("config.h")
#include "config.h"
#else
#error "Copy src/config.example.h to src/config.h and set your local values."
#endif

namespace {

constexpr const char* QUEUE_FILE = "/measurement-queue.bin";
constexpr size_t MAX_QUEUED_MEASUREMENTS = 120;
constexpr size_t MAX_UPLOAD_INTERVALS = 20;
// Version marker written into the queue file to reject incompatible data.
constexpr uint32_t LEGACY_QUEUE_FILE_MAGIC = 0x57535431;  // "WST1"
constexpr uint32_t QUEUE_FILE_MAGIC = 0x57535432;  // "WST2"
constexpr uint32_t SNTP_TIMEOUT_MS = 20UL * 1000UL;
// UART pins are named from the ESP32's perspective: RX connects to SDS011 TX,
// and TX connects to SDS011 RX. Serial diagnostics use a separate UART.
constexpr int SDS011_RX_PIN = 16;
constexpr int SDS011_TX_PIN = 17;
constexpr uint32_t SDS011_WARMUP_MS = 30UL * 1000UL;
constexpr uint32_t SDS011_READ_TIMEOUT_MS = 3UL * 1000UL;
// Each flag marks valid readings from that sensor, independently of the other.
constexpr uint8_t HAS_SHT31 = 1;
constexpr uint8_t HAS_SDS011 = 2;
// Unix time before this value indicates that NTP has not synchronized yet.
constexpr time_t MIN_VALID_EPOCH = 1'700'000'000;

// One sampling interval can contain readings from either or both sensors.
// PM values are concentrations in micrograms per cubic metre (ug/m3);
// sensorFlags determines which fields contain accepted readings.
struct Measurement {
  time_t measuredAt;
  float temperatureC;
  float humidityPercent;
  float pm25;
  float pm10;
  uint8_t sensorFlags;
};

// Original SHT31-only layout, retained to restore queues written by older firmware.
struct LegacyMeasurement {
  time_t measuredAt;
  float temperatureC;
  float humidityPercent;
};

struct QueueFile {
  uint32_t magic;
  uint32_t count;
  Measurement measurements[MAX_QUEUED_MEASUREMENTS];
};

struct LegacyQueueFile {
  uint32_t magic;
  uint32_t count;
  LegacyMeasurement measurements[MAX_QUEUED_MEASUREMENTS];
};

Adafruit_SHT31 sensor;
HardwareSerial dustSerial(2);
Measurement queue[MAX_QUEUED_MEASUREMENTS];
size_t queueSize = 0;
uint32_t lastSampleAt = 0;
uint32_t dustStartedAt = 0;
bool dustWarmedUp = false;

// Send an SDS011 set command to all device IDs. This is used to restore active,
// continuous reporting even if another program saved different sensor settings.
void sendDustCommand(uint8_t command, uint8_t value) {
  // Command frame: AA B4, 15 data bytes, checksum, AB. Data starts with the
  // command, set-mode byte 01, and value; the remaining bytes default to zero.
  uint8_t frame[19] = {0xAA, 0xB4, command, 0x01, value};
  // FF FF addresses all sensors; checksum is the low byte of data bytes 2..16.
  frame[15] = 0xFF;
  frame[16] = 0xFF;
  for (size_t i = 2; i <= 16; ++i) {
    frame[17] += frame[i];
  }
  frame[18] = 0xAB;
  dustSerial.write(frame, sizeof(frame));
}

// Wait for one fresh, valid PM2.5/PM10 frame. On false, callers must ignore
// the output values; on true, both are in ug/m3.
bool readDustSensor(float& pm25, float& pm10) {
  // Skip early readings while the fan and sensor warm up. Once warm, retain
  // this state so a later millis() wrap does not restart the warm-up.
  if (!dustWarmedUp) {
    if (static_cast<uint32_t>(millis() - dustStartedAt) < SDS011_WARMUP_MS) {
      Serial.println("SDS011 is warming up; particulate sample was skipped.");
      return false;
    }
    dustWarmedUp = true;
  }

  const uint32_t startedAt = millis();
  // Discard buffered data so a disconnected sensor cannot yield stale samples.
  // Draining and reading share one timeout, including if bytes keep arriving.
  while (dustSerial.available() &&
         static_cast<uint32_t>(millis() - startedAt) < SDS011_READ_TIMEOUT_MS) {
    dustSerial.read();
  }

  // The reader validates frame boundaries and checksum before decoding values.
  SDS011FrameReader reader;
  while (static_cast<uint32_t>(millis() - startedAt) < SDS011_READ_TIMEOUT_MS) {
    while (dustSerial.available() &&
           static_cast<uint32_t>(millis() - startedAt) < SDS011_READ_TIMEOUT_MS) {
      if (reader.feed(static_cast<uint8_t>(dustSerial.read()), pm25, pm10)) {
        // A zero concentration is valid; reject values above the sensor range.
        if (pm25 <= 999.9F && pm10 <= 999.9F) {
          return true;
        }
        Serial.println("SDS011 returned values outside its measurement range.");
      }
    }
    delay(10);
  }
  Serial.println("No valid SDS011 reading; check power, UART wiring, and sensor.");
  return false;
}

// Samples need absolute timestamps so the receiver can preserve their order.
bool hasUsableClock() {
  // Epoch values before the configured threshold are the ESP32's unsynchronized clock.
  time_t now = time(nullptr);
  return now >= MIN_VALID_EPOCH;
}

// Connect once, then leave the existing connection untouched on later calls.
bool connectWifi() {
  // Avoid restarting an already established Wi-Fi session.
  if (WiFi.status() == WL_CONNECTED) {
    return true;
  }

  // Put the radio in station mode and start the configured connection attempt.
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Poll until the access point accepts the connection or the configured timeout expires.
  const uint32_t startedAt = millis();
  while (WiFi.status() != WL_CONNECTED &&
         millis() - startedAt < WIFI_CONNECT_TIMEOUT_MS) {
    delay(250);
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("Wi-Fi connection failed (status %d)\n", WiFi.status());
    return false;
  }

  Serial.print("Wi-Fi connected: ");
  Serial.println(WiFi.localIP());
  return true;
}

// Configure UTC for the stored Unix timestamps and wait for a valid NTP result.
void configureClock() {
  // Use multiple NTP servers and keep timestamps in UTC regardless of the device locale.
  configTzTime("UTC0", "pool.ntp.org", "time.nist.gov", "time.google.com");

  // NTP runs asynchronously, so wait for the first plausible Unix timestamp.
  const uint32_t startedAt = millis();
  while (!hasUsableClock() && millis() - startedAt < SNTP_TIMEOUT_MS) {
    delay(250);
  }

  if (!hasUsableClock()) {
    Serial.println("Clock was not synchronized; measurements will wait.");
    return;
  }

  Serial.printf("Clock synchronized: %lld\n",
                static_cast<long long>(time(nullptr)));
}

// Restore a previously saved queue, rejecting incomplete or incompatible files.
bool readQueue() {
  // A missing file is a valid first boot with an empty queue.
  if (!LittleFS.exists(QUEUE_FILE)) {
    queueSize = 0;
    return true;
  }

  File file = LittleFS.open(QUEUE_FILE, "r");
  if (!file) {
    Serial.println("Could not open the measurement queue.");
    return false;
  }

  // Migrate old records in memory without inventing PM readings. They are
  // written in the new format on the next queue save.
  if (file.size() == sizeof(LegacyQueueFile)) {
    static LegacyQueueFile legacy;
    const size_t bytesRead =
        file.read(reinterpret_cast<uint8_t*>(&legacy), sizeof(legacy));
    file.close();
    if (bytesRead != sizeof(legacy) || legacy.magic != LEGACY_QUEUE_FILE_MAGIC ||
        legacy.count > MAX_QUEUED_MEASUREMENTS) {
      Serial.println("Legacy measurement queue is invalid and was ignored.");
      queueSize = 0;
      return false;
    }
    queueSize = legacy.count;
    for (size_t i = 0; i < queueSize; ++i) {
      queue[i] = {legacy.measurements[i].measuredAt,
                  legacy.measurements[i].temperatureC,
                  legacy.measurements[i].humidityPercent, 0, 0, HAS_SHT31};
    }
    Serial.printf("Restored %u measurements from the previous queue format.\n",
                  static_cast<unsigned>(queueSize));
    return true;
  }

  // Read the complete fixed-size structure so truncated writes are never accepted.
  static QueueFile stored;
  if (file.size() != sizeof(stored) ||
      file.read(reinterpret_cast<uint8_t*>(&stored), sizeof(stored)) !=
          sizeof(stored)) {
    file.close();
    Serial.println("Measurement queue has an invalid size and was ignored.");
    queueSize = 0;
    return false;
  }
  file.close();

  // Validate the version marker and range-check the stored number of records.
  if (stored.magic != QUEUE_FILE_MAGIC ||
      stored.count > MAX_QUEUED_MEASUREMENTS) {
    Serial.println("Measurement queue format is invalid and was ignored.");
    queueSize = 0;
    return false;
  }

  // Restore only the populated part of the measurement array.
  queueSize = stored.count;
  memcpy(queue, stored.measurements, queueSize * sizeof(Measurement));
  return true;
}

// Persist the queue so accepted samples survive restarts and power failures.
bool saveQueue() {
  // Rewriting the entire fixed-size structure keeps file length independent of queue size.
  File file = LittleFS.open(QUEUE_FILE, "w");
  if (!file) {
    Serial.println("Could not save the measurement queue.");
    return false;
  }

  // Initialize unused bytes deterministically, then copy only active records.
  static QueueFile stored;
  memset(&stored, 0, sizeof(stored));
  stored.magic = QUEUE_FILE_MAGIC;
  stored.count = queueSize;
  memcpy(stored.measurements, queue, queueSize * sizeof(Measurement));

  const size_t written =
      file.write(reinterpret_cast<const uint8_t*>(&stored), sizeof(stored));
  file.close();

  if (written != sizeof(stored)) {
    Serial.println("The measurement queue was only partially written.");
    return false;
  }
  return true;
}

// Add a sample, discarding the oldest minute when the bounded queue is full.
void enqueue(const Measurement& measurement) {
  // Shift the bounded array left so the newest sample is always appended.
  if (queueSize == MAX_QUEUED_MEASUREMENTS) {
    memmove(queue, queue + 1,
            (MAX_QUEUED_MEASUREMENTS - 1) * sizeof(Measurement));
    --queueSize;
    Serial.println("Queue limit reached; oldest measurement was removed.");
  }

  // Store the in-memory sample first and then make it survive a restart.
  queue[queueSize++] = measurement;
  saveQueue();
}

// Send a bounded batch; remove its intervals only after an HTTP 2xx.
bool uploadQueue() {
  // An empty queue needs neither network access nor an HTTP request.
  if (queueSize == 0) {
    return true;
  }
  if (!connectWifi()) {
    return false;
  }

  JsonDocument document;
  document["device_id"] = DEVICE_ID;
  JsonArray measurements = document["measurements"].to<JsonArray>();
  // Bound memory use even when every interval contains two sensor records.
  const size_t batchSize =
      queueSize < MAX_UPLOAD_INTERVALS ? queueSize : MAX_UPLOAD_INTERVALS;

  // Emit each valid sensor separately. Preserve the old SHT31 ID for queued
  // records and append a suffix for SDS011, so retries remain distinguishable.
  for (size_t index = 0; index < batchSize; ++index) {
    const Measurement& reading = queue[index];
    const String id = String(DEVICE_ID) + "-" + String(reading.measuredAt);
    if (reading.sensorFlags & HAS_SHT31) {
      JsonObject item = measurements.add<JsonObject>();
      item["id"] = id;
      item["sensor_id"] = SENSOR_ID;
      item["measured_at"] = static_cast<long long>(reading.measuredAt);
      item["temperature_c"] = reading.temperatureC;
      item["humidity_percent"] = reading.humidityPercent;
    }
    if (reading.sensorFlags & HAS_SDS011) {
      JsonObject item = measurements.add<JsonObject>();
      item["id"] = id + "-sds011";
      item["sensor_id"] = String(DEVICE_ID) + "-sds011";
      item["measured_at"] = static_cast<long long>(reading.measuredAt);
      item["pm2_5_ug_m3"] = reading.pm25;
      item["pm10_ug_m3"] = reading.pm10;
    }
  }

  if (document.overflowed()) {
    Serial.println("Could not allocate the measurement upload document.");
    return false;
  }

  String payload;
  const size_t payloadSize = measureJson(document);
  if (!payload.reserve(payloadSize + 1) ||
      serializeJson(document, payload) != payloadSize) {
    Serial.println("Could not serialize the measurement upload.");
    return false;
  }

  // Prepare a JSON POST with the receiver's authentication token.
  HTTPClient http;
  if (!http.begin(RECEIVER_URL)) {
    Serial.println("Could not initialize HTTP request.");
    return false;
  }

  http.setTimeout(HTTP_TIMEOUT_MS);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + RECEIVER_TOKEN);

  // Read the response before releasing the connection, including on upload errors.
  const int statusCode = http.POST(payload);
  const String response = http.getString();
  http.end();

  if (statusCode < 200 || statusCode >= 300) {
    Serial.printf("Upload failed (HTTP %d): %s\n", statusCode, response.c_str());
    return false;
  }

  // A successful upload acknowledges this batch, leaving later intervals queued.
  Serial.printf("Uploaded %u queued sampling intervals.\n",
                static_cast<unsigned>(batchSize));
  queueSize -= batchSize;
  memmove(queue, queue + batchSize, queueSize * sizeof(Measurement));
  saveQueue();
  return true;
}

// Read, validate, persist, and immediately attempt to upload one sensor sample.
void sampleSensor() {
  // Absolute timestamps are required, so do not collect samples with an unsynchronized clock.
  if (!hasUsableClock()) {
    Serial.println("Skipping sample because the clock is not synchronized.");
    return;
  }

  float temperatureC = NAN;
  float humidityPercent = NAN;

  // Retry transient I2C or conversion failures up to three times.
  for (int attempt = 0; attempt < 3; ++attempt) {
    temperatureC = sensor.readTemperature();
    humidityPercent = sensor.readHumidity();
    if (isfinite(temperatureC) && isfinite(humidityPercent)) {
      break;
    }
    delay(100);
  }

  Measurement measurement = {};
  if (isfinite(temperatureC) && isfinite(humidityPercent) &&
      temperatureC >= -40.0F && temperatureC <= 80.0F &&
      humidityPercent >= 0.0F && humidityPercent <= 100.0F) {
    measurement.temperatureC = temperatureC;
    measurement.humidityPercent = humidityPercent;
    measurement.sensorFlags |= HAS_SHT31;
    Serial.printf("SHT31: %.2f C, %.2f %%\n", temperatureC, humidityPercent);
  } else {
    Serial.println("SHT31 returned invalid values; SHT31 sample was skipped.");
  }

  // A failure in either sensor does not discard the other's valid reading.
  if (readDustSensor(measurement.pm25, measurement.pm10)) {
    measurement.sensorFlags |= HAS_SDS011;
    Serial.printf("SDS011: PM2.5 %.1f, PM10 %.1f ug/m3\n",
                  measurement.pm25, measurement.pm10);
  }
  if (measurement.sensorFlags == 0) {
    return;
  }

  measurement.measuredAt = time(nullptr);
  enqueue(measurement);

  Serial.printf("Queued sample (%u waiting)\n", static_cast<unsigned>(queueSize));
  uploadQueue();
}

}  // namespace

// Initialize storage, I2C, UART, Wi-Fi, time, and the first measurement on boot.
void setup() {
  // Start serial diagnostics before initializing the rest of the hardware.
  Serial.begin(115200);
  delay(100);

  // Mount LittleFS and restore any records left by an earlier run.
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS could not be initialized.");
  } else {
    readQueue();
  }

  // Initialize the configured I2C bus and verify that the SHT31 is present.
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  if (!sensor.begin(SHT31_I2C_ADDRESS)) {
    Serial.println("SHT31 was not found. Check power, wiring, and I2C address.");
  }

  // Start the SDS011 on UART2 at 9600 baud, 8 data bits, no parity, 1 stop bit.
  dustSerial.begin(9600, SERIAL_8N1, SDS011_RX_PIN, SDS011_TX_PIN);
  sendDustCommand(0x02, 0x00);  // Active reporting.
  sendDustCommand(0x08, 0x00);  // Continuous operation.
  sendDustCommand(0x06, 0x01);  // Wake the sensor.
  dustStartedAt = millis();

  // NTP synchronization is only possible after Wi-Fi has connected.
  if (connectWifi()) {
    configureClock();
  }

  // Start the interval timer before taking the initial sample.
  Serial.printf("Starting with %u queued measurements.\n",
                static_cast<unsigned>(queueSize));
  lastSampleAt = millis();
  sampleSensor();
}

// Maintain connectivity and perform one sample at each configured interval.
void loop() {
  // Recover Wi-Fi when disconnected, then synchronize time if it is still invalid.
  if (WiFi.status() != WL_CONNECTED) {
    if (connectWifi() && !hasUsableClock()) {
      configureClock();
    }
  }

  // Keep sampling on a fixed millisecond schedule, including across millis() wraparound.
  const uint32_t now = millis();
  // Unsigned subtraction remains valid across the approximately 49-day wrap.
  if (static_cast<uint32_t>(now - lastSampleAt) >= SAMPLE_INTERVAL_MS) {
    lastSampleAt = now;
    sampleSensor();
  } else if (hasUsableClock()) {
    // Between samples, retry outstanding uploads every five seconds.
    uploadQueue();
    delay(5000);
  }

  delay(100);
}

