#include <esp_now.h>
#include <WiFi.h>
#include <WebServer.h>
#include <math.h>

// ⚠️ Put your WiFi credentials here
const char* ssid     = "Hii";
const char* password = ".,.,.,.,";

#define WINDOW_SIZE 10

WebServer server(80);

typedef struct {
  char nodeID[10];
  float temperature;
  float humidity;
  uint32_t counter;
} SensorData;

struct NodeStats {
  char id[10];
  uint8_t mac[6];
  float tempHistory[WINDOW_SIZE];
  float humHistory[WINDOW_SIZE];
  float lastTemp;
  float lastHum;
  uint32_t lastCounter;
  int index;
  int count;
  int suspicionScore;
  bool active;
  bool identified;
};

NodeStats nodes[5];
int nodeCount = 0;

// ---- Find or register node ----
int getNodeIndex(const uint8_t *mac) {
  for (int i = 0; i < nodeCount; i++) {
    if (memcmp(nodes[i].mac, mac, 6) == 0) return i;
  }
  if (nodeCount < 5) {
    memset(&nodes[nodeCount], 0, sizeof(NodeStats));
    memcpy(nodes[nodeCount].mac, mac, 6);
    nodes[nodeCount].active = true;
    return nodeCount++;
  }
  return -1;
}

// ---- Stats helpers ----
float calcMean(float *arr, int n) {
  float sum = 0;
  for (int i = 0; i < n; i++) sum += arr[i];
  return sum / n;
}

float calcStdDev(float *arr, int n) {
  float mean = calcMean(arr, n);
  float var  = 0;
  for (int i = 0; i < n; i++) var += pow(arr[i] - mean, 2);
  return sqrt(var / n);
}

float calcCorrelation(float *x, float *y, int n) {
  float mx = calcMean(x, n), my = calcMean(y, n);
  float num = 0, dx = 0, dy = 0;
  for (int i = 0; i < n; i++) {
    num += (x[i] - mx) * (y[i] - my);
    dx  += pow(x[i] - mx, 2);
    dy  += pow(y[i] - my, 2);
  }
  if (dx == 0 || dy == 0) return 0;
  return num / sqrt(dx * dy);
}

// ---- Detection logic ----
void analyzeNode(int idx) {
  NodeStats &n = nodes[idx];
  if (n.count < WINDOW_SIZE) return;

  int score = 0;

  float tMean   = calcMean(n.tempHistory, WINDOW_SIZE);
  float tStdDev = calcStdDev(n.tempHistory, WINDOW_SIZE);
  float hMean   = calcMean(n.humHistory, WINDOW_SIZE);
  float hStdDev = calcStdDev(n.humHistory, WINDOW_SIZE);
  float corr    = calcCorrelation(n.tempHistory, n.humHistory, WINDOW_SIZE);

  float tMin = n.tempHistory[0], tMax = n.tempHistory[0];
  for (int i = 1; i < WINDOW_SIZE; i++) {
    if (n.tempHistory[i] < tMin) tMin = n.tempHistory[i];
    if (n.tempHistory[i] > tMax) tMax = n.tempHistory[i];
  }

  if (tMean < -10.0 || tMean > 60.0)  score += 30;
  if (hMean < 0.0   || hMean > 100.0) score += 30;
  if (tStdDev > 5.0)                  score += 25;
  if (hStdDev > 12.0)                 score += 20;
  if (fabs(corr) < 0.1)               score += 20;
  if ((tMax - tMin) > 20.0)           score += 25;

  n.suspicionScore = score;
  n.identified     = (score >= 40);

  Serial.printf("[ANALYSIS] %s → Score: %d → %s\n",
                n.id, score, n.identified ? "FAKE" : "LEGIT");
}

// ---- ESP-NOW receive ----
void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  SensorData received;
  memcpy(&received, data, sizeof(received));

  int idx = getNodeIndex(info->src_addr);
  if (idx < 0) return;

  strncpy(nodes[idx].id, received.nodeID, 10);
  nodes[idx].lastTemp    = received.temperature;
  nodes[idx].lastHum     = received.humidity;
  nodes[idx].lastCounter = received.counter;

  int i = nodes[idx].index % WINDOW_SIZE;
  nodes[idx].tempHistory[i] = received.temperature;
  nodes[idx].humHistory[i]  = received.humidity;
  nodes[idx].index++;
  if (nodes[idx].count < WINDOW_SIZE) nodes[idx].count++;

  analyzeNode(idx);
}

