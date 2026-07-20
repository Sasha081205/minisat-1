// ============================================
//                    ESP32-S3
// ============================================

#include <WiFi.h>
#include <WebServer.h>
#include <HardwareSerial.h>

const char* AP_SSID     = "MINISAT_GS";
const char* AP_PASSWORD = "groundstation";

#define MEGA_RX_PIN  18
#define MEGA_TX_PIN  5

HardwareSerial MegaSerial(2);
WebServer server(80);

// ============ TELEMETRY STRUCT ============

struct __attribute__((packed)) TelemetryPacket {
  uint8_t sync1;
  uint8_t sync2;
  uint16_t seq;
  uint32_t t;
  uint8_t state;
  float ax, ay, az;
  float gx, gy, gz;
  float aMag, maxA;
};

TelemetryPacket currentTelem;
uint8_t lastMissionState = 255;

const char* STATE_NAMES[] = {
  "STANDBY", "ARMED", "ASCENT", "APOGEE",
  "DESCENT", "LANDED", "ABORT"
};

// ============ UART PARSING ============

enum RxState { WAIT_SYNC1, WAIT_SYNC2, READ_DATA };
RxState rxState = WAIT_SYNC1;
uint8_t rxBuffer[sizeof(TelemetryPacket)];
int rxIndex = 0;

// ============ LOGGING ============

String latestLog = "";
int logId = -1;

void addLog(String msg) {
  float missionTime = currentTelem.t / 1000.0;
  latestLog = "[T+" + String(missionTime, 1) + "s] " + msg;
  logId++;
  Serial.println(latestLog);
}

// ============ WEB API ============

void handleAPI() {
  String json = "{";
  json += "\"seq\":"; json += currentTelem.seq; json += ",";
  json += "\"t\":"; json += currentTelem.t; json += ",";
  
  json += "\"state\":\""; 
  if (currentTelem.state <= 6) json += STATE_NAMES[currentTelem.state]; 
  else json += "ERR";
  json += "\",";
  
  json += "\"ax\":"; json += String(currentTelem.ax, 2); json += ",";
  json += "\"ay\":"; json += String(currentTelem.ay, 2); json += ",";
  json += "\"az\":"; json += String(currentTelem.az, 2); json += ",";
  json += "\"aMag\":"; json += String(currentTelem.aMag, 2); json += ",";
  json += "\"maxA\":"; json += String(currentTelem.maxA, 2); json += ",";
  
  json += "\"log_id\":"; json += logId; json += ",";
  json += "\"log_msg\":\""; json += latestLog; json += "\"";
  json += "}";
  
  server.send(200, "application/json", json);
}

void handleCmd() {
  if (server.hasArg("b")) {
    uint8_t btn = (uint8_t)server.arg("b").toInt();
    uint8_t cmdPacket[2] = {0xBB, btn};
    MegaSerial.write(cmdPacket, 2);
    addLog("Uplink CMD: " + String(btn));
    server.send(200, "text/plain", "OK");
  }
}

// ============ DASHBOARD HTML ============

