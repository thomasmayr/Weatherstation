#include <Arduino.h>
#include <Adafruit_SHT31.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <time.h>

#if __has_include("config.h")
#include "config.h"
#else
#error "Copy src/config.example.h to src/config.h and set your local values."
#endif

namespace {

constexpr const char* QUEUE_FILE = "/measurement-queue.bin";
constexpr size_t MAX_QUEUED_MEASUREMENTS = 120;
// Version marker written into the queue file to reject incompatible data.
constexpr uint32_t QUEUE_FILE_MAGIC = 0x57535431;  // "WST1"
constexpr uint32_t SNTP_TIMEOUT_MS = 20UL * 1000UL;
// Unix time before this value indicates that NTP has not synchronized yet.
constexpr time_t MIN_VALID_EPOCH = 1'700'000'000;

// In-memory representation of one accepted SHT31-D reading.
struct Measurement {
  time_t measuredAt;
  float temperatureC;
  float humidityPercent;
};

// Fixed-size LittleFS record, including format and queue-length metadata.
struct QueueFile {
  uint32_t magic;
  uint32_t count;
  Measurement measurements[MAX_QUEUED_MEASUREMENTS];
};

Adafruit_SHT31 sensor;
Measurement queue[MAX_QUEUED_MEASUREMENTS];
size_t queueSize = 0;
uint32_t lastSampleAt = 0;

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

  // Read the complete fixed-size structure so truncated writes are never accepted.
  QueueFile stored = {};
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
  QueueFile stored = {};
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

// Serialize and send the complete queue; remove it only after an HTTP 2xx.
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

  // Convert every queued record to JSON; stable IDs make retries idempotent.
  for (size_t index = 0; index < queueSize; ++index) {
    JsonObject item = measurements.add<JsonObject>();
    item["id"] = String(DEVICE_ID) + "-" + String(queue[index].measuredAt);
    item["sensor_id"] = SENSOR_ID;
    item["measured_at"] = static_cast<long long>(queue[index].measuredAt);
    item["temperature_c"] = queue[index].temperatureC;
    item["humidity_percent"] = queue[index].humidityPercent;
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

  String payload;
  serializeJson(document, payload);

  // Read the response before releasing the connection, including on upload errors.
  const int statusCode = http.POST(payload);
  const String response = http.getString();
  http.end();

  if (statusCode < 200 || statusCode >= 300) {
    Serial.printf("Upload failed (HTTP %d): %s\n", statusCode, response.c_str());
    return false;
  }

  // A successful upload acknowledges every record, so clear and persist the queue.
  Serial.printf("Uploaded %u queued measurements.\n",
                static_cast<unsigned>(queueSize));
  queueSize = 0;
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

  // Reject NaN, infinity, and values outside the sensor's documented range.
  if (!isfinite(temperatureC) || !isfinite(humidityPercent) ||
      temperatureC < -40.0F || temperatureC > 80.0F ||
      humidityPercent < 0.0F || humidityPercent > 100.0F) {
    Serial.println("SHT31 returned invalid values; sample was skipped.");
    return;
  }

  // Timestamp and persist the accepted reading before attempting network delivery.
  Measurement measurement = {time(nullptr), temperatureC, humidityPercent};
  enqueue(measurement);

  Serial.printf("Queued sample: %.2f C, %.2f %% (%u waiting)\n", temperatureC,
                humidityPercent, static_cast<unsigned>(queueSize));
  uploadQueue();
}

}  // namespace

// Initialize storage, I2C, Wi-Fi, time, and the first measurement on boot.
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