// ---- Web: JSON API ----
void handleData() {
  String json = "{\"nodes\":[";
  for (int i = 0; i < nodeCount; i++) {
    NodeStats &n = nodes[i];
    char mac[18];
    snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
             n.mac[0], n.mac[1], n.mac[2], n.mac[3], n.mac[4], n.mac[5]);

    float tStdDev = (n.count >= WINDOW_SIZE) ? calcStdDev(n.tempHistory, WINDOW_SIZE) : 0;
    float hStdDev = (n.count >= WINDOW_SIZE) ? calcStdDev(n.humHistory,  WINDOW_SIZE) : 0;
    float corr    = (n.count >= WINDOW_SIZE) ? calcCorrelation(n.tempHistory, n.humHistory, WINDOW_SIZE) : 0;

    if (i > 0) json += ",";
    json += "{";
    json += "\"id\":\""           + String(n.id)            + "\",";
    json += "\"mac\":\""          + String(mac)             + "\",";
    json += "\"temp\":"           + String(n.lastTemp, 2)   + ",";
    json += "\"hum\":"            + String(n.lastHum, 2)    + ",";
    json += "\"counter\":"        + String(n.lastCounter)   + ",";
    json += "\"score\":"          + String(n.suspicionScore) + ",";
    json += "\"tStdDev\":"        + String(tStdDev, 2)      + ",";
    json += "\"hStdDev\":"        + String(hStdDev, 2)      + ",";
    json += "\"correlation\":"    + String(corr, 3)         + ",";
    json += "\"dataReady\":"      + String(n.count >= WINDOW_SIZE ? "true" : "false") + ",";
    json += "\"packetsCollected\":" + String(n.count)       + ",";
    json += "\"fake\":"           + String(n.identified ? "true" : "false");
    json += "}";
  }
  json += "]}";
  server.send(200, "application/json", json);
}