void handleRoot() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>MiniSat-1 GS</title>
<style>
* { box-sizing: border-box; margin: 0; padding: 0; font-family: 'Courier New', monospace; }
body { background: #0a0e27; color: #00ff88; padding: 12px; }
h1 { text-align: center; text-shadow: 0 0 10px #00ff88; margin-bottom: 10px; }
.conn { display: flex; justify-content: center; gap: 10px; margin-bottom: 15px; font-size: 0.9em; }
.pill { background: #1a1f3a; border: 1px solid #00ff88; padding: 4px 10px; border-radius: 12px; }
.dot { display: inline-block; width: 10px; height: 10px; border-radius: 50%; margin-right: 5px; }
.on { background: #00ff88; box-shadow: 0 0 8px #00ff88; }
.off { background: #ff4444; }
.banner { text-align: center; font-size: 2em; font-weight: bold; padding: 15px; margin-bottom: 15px; background: #1a1f3a; border: 2px solid; border-radius: 8px; transition: 0.3s;}
.grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(100px, 1fr)); gap: 10px; max-width: 900px; margin: 0 auto 15px; }
.card { background: #1a1f3a; border: 1px solid #00ff88; border-radius: 8px; padding: 10px; text-align: center; }
.lbl { color: #88aacc; font-size: 0.8em; }
.val { color: #ffcc00; font-size: 1.4em; font-weight: bold; margin: 5px 0; }
.bar-bg { background: #2a3a5a; height: 15px; border-radius: 8px; overflow: hidden; margin-top: 5px; }
.bar-fill { background: #ffcc00; height: 100%; width: 0%; transition: width 0.2s; }
.ctrl { background: #1a1f3a; border: 2px solid #00ff88; border-radius: 8px; padding: 15px; max-width: 900px; margin: 0 auto 15px; text-align: center; }
.brow { display: flex; justify-content: center; gap: 8px; flex-wrap: wrap; margin-top: 10px; }
button { background: #2a3a5a; color: #fff; border: 1px solid #00ff88; border-radius: 6px; padding: 10px 15px; font-weight: bold; cursor: pointer; transition: 0.2s; }
button:active { transform: scale(0.95); background: #00ff88; color: #000; }
.log { background: #000; border: 1px solid #00ff88; border-radius: 6px; padding: 10px; max-width: 900px; margin: 0 auto; height: 120px; overflow-y: auto; font-size: 0.8em; }
</style>
</head>
<body>

<h1>🛰️ MiniSat-1 Ground Station</h1>

<div class="conn">
  <div class="pill"><span class="dot off" id="wsDot"></span>Link: <span id="wsState">WAIT</span></div>
  <div class="pill">PKT: <span id="pkt">0</span></div>
  <div class="pill">T+ <span id="tm">0.0</span>s</div>
</div>

<div class="banner" id="banner" style="border-color:#00ff88; color:#00ff88;">STANDBY</div>

<div class="grid">
  <div class="card"><div class="lbl">Acc X</div><div class="val" id="ax">0.00</div></div>
  <div class="card"><div class="lbl">Acc Y</div><div class="val" id="ay">0.00</div></div>
  <div class="card"><div class="lbl">Acc Z</div><div class="val" id="az">0.00</div></div>
  <div class="card" style="grid-column: span 2;">
    <div class="lbl">G-Force (|Mag|)</div>
    <div class="val" id="am">0.00</div>
    <div class="bar-bg"><div class="bar-fill" id="accBar"></div></div>
  </div>
</div>

<div class="ctrl">
  <div>🎮 FLIGHT DIRECTORS CONSOLE</div>
  <div class="brow">
    <button onclick="cmd(1)" style="border-color:#ffaa00; color:#ffaa00;">🟢 ARM</button>
    <button onclick="cmd(8)" style="border-color:#00aaff; color:#00aaff;">🚀 LAUNCH</button>
    <button onclick="cmd(2)" style="border-color:#ff4444; color:#ff4444;">🛑 ABORT</button>
    <button onclick="cmd(4)">↻ RESET</button>
    <button onclick="cmd(64)">🔔 CHIME</button>
  </div>
</div>

<div class="log" id="log"></div>

<script>
  let lastLogId = -1;

  function poll() {
    fetch('/api')
      .then(r => r.json())
      .then(d => {
        document.getElementById('wsDot').className = 'dot on';
        document.getElementById('wsState').innerText = 'LIVE';
        
        document.getElementById('pkt').innerText = d.seq;
        document.getElementById('tm').innerText = (d.t / 1000).toFixed(1);
        document.getElementById('ax').innerText = d.ax.toFixed(2);
        document.getElementById('ay').innerText = d.ay.toFixed(2);
        document.getElementById('az').innerText = d.az.toFixed(2);
        document.getElementById('am').innerText = d.aMag.toFixed(2);
        
        let pct = (d.aMag / 40.0) * 100;
        if(pct > 100) pct = 100;
        document.getElementById('accBar').style.width = pct + '%';
        
        const b = document.getElementById('banner');
        b.innerText = d.state;
        const colors = {'STANDBY':'#88aacc','ARMED':'#ffaa00','ASCENT':'#00aaff','APOGEE':'#ff00ff','DESCENT':'#ffff00','LANDED':'#00ff88','ABORT':'#ff4444'};
        b.style.color = colors[d.state] || '#00ff88';
        b.style.borderColor = colors[d.state] || '#00ff88';

        if (d.log_id !== lastLogId && lastLogId !== -1 && d.log_msg !== "") {
          const log = document.getElementById('log');
          const div = document.createElement('div');
          div.innerText = d.log_msg;
          log.appendChild(div);
          log.scrollTop = log.scrollHeight;
        }
        if (d.log_id !== -1) {
            lastLogId = d.log_id;
        }
      })
      .catch(e => {
        document.getElementById('wsDot').className = 'dot off';
        document.getElementById('wsState').innerText = 'LOST';
      });
  }

  // 5 Aggiornamenti al secondo
  setInterval(poll, 200);

  function cmd(btn) {
    fetch('/cmd?b=' + btn);
  }
</script>
</body>
</html>
)rawliteral";
  server.send(200, "text/html", html);
}

// ============ SETUP ============

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  MegaSerial.begin(115200, SERIAL_8N1, MEGA_RX_PIN, MEGA_TX_PIN);
  
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  Serial.printf("\nAP: %s IP: %s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
  
  server.on("/", handleRoot);
  server.on("/api", handleAPI);
  server.on("/cmd", handleCmd);
  server.begin();
  
  Serial.println(F("SYSTEM LIVE"));
}

// ============ LOOP ============

void loop() {
  server.handleClient();
  
  while (MegaSerial.available()) {
    uint8_t c = MegaSerial.read();
    
    switch(rxState) {
      case WAIT_SYNC1: 
        if (c == 0xAA) rxState = WAIT_SYNC2; 
        break;
        
      case WAIT_SYNC2:
        if (c == 0x55) { 
          rxState = READ_DATA; 
          rxIndex = 2; 
          rxBuffer[0] = 0xAA; 
          rxBuffer[1] = 0x55; 
        } else { 
          rxState = WAIT_SYNC1; 
        }
        break;
        
      case READ_DATA:
        rxBuffer[rxIndex++] = c;
        
        if (rxIndex >= sizeof(TelemetryPacket)) {
           memcpy(&currentTelem, rxBuffer, sizeof(TelemetryPacket));
           
           if (currentTelem.state <= 6) {
               if (currentTelem.state != lastMissionState) {
                  if (lastMissionState != 255) { 
                     if (currentTelem.state == 0 && currentTelem.t == 0) {
                        addLog("MISSION RESET");
                     } else {
                        addLog("STATE -> " + String(STATE_NAMES[currentTelem.state]));
                     }
                  }
                  lastMissionState = currentTelem.state;
               }
           }
           rxState = WAIT_SYNC1;
        }
        break;
    }
  }
}
