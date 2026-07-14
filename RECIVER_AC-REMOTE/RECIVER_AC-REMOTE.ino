/* 
 *  PLEASE DONT DELETE AND EDIT 
 *  Develop by          : Muhammad Zalfa Hidayat
 *  Email               : zalfahidayat13@gmail.com
 *  Github              : https://github.com/jalboo
 *  Project             : Smart Home (AC Remote)
 *  Version             : 1.0
 *  Description         : This code Monitoring and Controling Air Condtioner
 *  Microcontroller     : Wemos Mini ESP8266
 *  Device              : Ir Receiver 
 *                                            
 */
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRutils.h>
#include <ArduinoJson.h>
#include <WiFiManager.h>
#include <DHT.h>

// ==================== KONFIGURASI ====================
const char* GUID        = "XXXXXX";//(UID HARUS SAMA DENGAN TX)
const char* DEVICE_NAME = "SMARTREMOTE-RX-01";

const char* mqtt_server = "XXXXX";
const int   mqtt_port   = XXXXX;
const char* mqtt_user   = "XXXXXXX";
const char* mqtt_pass   = "XXXXXXXXX";
#define LEDWIFI D4
#define DHTPIN D2
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);
String topic_ir;

WiFiClient espClient;
PubSubClient client(espClient);

const uint16_t RECV_PIN = D6;
IRrecv irrecv(RECV_PIN, 1024, 300, true);
decode_results results;

unsigned long lastSendTime = 0;
unsigned long lastProtocolTime = 0;
unsigned long lastReconnectAttempt = 0;

const unsigned long COOLDOWN_MS = 800;
const unsigned long RECONNECT_DELAY = 5000;

bool isCooldown = false;
bool everGotProtocol = false;

float temperature = dht.readTemperature();
float humidity = dht.readHumidity();

String macAddress = "";

void setup_wifi() {
  WiFi.mode(WIFI_STA);
  digitalWrite(LEDWIFI, LOW);
  WiFiManager wm;
  wm.setConfigPortalTimeout(180);
  wm.setAPCallback([](WiFiManager* wm) {
    Serial.println("Config portal aktif");
    digitalWrite(LEDWIFI, LOW);
    Serial.print("SSID portal: ");
    Serial.println(DEVICE_NAME);
    Serial.print("IP portal  : ");
    Serial.println(WiFi.softAPIP());
  });

  bool connected = wm.autoConnect(DEVICE_NAME);

  if (!connected) {
    Serial.println("Koneksi WiFi gagal, restart...");
    digitalWrite(LEDWIFI, LOW);
    delay(3000);
    ESP.restart();
  }

  macAddress = WiFi.macAddress();
  topic_ir = "smart-remote/" + String(GUID);

  Serial.println("WiFi Connected");
  Serial.print("IP        : ");
  Serial.println(WiFi.localIP());
  Serial.print("MAC       : ");
  Serial.println(macAddress);
  Serial.print("GUID      : ");
  Serial.println(GUID);
  Serial.print("Device    : ");
  Serial.println(DEVICE_NAME);
  Serial.print("Topic     : ");
  Serial.println(topic_ir);
}

void reconnect() {
  unsigned long now = millis();
  if (now - lastReconnectAttempt < RECONNECT_DELAY) return;
  lastReconnectAttempt = now;
  if (client.connected()) return;

  Serial.print("Mencoba koneksi MQTT, state=");
  digitalWrite(LEDWIFI, LOW);
  Serial.println(client.state());

  String clientId = "IR_RX_";
  clientId += macAddress;

  if (client.connect(clientId.c_str(), mqtt_user, mqtt_pass)) {
    Serial.println("MQTT Connected");
    Serial.print("Topic     : ");
    digitalWrite(LEDWIFI, HIGH);
    Serial.println(topic_ir);
  } else {
    Serial.print("MQTT Gagal, state=");
    digitalWrite(LEDWIFI, LOW);
    Serial.println(client.state());
  }
}

String buildRawString(decode_results* res) {
  String raw = "";
  for (uint16_t i = 1; i < res->rawlen; i++) {
    uint32_t d = res->rawbuf[i] * kRawTick;
    d = ((d + 50) / 100) * 100;
    if (d < 100) d = 100;
    raw += String(d);
    if (i < res->rawlen - 1) raw += ",";
  }
  return raw;
}

bool isValidRaw(decode_results* res) {
  if (res->rawlen < 10) {
    Serial.print("SKIP - RAW terlalu pendek: ");
    Serial.println(res->rawlen);
    return false;
  }
  for (uint16_t i = 1; i < min((int)res->rawlen, 10); i++) {
    if (res->rawbuf[i] * kRawTick > 1500) return true;
  }
  Serial.print("SKIP - Tidak ada header valid, rawlen=");
  Serial.println(res->rawlen);
  return false;
}

