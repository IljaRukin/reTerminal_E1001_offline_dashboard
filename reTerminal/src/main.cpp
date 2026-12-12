#define LOG_E_ENABLED  // Enable error-level logging
#include <Arduino.h>
#include <algorithm>
#include <stdio.h>
#include <vector>

#include <Wire.h>
#include <SPI.h>
#include <WiFi.h>
#include <driver/rtc_io.h>
#include <soc/rtc_periph.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/soc.h>

#include "config.h"
#include "wake_and_sleep.h"
#include "dataSeries.h"
#include "rtc.h"
#include "led.h"
#include "battery_monitor.h"
#include "buzzer.h"
#include "sht4x.h"
#include "sd_manager.h"
#include "wifi_manager.h"
#include "dashboard_ui.h"

RtcPcf8563 g_rtc;
Sht4xSensor g_sht;
BatteryMonitor g_bat;
WifiManager g_wifi;
SdManager g_sd;
DashboardUi g_ui;
Buzzer g_buz;
LED led;

wakeupState_t wakeupState = wakeupState_t::Undefined;
bool voltageOK = false;
time_t readingEpoch = (time_t)(-1);

void setup()
{
    // LED on
    led.init();
    led.ledOn();

    // init serial
    #if defined(LOGGING)
    LOGGER.begin(SERIAL_BAUD, SERIAL_8N1, PIN_SERIAL_RX, PIN_SERIAL_TX);
    while (!LOGGER) {
        delay(5); // Wait for serial port to connect
    }
    #endif

    // log firmware & debug
    //esp_log_level_set("*", ESP_LOG_ERROR);  // Enable error-level logging
    LOG(("\n ---------- [BOOT] %s v%s ---------- \n", FW_NAME, FW_VERSION));
    LOG(("[BOOT] %s v%s\n", FW_NAME, FW_VERSION));
    esp_reset_reason_t reset_reason = esp_reset_reason();
    esp_sleep_wakeup_cause_t wakeup_cause = esp_sleep_get_wakeup_cause();
    wakeupState = getWakeupState(wakeup_cause);
    LOG(("[BOOT] reset reason: %s\n", resetReasonString(reset_reason)));
    LOG(("[BOOT] wakeup reason: %s\n", wakeupReasonString(wakeup_cause)));
    LOG(("[BOOT] wakeup state: %s\n", wakeupStateString(wakeupState)));

    // init I2C for SHT4x + RTC PCF8563.
    if (Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL)) {
        LOG(("[I2C] Bus started: SDA=GPIO%d  SCL=GPIO%d\n", PIN_I2C_SDA, PIN_I2C_SCL));
    } else {
        LOG(("[I2C] ERROR: Bus start failed: SDA=GPIO%d  SCL=GPIO%d\n", PIN_I2C_SDA, PIN_I2C_SCL));
    }
    if (Wire.setClock(I2C_FREQ_HZ)) {
        LOG(("[I2C] Bus clock set to %u Hz\n", I2C_FREQ_HZ));
    } else {
        LOG(("[I2C] ERROR: Bus clock set failed: %u Hz\n", I2C_FREQ_HZ));
    }
    
    // RTC - check the PCF8563 is reachable
    LOG(("[RTC] Probing PCF8563 at I2C address 0x%02X.\n", PCF8563_ADDR));
    if (g_rtc.rtcProbe()) {
        LOG(("[RTC] probing successful.\n"));
        if (g_rtc.rtcInit()) {
            // decide whether the time needs to be set
            voltageOK = g_rtc.rtcVoltageOK();
            #ifdef USE_COMPILE_TIME
            //writeRtcSeededFlag(false);
            if (readRtcSeededFlag() == false) {
                // set time from compile time stamp
                LOG(("[RTC] first startup after compilation, resetting to compile time.\n"));
                tm compileTime = {};
                g_rtc.getCompileTime(compileTime);
                LOG(("[RTC] setting system time from compile time"));
                LOG("[TIME] %04d-%02d-%02d (%s) %02d:%02d:%02d\n",
                    compileTime.tm_year, compileTime.tm_mon, compileTime.tm_mday,
                    kWeekdayNames[compileTime.tm_wday],
                    compileTime.tm_hour, compileTime.tm_min, compileTime.tm_sec
                );
                if (g_rtc.rtcSetTime(compileTime)) {
                    writeRtcSeededFlag(true);
                    LOG(("[RTC] set rtc to compile time.\n"));
                } else {
                    LOG(("[RTC] ERROR: failed to set rtc to compile time.\n"));
                }
            }
            #endif
            // read time and sync the ESP32 system clock
            if (voltageOK) {
                // read time and sync the ESP32 system clock
                LOG(("[RTC] Battery OK — retaining stored time.\n"));
                RtcTime rt;
                if (g_rtc.rtcGetTime(rt)) {
                    g_rtc.syncSystemClock(rt);
                    LOG(("[RTC] ESP32 system clock synced.\n"));
                    LOG(("[TIME] %04d-%02d-%02d (%s) %02d:%02d:%02d\n",
                        rt.year, rt.month, rt.day,
                        kWeekdayNames[rt.weekday],
                        rt.hour, rt.minute, rt.second));
                } else {
                    LOG(("[RTC] ERROR: could not read rtc time.\n"));
                }
            } else {
                LOG(("[RTC] WARNING: Voltage Low flag set — backup battery may be depleted.\n"));
                LOG(("[RTC] Time is unreliable.\n"));
            }
        } else {
            LOG(("[RTC] could not initialise PCF8563.\n"));
        }
    } else {
        LOG(("[RTC] NOT FOUND: check wiring.\n"));
    }

    // read nv memory
    loadNvsCredentials();

    // get internal sensors data
    g_bat.begin();

    // reset wifi
    g_wifi.begin();
}

