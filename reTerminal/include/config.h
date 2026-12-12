#ifndef E1001_CONFIG_H
#define E1001_CONFIG_H

#include <Arduino.h>
#include <Preferences.h>
#include <string>

// Firmware identity used in boot logs.
#define FW_NAME "reTerminal E1001"
#define FW_VERSION "1.0.0"

// Persisted Wi-Fi and forecast settings stored in the ESP32 NVS area.
#define NVS_STA_SSID "yourSSID"
static String nvsStaSsid = NVS_STA_SSID;
#define NVS_STA_PASSWORD "yourPASSWORD"
static String nvsStaPassword = NVS_STA_PASSWORD;
#define STA_SETUP_TIMEOUT_MS 30000UL
#define NVS_AP_SSID "WeatherStation"
static String nvsApSsid = NVS_AP_SSID;
#define NVS_AP_PASSWORD "admin"
static String nvsApPassword = NVS_AP_PASSWORD;
#define AP_MASTER_KEY "admin"
#define NVS_FORECAST_LATITUDE 53.0758
static float nvsForecastLatitude = NVS_FORECAST_LATITUDE;
#define NVS_FORECAST_LONGITUDE 8.8072
static float nvsForecastLongitude = NVS_FORECAST_LONGITUDE;

// Serial console used for debug output.
//#define LOGGING
#ifdef LOGGING
  #define LOGGER Serial1
  #define LOG(x) LOGGER.printf x
#else
  #define LOG(x)
#endif
#define SERIAL_BAUD 115200
#define PIN_SERIAL_RX 44
#define PIN_SERIAL_TX 43

// I2C bus for RTC and SHT4x sensor.
#define PIN_I2C_SDA 19
#define PIN_I2C_SCL 20
#define I2C_FREQ_HZ 400000U

// Peripheral addresses.
#define PCF8563_ADDR 0x51
#define SHT4X_ADDR 0x44

// Sensor and controller pin mapping.
#define BAT_ADC_PIN 1
#define BAT_ENABLE_PIN 21
#define LED_PIN 10
#define BUZZER_PIN 6
#define BTN_LEFT_PIN 5
#define BTN_MIDDLE_PIN 4
#define BTN_RIGHT_PIN 3

// SD-card SPI bus and card-detect wiring.
// Matches the official Seeed reTerminal E1001 MicroSD example.
#define SD_DET_PIN 15
#define SD_EN_PIN 16
#define SD_SCK_PIN 7
#define SD_MISO_PIN 8
#define SD_MOSI_PIN 9
#define SD_CS_PIN 14

// E-paper display pins used by the UI code.
#define TFT_CS 21
#define TFT_DC 16
#define TFT_RST 17

// Layout constants expected by the dashboard drawing code.
//800 x 480px
#define MARGIN 1
#define GUI_TOP (0)
#define GUI_BOTTOM (480)
#define GUI_FORECAST_INFO (GUI_TOP + 16)
#define GUI_FORECAST_PLOT (GUI_FORECAST_INFO + 72)
#define GUI_HISTORY_PLOT (GUI_FORECAST_PLOT + (GUI_BOTTOM-GUI_FORECAST_PLOT)/2)

// File paths used for on-card storage.
#define INTERNAL_CSV_PATH "/internalHistory.csv"
#define EXTERNAL_CSV_PATH "/externalHistory.csv" //TODO: implement external history logging
#define FORECAST_PATH "/forecast.json"
#define CSV_HEADER_INTERNAL "#timestamp,temperature,humidity\n"
#define CSV_HEADER_EXTERNAL "#timestamp,temperature,humidity,pressure,lux,voltage\n"

// Sleep interval used by the main loop while waiting for the next cycle.
#define RTC_WAKE_SECONDS (30U*60U) // 30 minutes

// Common data structures used across the firmware.
struct sensorInternal_t {
    time_t timeStamp = (time_t)(-1);
    float temperature = 0.0f;
    float humidity = 0.0f;
    float voltage = 0.0f;
};

struct systemState_t {
    bool rtcState = false;
    bool wifiState = false;
    String wifiIp = "";
};

// Load previously saved credentials and forecast location from NVS.
static inline void loadNvsCredentials()
{
    Preferences prefs;
    if (!prefs.begin("cached", true)) {
        return;
    }

    nvsStaSsid = prefs.getString("sta_ssid", NVS_STA_SSID);
    nvsStaPassword = prefs.getString("sta_pass", NVS_STA_PASSWORD);
    nvsApSsid = prefs.getString("ap_ssid", NVS_AP_SSID);
    nvsApPassword = prefs.getString("ap_pass", NVS_AP_PASSWORD);
    nvsForecastLatitude = prefs.getFloat("forecast_lat", NVS_FORECAST_LATITUDE);
    nvsForecastLongitude = prefs.getFloat("forecast_lon", NVS_FORECAST_LONGITUDE);

    prefs.end();
}

//#define USE_COMPILE_TIME
#ifdef USE_COMPILE_TIME
static bool readRtcSeededFlag()
{
    Preferences prefs;
    if (!prefs.begin("rtc_state", true)) {
        return false;
    }
    const bool seeded = prefs.getBool("rtc_seeded", false);
    prefs.end();
    return seeded;
}

static void writeRtcSeededFlag(bool seeded)
{
    Preferences prefs;
    if (!prefs.begin("rtc_state", false)) {
        return;
    }
    prefs.putBool("rtc_seeded", seeded);
    prefs.end();
}
#endif

// Save the station credentials and forecast coordinates after setup.
static inline void saveNvsCredentials(const std::string &ssid, const std::string &pass, float lat, float lon)
{
    Preferences prefs;
    if (!prefs.begin("cached", false)) {
        return;
    }

    if (!ssid.empty()) {
        nvsStaSsid = String(ssid.c_str());
        prefs.putString("sta_ssid", ssid.c_str());
    }

    if (!pass.empty()) {
        nvsStaPassword = String(pass.c_str());
        prefs.putString("sta_pass", pass.c_str());
    }

    if (lat != 0.0f) {
        nvsForecastLatitude = lat;
        prefs.putFloat("forecast_lat", lat);
    }

    if (lon != 0.0f) {
        nvsForecastLongitude = lon;
        prefs.putFloat("forecast_lon", lon);
    }

    prefs.end();
}

#endif  // E1001_CONFIG_H