// ---- Web: Dashboard HTML ----
void handleRoot() {
  String html = R"rawhtml(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>IoT Node Monitor</title>
<style>
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body { font-family: 'Segoe UI', sans-serif; background: #0f1117; color: #e0e0e0; min-height: 100vh; padding: 24px; }
  h1 { text-align: center; font-size: 22px; font-weight: 600; color: #ffffff; margin-bottom: 6px; }
  .subtitle { text-align: center; font-size: 13px; color: #666; margin-bottom: 28px; }
  .subtitle span { color: #4ade80; font-weight: 600; }
  #status { text-align: center; font-size: 12px; color: #555; margin-bottom: 20px; }
  .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr)); gap: 20px; max-width: 900px; margin: 0 auto; }

  .card { background: #1a1d27; border-radius: 16px; padding: 22px; border: 1px solid #2a2d3a; transition: border-color 0.4s; }
  .card.legit  { border-color: #1a3a2a; }
  .card.fake   { border-color: #3a1a1a; animation: pulse-red 2s infinite; }
  .card.waiting{ border-color: #2a2a1a; }

  @keyframes pulse-red { 0%,100%{border-color:#3a1a1a} 50%{border-color:#e74c3c} }

  .card-header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 18px; }
  .node-id { font-size: 18px; font-weight: 700; letter-spacing: 1px; }
  .badge { font-size: 11px; font-weight: 700; padding: 4px 10px; border-radius: 20px; letter-spacing: 0.5px; }
  .badge.legit   { background: #0d2e1a; color: #4ade80; border: 1px solid #166534; }
  .badge.fake    { background: #2e0d0d; color: #f87171; border: 1px solid #991b1b; }
  .badge.waiting { background: #2a2a1a; color: #facc15; border: 1px solid #713f12; }

  .readings { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-bottom: 18px; }
  .reading { background: #12141e; border-radius: 10px; padding: 14px; text-align: center; }
  .reading .label { font-size: 11px; color: #666; margin-bottom: 6px; text-transform: uppercase; letter-spacing: 0.5px; }
  .reading .value { font-size: 26px; font-weight: 700; }
  .reading .unit  { font-size: 13px; color: #888; margin-left: 2px; }
  .temp-val { color: #fb923c; }
  .hum-val  { color: #60a5fa; }

  .stats { border-top: 1px solid #2a2d3a; padding-top: 14px; }
  .stat-row { display: flex; justify-content: space-between; font-size: 12px; padding: 4px 0; }
  .stat-label { color: #666; }
  .stat-value { color: #ccc; font-weight: 600; }
  .stat-value.bad { color: #f87171; }
  .stat-value.good{ color: #4ade80; }

  .score-bar { margin-top: 14px; }
  .score-label { display: flex; justify-content: space-between; font-size: 12px; margin-bottom: 6px; }
  .bar-track { background: #12141e; border-radius: 99px; height: 8px; overflow: hidden; }
  .bar-fill  { height: 100%; border-radius: 99px; transition: width 0.6s ease; }
  .bar-fill.safe    { background: #4ade80; }
  .bar-fill.warning { background: #facc15; }
  .bar-fill.danger  { background: #ef4444; }

  .mac { font-size: 11px; color: #444; margin-top: 12px; text-align: center; font-family: monospace; }
  .progress { font-size: 12px; color: #facc15; text-align: center; margin-top: 10px; }

  .alert-banner { display: none; background: #2e0d0d; border: 1px solid #991b1b; border-radius: 12px;
                  padding: 14px 20px; text-align: center; margin: 0 auto 24px; max-width: 900px;
                  color: #f87171; font-weight: 600; font-size: 15px; animation: pulse-red 2s infinite; }
  .alert-banner.show { display: block; }
</style>
</head>
<body>

<h1>IoT Node Monitor</h1>
<p class="subtitle">ESP32 ESP-NOW Gateway &nbsp;|&nbsp; False Node Detection &nbsp;|&nbsp; Refresh: <span>3s</span></p>
<div id="status">Connecting...</div>
<div id="alert" class="alert-banner"></div>
<div id="grid" class="grid"></div>

<script>
function getBarClass(score) {
  if (score < 40)  return 'safe';
  if (score < 70)  return 'warning';
  return 'danger';
}
function getBadge(node) {
  if (!node.dataReady) return ['waiting', 'COLLECTING'];
  return node.fake ? ['fake', 'FAKE NODE'] : ['legit', 'LEGITIMATE'];
}
function flagClass(val, bad) { return bad ? 'bad' : 'good'; }

async function fetchData() {
  try {
    const res  = await fetch('/data');
    const json = await res.json();
    const nodes = json.nodes;

    document.getElementById('status').textContent =
      'Last update: ' + new Date().toLocaleTimeString() +
      '  |  Nodes online: ' + nodes.length;

    // Alert banner
    const fakeNodes = nodes.filter(n => n.fake);
    const alertEl = document.getElementById('alert');
    if (fakeNodes.length > 0) {
      alertEl.textContent = '⚠ FALSE NODE DETECTED: ' + fakeNodes.map(n => n.id).join(', ');
      alertEl.classList.add('show');
    } else {
      alertEl.classList.remove('show');
    }

    const grid = document.getElementById('grid');
    grid.innerHTML = '';

    nodes.forEach(node => {
      const [badgeClass, badgeText] = getBadge(node);
      const scorePercent = Math.min((node.score / 150) * 100, 100).toFixed(0);
      const barClass = getBarClass(node.score);
      const ready = node.dataReady;

      const tBad = node.tStdDev > 5;
      const hBad = node.hStdDev > 12;
      const cBad = Math.abs(node.correlation) < 0.1;

      grid.innerHTML += `
        <div class="card ${badgeClass}">
          <div class="card-header">
            <span class="node-id">${node.id}</span>
            <span class="badge ${badgeClass}">${badgeText}</span>
          </div>
          <div class="readings">
            <div class="reading">
              <div class="label">Temperature</div>
              <div class="value temp-val">${node.temp.toFixed(1)}<span class="unit">°C</span></div>
            </div>
            <div class="reading">
              <div class="label">Humidity</div>
              <div class="value hum-val">${node.hum.toFixed(1)}<span class="unit">%</span></div>
            </div>
          </div>
          <div class="stats">
            <div class="stat-row">
              <span class="stat-label">Temp StdDev</span>
              <span class="stat-value ${ready ? flagClass(node.tStdDev, tBad) : ''}">${ready ? node.tStdDev.toFixed(2) : '--'}</span>
            </div>
            <div class="stat-row">
              <span class="stat-label">Hum StdDev</span>
              <span class="stat-value ${ready ? flagClass(node.hStdDev, hBad) : ''}">${ready ? node.hStdDev.toFixed(2) : '--'}</span>
            </div>
            <div class="stat-row">
              <span class="stat-label">T-H Correlation</span>
              <span class="stat-value ${ready ? flagClass(node.correlation, cBad) : ''}">${ready ? node.correlation.toFixed(3) : '--'}</span>
            </div>
            <div class="stat-row">
              <span class="stat-label">Packets</span>
              <span class="stat-value">${node.counter}</span>
            </div>
          </div>
          <div class="score-bar">
            <div class="score-label">
              <span style="color:#888">Suspicion Score</span>
              <span style="color:#ccc">${ready ? node.score + ' / 150' : 'waiting...'}</span>
            </div>
            <div class="bar-track">
              <div class="bar-fill ${barClass}" style="width:${ready ? scorePercent : 0}%"></div>
            </div>
          </div>
          ${!ready ? `<div class="progress">Collecting samples... ${node.packetsCollected} / 10</div>` : ''}
          <div class="mac">${node.mac}</div>
        </div>`;
    });

    if (nodes.length === 0) {
      grid.innerHTML = '<p style="text-align:center;color:#444;grid-column:1/-1;margin-top:40px">Waiting for nodes to connect...</p>';
    }
  } catch(e) {
    document.getElementById('status').textContent = 'Connection error — retrying...';
  }
}

fetchData();
setInterval(fetchData, 3000);
</script>
</body>
</html>
)rawhtml";
  server.send(200, "text/html", html);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Connect to WiFi for web dashboard
  WiFi.mode(WIFI_AP_STA);   // AP+STA mode: WiFi for web, STA for ESP-NOW
  WiFi.begin(ssid, password);

  Serial.print("Connecting to WiFi");
  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 20) {
    delay(500); Serial.print("."); tries++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi connected!");
    Serial.print("Dashboard: http://");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWiFi failed — running without dashboard");
  }

  // ESP-NOW init
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed!");
    return;
  }
  esp_now_register_recv_cb(onReceive);

  // Web server routes
  server.on("/",     handleRoot);
  server.on("/data", handleData);
  server.begin();

  Serial.println("Gateway Ready!");
}

void loop() {
  server.handleClient();
}