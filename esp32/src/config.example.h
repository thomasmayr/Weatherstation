#pragma once

// Copy this file to config.h and replace the placeholders locally.
// config.h is ignored by Git and must not contain credentials that are shared.

static constexpr const char* WIFI_SSID = "YOUR_WIFI_NAME";
static constexpr const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Temporary address of the Raspberry Pi receiver. Reserve a stable address in
// the router or replace the literal later with a DNS name.
static constexpr const char* RECEIVER_URL =
    "http://192.168.1.50:8080/api/weather/measurements";
static constexpr const char* RECEIVER_TOKEN = "REPLACE_WITH_LONG_RANDOM_TOKEN";

static constexpr const char* DEVICE_ID = "weather-outdoor-01";
static constexpr const char* SENSOR_ID = "outdoor-sht31";
static constexpr uint32_t SAMPLE_INTERVAL_MS = 60UL * 1000UL;
static constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20UL * 1000UL;
static constexpr uint32_t HTTP_TIMEOUT_MS = 10UL * 1000UL;

// Typical ESP32 DevKit defaults. Change these only when the selected board
// requires different pins.
static constexpr int I2C_SDA_PIN = 21;
static constexpr int I2C_SCL_PIN = 22;
static constexpr uint8_t SHT31_I2C_ADDRESS = 0x44;