bool isLikelyTailFrame(decode_results* res) {
  if (!everGotProtocol) return false;
  bool recentProtocol = (millis() - lastProtocolTime) < 200;
  bool veryShort = res->rawlen < 8;
  if (recentProtocol && veryShort) {
    Serial.print("SKIP - Tail frame, rawlen=");
    Serial.println(res->rawlen);
    return true;
  }
  return false;
}

void publishPayload(String& payload) {
  Serial.print("Payload length: ");
  Serial.println(payload.length());
  Serial.print("Topic: ");
  Serial.println(topic_ir);

  if (payload.length() > 7000) {
    Serial.println("Payload terlalu besar, field raw dilepas");

    DynamicJsonDocument doc(1024);
    deserializeJson(doc, payload);
    doc.remove("raw");

    String trimmed;
    serializeJson(doc, trimmed);

    bool ok = client.publish(topic_ir.c_str(), trimmed.c_str(), trimmed.length());
    Serial.println(ok ? "Publish OK tanpa raw" : "Publish GAGAL");
    if (ok) {
      lastSendTime = millis();
      isCooldown = true;
    }
    return;
  }

  bool ok = client.publish(topic_ir.c_str(), payload.c_str(), payload.length());
  if (ok) {
    Serial.println("Publish OK");
    lastSendTime = millis();
    isCooldown = true;
  } else {
    Serial.print("Publish GAGAL, state=");
    Serial.println(client.state());
  }
}

void setup() {
  Serial.begin(115200);
  digitalWrite(LEDWIFI, LOW);
  pinMode(LEDWIFI, OUTPUT);
  delay(100);
  setup_wifi();
  dht.begin();
  client.setBufferSize(8192);
  client.setKeepAlive(60);
  client.setSocketTimeout(10);
  client.setServer(mqtt_server, mqtt_port);
  irrecv.enableIRIn();
  Serial.println("IR Receiver Ready");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi putus, restart...");
    delay(1000);
    ESP.restart();
  }

  if (!client.connected()) {
    reconnect();
    return;
  }

  client.loop();

  unsigned long now = millis();

  if (isCooldown && (now - lastSendTime >= COOLDOWN_MS)) {
    isCooldown = false;
    Serial.println("Siap menerima sinyal");
  }

  if (!irrecv.decode(&results)) return;

  if (results.repeat) {
    irrecv.resume();
    return;
  }

  if (isCooldown) {
    Serial.println("SKIP - Cooldown aktif");
    irrecv.resume();
    return;
  }

  Serial.print("Sinyal masuk - decode_type=");
  Serial.print(results.decode_type);
  Serial.print(" rawlen=");
  Serial.println(results.rawlen);

  DynamicJsonDocument doc(8192);
  String rawStr = buildRawString(&results);

  doc["guid"] = GUID;
  doc["mac"] = macAddress;
  doc["deviceName"] = DEVICE_NAME;
  
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();
  temperature = round(temperature * 100) / 100.0;
  humidity = round(humidity * 100) / 100.0;
  if (!isnan(temperature))
    doc["temperature"] = temperature;
  if (!isnan(humidity))
    doc["humidity"] = humidity;

  if (results.decode_type != UNKNOWN) {

    String protocol = typeToString(results.decode_type);
    String code;
    if (results.bits > 32)
      code = uint64ToString(results.value, 16);
    else
      code = String((uint32_t)results.value, HEX);

    doc["protocol"] = protocol;
    doc["code"] = code;
    doc["bits"] = results.bits;
    doc["raw"] = rawStr;

    everGotProtocol = true;
    lastProtocolTime = millis();

    Serial.print("Protokol   : ");
    Serial.println(protocol);
    Serial.print("Code       : ");
    Serial.println(code);
    Serial.print("Bits       : ");
    Serial.println(results.bits);
    Serial.print("Suhu      : ");
    Serial.println(temperature);
    Serial.print("Humidity  : ");
    Serial.println(humidity);

  } else {

    Serial.print("UNKNOWN - rawlen=");
    Serial.println(results.rawlen);

    if (isLikelyTailFrame(&results)) {
      irrecv.resume();
      return;
    }

    if (!isValidRaw(&results)) {
      irrecv.resume();
      return;
    }

    doc["raw"] = rawStr;

    Serial.print("Dikirim sebagai RAW, panjang=");
    Serial.println(results.rawlen);
  }

  String payload;
  payload.reserve(8192);
  serializeJson(doc, payload);

  publishPayload(payload);
  irrecv.resume();
}