void loop()
{
    sensorInternal_t internalSensorSample;
    
    // read sensors: temperature, humidity
    LOG(("[SHT] Probing SHT4X at I2C address 0x%02X.\n", PCF8563_ADDR));
    if (g_sht.probe()) {
        LOG(("[SHT] probing successful.\n"));
        if (g_sht.readSensor(internalSensorSample.temperature, internalSensorSample.humidity)) {
            LOG(("[SHT] %.2f C  %.2f %%\n", internalSensorSample.temperature, internalSensorSample.humidity));
        } else {
            LOG(("[SHT] read failed\n"));
        }
    } else {
        LOG(("[SHT] NOT FOUND: check wiring.\n"));
    }

    // read sensors: battery voltage
    if (g_bat.read(internalSensorSample.voltage)) {
        LOG(("[BAT] %.2f V\n", internalSensorSample.voltage));
    } else {
        LOG(("[BAT] read failed\n"));
    }
    g_bat.end();

    // wifi sta mode
    if (wakeupState==wakeupState_t::LeftButton || wakeupState==wakeupState_t::MidButton) {
        g_wifi.requestSta(nvsStaSsid.c_str(), nvsStaPassword.c_str());
    }
    LOG(("\n[WiFi] wifi in state %s\n", wifiStateString(g_wifi.state())));
    g_wifi.checkConnection();

    //request time over NTP
    if (g_wifi.state() != WifiState::StaActive) {
        LOG(("[WiFi] wifi not connected, can not update time over NTP\n"));
    } else {
        LOG(("[RTC] updating Time from NTP time.\n"));
        tm localTime = {};
        if( g_rtc.getNtpTime(localTime) ) {
            LOG(("[RTC] setting system time from NTP time"));
            LOG(("[TIME] %04d-%02d-%02d (%s) %02d:%02d:%02d\n",
                localTime.tm_year, localTime.tm_mon, localTime.tm_mday,
                kWeekdayNames[localTime.tm_wday],
                localTime.tm_hour, localTime.tm_min, localTime.tm_sec));
            if (g_rtc.rtcSetTime(localTime)) {
                LOG(("[RTC] set rtc to NTP time.\n"));
            } else {
                LOG(("[RTC] ERROR: failed to set rtc to NTP time.\n"));
            }
            // read time and sync the ESP32 system clock
            RtcTime rt;
            if (g_rtc.rtcGetTime(rt)) {
                g_rtc.syncSystemClock(rt);
                LOG(("[RTC] ESP32 system clock synced.\n"));
                LOG(("[TIME] %04d-%02d-%02d (%s) %02d:%02d:%02d\n",
                    rt.year, rt.month, rt.day,
                    kWeekdayNames[rt.weekday],
                    rt.hour, rt.minute, rt.second));
            } else {
                LOG(("[RTC] ERROR: could not read rtc time.\n"));
            }
        } else {
            LOG(("[RTC] ERROR: failed to get NTP time.\n"));
        }
    }
    readingEpoch = getEpochTime();
    internalSensorSample.timeStamp = readingEpoch;
    
    // load data from sd
    forecastData_t forecastData;
    bool validForecast = false;
    historicData_t historicData;
    bool validHistory = false;
    time_t lastInternalRecordEpoch = (time_t)(-1);
    bool skippedInternalRecord = false;
    {
        String dataString;
        g_sd.begin();
        if (g_sd.isCardInserted()) {
            if (g_sd.mountCard()) {
                g_sd.ensureCsvHeader();
                //g_sd.listDir("/",0);

                //load history first, so we can decide whether a new sample is due
                validHistory = g_sd.readRecentReadings(historicData, readingEpoch - 3 * 24*60*60);
                if (validHistory) {
                    lastInternalRecordEpoch = historicData.max_Time;
                    LOG(("[SD] history loaded\n"));
                } else {
                    LOG(("[FC] failed to load history\n"));
                }

                if (validHistory && lastInternalRecordEpoch != (time_t)(-1) &&
                    (readingEpoch - lastInternalRecordEpoch) < RTC_WAKE_SECONDS) {
                    skippedInternalRecord = true;
                    LOG(("[SD] skipping write: last internal record was %llds ago, waiting for %llds more\n",
                               (long long)(readingEpoch - lastInternalRecordEpoch),
                               (long long)(RTC_WAKE_SECONDS - (readingEpoch - lastInternalRecordEpoch))));
                } else {
                    if (g_sd.appendReading(internalSensorSample)) {
                        LOG(("[SD] reading appended\n"));
                        lastInternalRecordEpoch = readingEpoch;
                    } else {
                        LOG(("[SD] append failed\n"));
                    }
                }
                
                //update history
                if (validHistory && !skippedInternalRecord) {
                    historicData.max_temperature = std::max(historicData.max_temperature, internalSensorSample.temperature);
                    historicData.min_temperature = std::min(historicData.min_temperature, internalSensorSample.temperature);
                    historicData.temperature[internalSensorSample.timeStamp] = internalSensorSample.temperature;
                    historicData.relative_humidity[internalSensorSample.timeStamp] = internalSensorSample.humidity;
                }

                //load forecast
                if (g_sd.readForecast(dataString)) {
                    LOG(("[SD] forecast loaded\n"));
                    validForecast = parseForecast(dataString, forecastData);
                } else {
                    LOG(("[FC] failed to load forecast\n"));
                }

            }
        } else {
            LOG(("[SD] No card detected at startup. Please insert a card.\n"));
        }

        if (g_wifi.state() != WifiState::StaActive) {
            LOG(("[WiFi] wifi not connected, can not request forecast\n"));
        } else {
            // if (forecastData.requestTime != (time_t)(-1) && forecastData.requestTime > readingEpoch - 2 * 60*60) {
            //     LOG(("[FC] forecast recently updated\n"));
            // } else {
            //     LOG(("[FC] forecast out of date\n"));
            LOG(("[WiFi] requesting new forecast\n"));
            validForecast = requestForecast(dataString);
            if (validForecast) {
                forecastData.requestTime = (time_t)(-1);
                dataString.remove(dataString.length() - 1);
                dataString = dataString + ",\"requestTime\":"+String(readingEpoch)+"\n}";
                LOG(("[FC] forecast request successful\n"));
                if (parseForecast(dataString, forecastData)) {
                    if (g_sd.writeForecast(dataString)) {
                        LOG(("[FC] fresh forecast stored\n"));
                    } else {
                        LOG(("[FC] failed to store forecast\n"));
                    }
                } else {
                    LOG(("[FC] forecast parse failed\n"));
                }
            } else {
                LOG(("[FC] forecast request failed\n"));
            }
            // }
        }
        dataString.clear();
        g_sd.unmountCard();
        g_sd.end();
    }
    
    //wifi ap mode
    if (wakeupState==wakeupState_t::MidButton) {
        LOG(("[Wifi] setting up AP mode\n"));
        
        // Build JSON data string
        String jsonData = "[";
        time_t iTime = (time_t)(-1);
        for(auto iter = historicData.temperature.begin(); iter != historicData.temperature.end(); ++iter) {
            iTime =  iter->first;
            if (iter != historicData.temperature.begin()) {
                jsonData += ",";
            }
            jsonData += "{\"date\":\"" + formatTimestamp(iTime) + 
                "\",\"temperature\":" + String(historicData.temperature[iTime]) +
                ",\"humidity\":" + String(historicData.relative_humidity[iTime]) + "}";
        }
        jsonData += "]";

        g_wifi.setupIndex(jsonData);

        g_wifi.requestAp(nvsApSsid.c_str(), nvsApPassword.c_str());
    }
    LOG(("\n[WiFi] wifi in state %s\n", wifiStateString(g_wifi.state())));

    // update screen
    {
        systemState_t systemState;
        systemState.rtcState = voltageOK;
        systemState.wifiState = (g_wifi.state() == WifiState::ApActive);
        if (systemState.wifiState) {
            String ipStr = WiFi.softAPIP().toString();
            systemState.wifiIp = ipStr;
        } else {
            systemState.wifiIp = "Nooo";
        }
        LOG(("[sys] rtcState:%i\n", systemState.rtcState));
        LOG(("[sys] wifiState:%i\n", systemState.wifiState));
        LOG(("[sys] wifiIp:%s\n", systemState.wifiIp));

        g_ui.begin();
        g_ui.render(internalSensorSample, systemState, historicData, forecastData);
        //g_ui.hibernate();
    }
    
    time_t currentEpoch = readingEpoch;
    while(currentEpoch - lastInternalRecordEpoch < RTC_WAKE_SECONDS) {
        currentEpoch = getEpochTime();

        if (g_wifi.state() == WifiState::ApActive) {
            g_wifi.servePage();
            delay(5000);
            LOG(("rem. t%i\n",(RTC_WAKE_SECONDS - (currentEpoch - lastInternalRecordEpoch))));
            //yield();
        } else {
            // disable wifi if enabled
            g_wifi.requestOff();

            // play buzzer melody
            g_buz.begin();
            g_buz.buzzer_melody();
            
            // LED off
            led.ledOff();
            
            currentEpoch = getEpochTime();
            time_t remainingSleep = RTC_WAKE_SECONDS - (currentEpoch - lastInternalRecordEpoch);
            enterDeepSleep(remainingSleep);
        }
    }
}
