#include "wifi_manager.h"
#include "config.h"
#include "sd_manager.h"

extern SdManager g_sd;

// ----- Webserver -----

static const char indexHtml[] = R"HTML(
<!doctype html><html><head><meta charset="utf-8">
<title>reTerminal - Setup</title>
<style>
body{font-family:sans-serif;max-width:80%;margin:1em auto;padding:0 1em;font-family:Tahoma,Verdana,Arial,sans-serif;background:#444;color:#ddd;}
h1{font-size:1.4em;border-bottom:2px solid #444;padding-bottom:.2em}
fieldset{margin:1em 0;padding:1em;border:1px solid #ccc;border-radius:6px}
legend{font-weight:bold;padding:0 .4em}
input[type=text],input[type=password],input[type=number]{width:100%;padding:.5em;font-size:1em;box-sizing:border-box}
label{display:block;margin:.5em 0 .2em}
button{padding:.6em 1.2em;font-size:1em;margin-top:.6em;cursor:pointer}
.ok{color:#080}.err{color:#a00}
.plot{width:100%;height:300px;margin:0 0 1.5em;background:#eee;border:1px solid #aaa;box-sizing:border-box}
.plot canvas{display:block;width:100%;height:100%}
</style>
</head><body>

<h1>reTerminal E1001 — Dashboard</h1>

<h2>Temperature in °C</h2>
<div class="plot"><canvas id="temperature"></canvas></div>

<h2>Humidity in %</h2>
<div class="plot"><canvas id="humidity"></canvas></div>

<h2>Pressure in mBar</h2>
<div class="plot"><canvas id="pressure"></canvas></div>

<script>
var chartData = JSON.parse(decodeURIComponent('%CHART_DATA%'));

// Small offline canvas plotter. It intentionally has no external dependencies.
function parseTimestamp(value) {
    var parts = value.split(/[\-_:\s]/).map(Number);
    if (parts.length < 6 || parts.some(isNaN)) return NaN;
    return new Date(parts[2], parts[1] - 1, parts[0], parts[3], parts[4], parts[5]).getTime();
}

function niceNumber(value) {
    if (!isFinite(value)) return "-";
    return Math.abs(value) >= 10 ? value.toFixed(1) : value.toFixed(2);
}

function createChart(canvasId, dataKey, color, fixedDomain) {
    var canvas = document.getElementById(canvasId);
    var context = canvas.getContext("2d");
    var margin = {top: 18, right: 16, bottom: 32, left: 52};

    function draw() {
        var width = canvas.clientWidth;
        var height = canvas.clientHeight;
        var scale = window.devicePixelRatio || 1;
        canvas.width = width * scale;
        canvas.height = height * scale;
        context.setTransform(scale, 0, 0, scale, 0, 0);
        context.clearRect(0, 0, width, height);
        context.font = "12px sans-serif";
        context.lineWidth = 1;

        var data = chartData.map(function(item) {
            return {time: parseTimestamp(item.date), value: Number(item[dataKey])};
        }).filter(function(item) { return isFinite(item.time) && isFinite(item.value); });
        if (!data.length) {
            context.fillStyle = "#555";
            context.fillText("No data available", margin.left, height / 2);
            return;
        }

        var minTime = data[0].time;
        var maxTime = data[data.length - 1].time;
        if (minTime === maxTime) maxTime = minTime + 1;
        var minValue = fixedDomain ? fixedDomain[0] : Math.min.apply(null, data.map(function(item) { return item.value; }));
        var maxValue = fixedDomain ? fixedDomain[1] : Math.max.apply(null, data.map(function(item) { return item.value; }));
        if (minValue === maxValue) { minValue -= 1; maxValue += 1; }
        var plotWidth = width - margin.left - margin.right;
        var plotHeight = height - margin.top - margin.bottom;
        var x = function(time) { return margin.left + (time - minTime) / (maxTime - minTime) * plotWidth; };
        var y = function(value) { return margin.top + (maxValue - value) / (maxValue - minValue) * plotHeight; };

        context.strokeStyle = "#ccc";
        context.fillStyle = "#555";
        context.textAlign = "right";
        for (var tick = 0; tick <= 4; tick++) {
            var tickValue = minValue + (maxValue - minValue) * tick / 4;
            var tickY = y(tickValue);
            context.beginPath(); context.moveTo(margin.left, tickY); context.lineTo(width - margin.right, tickY); context.stroke();
            context.fillText(niceNumber(tickValue), margin.left - 6, tickY + 4);
        }
        context.textAlign = "center";
        context.fillText(new Date(minTime).toLocaleDateString(), margin.left, height - 10);
        context.fillText(new Date(maxTime).toLocaleDateString(), width - margin.right, height - 10);
        context.strokeStyle = color;
        context.lineWidth = 2;
        context.beginPath();
        data.forEach(function(item, index) {
            var pointX = x(item.time), pointY = y(item.value);
            if (index === 0) context.moveTo(pointX, pointY); else context.lineTo(pointX, pointY);
        });
        context.stroke();
    }

    draw();
    window.addEventListener("resize", draw);
}

createChart("temperature", "temperature", "#d33");
createChart("humidity", "humidity", "#36c", [0, 100]);
createChart("pressure", "pressure", "#384", null);
</script>

<p><a href="/setup">go to setup</a></p>
</body></html>
)HTML";

static const char configHtml[] = R"HTML(
<!doctype html><html><head><meta charset="utf-8">
<title>reTerminal - Setup</title>
<style>
body{font-family:sans-serif;max-width:80%;margin:1em auto;padding:0 1em;font-family:Tahoma,Verdana,Arial,sans-serif;background:#444;color:#ddd;}
h1{font-size:1.4em;border-bottom:2px solid #444;padding-bottom:.2em}
fieldset{margin:1em 0;padding:1em;border:1px solid #ccc;border-radius:6px}
legend{font-weight:bold;padding:0 .4em}
input[type=text],input[type=password],input[type=number]{width:100%;padding:.5em;font-size:1em;box-sizing:border-box}
label{display:block;margin:.5em 0 .2em}
button{padding:.6em 1.2em;font-size:1em;margin-top:.6em;cursor:pointer}
.ok{color:#080}.err{color:#a00}
</style>
</head><body>

<h1>reTerminal E1001 — Setup</h1>

<fieldset>
<legend>Update Wi-Fi credentials</legend>
<form method="POST" action="/config">
<label>SSID</label>       <input type="text"     name="ssid" required>
<label>Password</label>   <input type="password" name="pass" required minlength="8">
<label>Latitude</label>   <input type="number"   name="lat" step="0.001" value="%LAT_VALUE%">
<label>Longitude</label>  <input type="number"   name="lon" step="0.001" value="%LON_VALUE%">
<label>Master Key</label> <input type="password" name="masterKey" required>
<button type="submit">save</button>
</form>
</fieldset>

<p><a href="/setup">go to setup</a></p>
</body></html>
)HTML";

// ---- Helper functions ----

String urlEncode(const String& str) {
    String encoded = "";
    for (size_t i = 0; i < str.length(); i++) {
        char c = str[i];
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || 
            (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded += c;
        } else {
            encoded += '%';
            char hex[3];
            sprintf(hex, "%02X", (unsigned char)c);
            encoded += hex;
        }
    }
    return encoded;
}

static time_t currentLocalTimestamp()
{
    time_t now = time(nullptr);
    struct tm localTime = {};
    if (localtime_r(&now, &localTime) == nullptr) {
        return 0;
    }
    return mktime(&localTime);
}

// ---- handlers ----

void WifiManager::setupIndex(String jsonData)
{
    _indexData = urlEncode(jsonData);
}

void WifiManager::handleIndex()
{
    if (_server) {
        // Replace placeholder with actual data
        String html = String(indexHtml);
        html.replace("%CHART_DATA%", _indexData);
        
        _server->send(200, "text/html", html);
    } else {
        LOG(("[WiFi] ERROR: AP server not running\n"));
        requestOff();
    }
}

void WifiManager::handleSetup()
{
    if (_server) {
        // Get stored coordinates from NVS
        String lat = String(nvsForecastLatitude, 3);
        String lon = String(nvsForecastLongitude, 3);
        
        // Build HTML with coordinates inserted
        String html = String(configHtml);
        html.replace("%LAT_VALUE%", lat);
        html.replace("%LON_VALUE%", lon);

        _server->send(200, "text/html", html);
    } else {
        LOG(("[WiFi] ERROR: AP server not running\n"));
        requestOff();
    }
}

void WifiManager::handleIngest()
{
    if (_server) {
        if (!_server->hasArg("temp") || !_server->hasArg("hum")) {
            _server->send(400, "application/json", "{\"ok\":false,\"error\":\"temp and hum are required\"}");
            return;
        }

        // The RTC synchronizes the system clock; convert its local time to an epoch.
        time_t timestamp = currentLocalTimestamp();
        //if (_server->hasArg("timestamp")) {
        //    timestamp = static_cast<time_t>(strtoll(_server->arg("timestamp").c_str(), nullptr, 10));
        //}
        if (timestamp <= 0) {
            _server->send(503, "application/json", "{\"ok\":false,\"error\":\"local clock is not set\"}");
            return;
        }
        float temp = _server->arg("temp").toFloat();
        float hum  = _server->arg("hum").toFloat();
        float pres = _server->hasArg("press") ? _server->arg("press").toFloat() : NAN;
        float lux  = _server->hasArg("lux")   ? _server->arg("lux").toFloat()   : NAN;
        float volt = _server->hasArg("volt")  ? _server->arg("volt").toFloat()  : NAN;

        bool saved = false;
        if (g_sd.begin() && g_sd.mountCard()) {
            saved = g_sd.ensureExternalCsvHeader() &&
                    g_sd.appendExternalReading(timestamp, temp, hum, pres, lux, volt);
            g_sd.unmountCard();
            g_sd.end();
        }

        if (saved) {
            _server->send(200, "application/json", "{\"ok\":true}");
        } else {
            _server->send(503, "application/json", "{\"ok\":false,\"error\":\"unable to append external CSV\"}");
        }

    } else {
        LOG(("[WiFi] ERROR: AP server not running\n"));
        requestOff();
    }
}

void WifiManager::handleConfig()
{
    if (_server) {
        if (!_server->hasArg("masterKey") || _server->arg("masterKey") != AP_MASTER_KEY) {
            _server->send(401, "text/plain", "wrong Master Key");
            return;
        }

        if (!_server->hasArg("ssid") || !_server->hasArg("lat") || !_server->hasArg("lon")) {
            _server->send(400, "text/plain", "missing setup values");
            return;
        }

        // Keep the submitted strings alive while saving and starting STA mode.
        String ssid = _server->arg("ssid");
        String pass = _server->hasArg("pass") ? _server->arg("pass") : String();
        float lat = _server->arg("lat").toFloat();
        float lon = _server->arg("lon").toFloat();

        if (ssid.length() == 0) {
            _server->send(400, "text/plain", "SSID is required");
            return;
        }
        if (pass.length() < 8) {
            _server->send(400, "text/plain", "password must be at least 8 characters");
            return;
        }

        saveNvsCredentials(std::string(ssid.c_str()), std::string(pass.c_str()), lat, lon);
        _server->send(200, "text/plain", "setup saved");
        LOG(("[WIFI] updated credentials: SSID=%s, PASS=%s, LAT=%.3f, LON=%.3f\n", ssid.c_str(), pass.c_str(), lat, lon));
        requestOff();
    } else {
        LOG(("[WiFi] ERROR: AP server not running\n"));
        requestOff();
    }
}

void WifiManager::handleNotFound()
{
    if (_server) {
        _server->send(404, "text/plain", "not found");
    } else {
        LOG(("[WiFi] ERROR: AP server not running\n"));
        requestOff();
    }
}

// ---- WifiManager ----

void WifiManager::begin()
{
    WiFi.mode(WIFI_OFF);
    _initTime = (time_t)(-1);
    _state = WifiState::Off;
    _server = nullptr;
}

void WifiManager::requestOff()
{
    if (_state == WifiState::ApActive) {
        if (_server) {
            _server->stop();
            _server = nullptr;
        }
        WiFi.softAPdisconnect(true);
        LOG(("[WiFi] AP disconnected.\n"));
    } else if (_state == WifiState::StaActive) {
        WiFi.disconnect();
        LOG(("[WiFi] STA disconnected.\n"));
    }
    WiFi.mode(WIFI_OFF);
    _initTime = (time_t)(-1);
    _state = WifiState::Off;
    LOG(("[WiFi] disabled\n"));
}

void WifiManager::requestSta(const char *ssid, const char *pass)
{
    if (state() == WifiState::StaActive) {
        LOG(("[WiFi] already in STA mode\n"));
        return;
    } else {
        requestOff();
    }
    LOG(("[WiFi] requesting STA\n"));
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, pass);
    
    wl_status_t wifiStatus;
    while (true) {
        wifiStatus = WiFi.status();
        if (wifiStatus == WL_CONNECTED) {
            _initTime = millis();
            _state = WifiState::StaActive;
            LOG(("[WiFi] STA up: ip=%s\n", WiFi.softAPIP().toString().c_str()));
            break;
        } else if ((millis() - _initTime) >= STA_SETUP_TIMEOUT_MS ||
                    wifiStatus == WL_CONNECT_FAILED ||
                    wifiStatus == WL_NO_SSID_AVAIL) {
            LOG(("[WiFi] STA timeout/failed\n"));
            requestOff();
            break;
        }
        delay(100);
        yield();
        LOG(("."));
    }
}

void WifiManager::requestAp(const char *ssid, const char *pass)
{
    if (state() == WifiState::ApActive) {
        LOG(("[WiFi] already in AP mode\n"));
        return;
    } else {
        requestOff();
    }
    if (ssid == nullptr || strlen(ssid) == 0 || strlen(ssid) > 32) {
        LOG(("[WiFi] invalid AP SSID length\n"));
        requestOff();
        return;
    }
    if (pass == nullptr || (strlen(pass) > 0 && (strlen(pass) < 8 || strlen(pass) > 63))) {
        LOG(("[WiFi] invalid AP password length (must be empty or 8-63 characters)\n"));
        requestOff();
        return;
    }
    LOG(("[WiFi] requesting AP\n"));
    
    //WiFi.mode(WIFI_AP);
    WiFi.mode(WIFI_AP_STA);
    IPAddress apIP(192, 168, 0, 1);
    IPAddress gateway(192, 168, 0, 1);
    IPAddress subnet(255, 255, 255, 0);
    if (!WiFi.softAPConfig(apIP, gateway, subnet)) {
        LOG(("[WiFi] AP IP configuration failed.\n"));
        requestOff();
        return;
    }
    if (!WiFi.softAP(ssid, pass)) {
        
        LOG(("[WiFi] AP creation failed.\n"));
        requestOff();
        return;
    }

    static WebServer server(80);
    _server = &server;
    _server->on("/",        HTTP_GET,  [this]() { handleIndex(); });
    // POST /ingest as application/x-www-form-urlencoded, for example:
    // curl -X POST http://192.168.4.1/ingest -d "temp=21.5&hum=48.2&press=1013.4&lux=120&volt=3.8&timestamp=1720000000"
    // temp and hum are required; timestamp, press, lux, and volt are optional.
    _server->on("/ingest",  HTTP_POST, [this]() { handleIngest(); });
    _server->on("/setup",   HTTP_GET,  [this]() { handleSetup(); });
    _server->on("/config",  HTTP_POST, [this]() { handleConfig(); });
    _server->onNotFound([this]() { handleNotFound(); });
    _server->begin();
    LOG(("[WiFi] requested AP\n"));

    _initTime = millis();
    _state = WifiState::ApActive;
    IPAddress myIP = WiFi.softAPIP();
    LOG(("[WiFi] AP IP address:"));
    LOG(("%s\n",myIP));
}

bool WifiManager::checkConnection()
{
    if (WifiState::StaActive == _state) {
        if (WiFi.status() != WL_CONNECTED) {
            LOG(("[WiFi] STA lost link\n"));
            requestOff();
            return false;
        } else {
            LOG(("[WiFi] STA still connected\n"));
            return true;
        }
    }
    return false;
}

void WifiManager::servePage() {
    if (_state == WifiState::ApActive) {
        if (_server) {
            _server->handleClient();
        } else {
            LOG(("[WiFi] ERROR: AP server not running\n"));
            requestOff();
        }
    }
}