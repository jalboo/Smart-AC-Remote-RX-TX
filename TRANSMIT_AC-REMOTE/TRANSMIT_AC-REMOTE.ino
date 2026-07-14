/* 
 *  PLEASE DONT DELETE AND EDIT 
 *  Develop by          : Muhammad Zalfa Hidayat
 *  Email               : zalfahidayat13@gmail.com
 *  Github              : https://github.com/jalboo
 *  Project             : Smart Home (AC Remote)
 *  Version             : 1.0
 *  Description         : This code Monitoring and Controling Air Condtioner
 *  Microcontroller     : Wemos Mini ESP8266
 *  Device              : Ir Transmitter
 *                                            
 */
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <ArduinoJson.h>
#include <WiFiManager.h>
#include <DHT.h>

// ==================== KONFIGURASI ====================
const char* GUID        = "XXXXXX";//(UID HARUS SAMA DENGAN RX)
const char* DEVICE_NAME = "SMARTREMOTE-TX-01";

const char* mqtt_server = "XXXXX";
const int   mqtt_port   = XXXXX;
const char* mqtt_user   = "XXXXXXX";
const char* mqtt_pass   = "XXXXXXXXX";

#define LEDWIFI D7
#define DHTPIN D4
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);
String topic_ir;

WiFiClient   espClient;
PubSubClient client(espClient);

const uint16_t IR_PIN = D5;
IRsend irsend(IR_PIN);

const int MAX_RAW = 600;
uint16_t rawData[MAX_RAW];

float temperature = dht.readTemperature();
float humidity    = dht.readHumidity();

String macAddress = "";

void setup_wifi() {
  WiFi.mode(WIFI_STA);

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
  topic_ir   = "smart-remote/" + String(GUID);

  Serial.println("WiFi Connected");
  Serial.print("IP        : "); Serial.println(WiFi.localIP());
  Serial.print("MAC       : "); Serial.println(macAddress);
  Serial.print("GUID      : "); Serial.println(GUID);
  Serial.print("Device    : "); Serial.println(DEVICE_NAME);
  Serial.print("Topic     : "); Serial.println(topic_ir);
}

void sendRawFromString(String data) {
  if (data.length() == 0) {
    Serial.println("RAW data kosong, batal kirim");
    return;
  }

  int index = 0;
  char* buffer = new char[data.length() + 1];
  data.toCharArray(buffer, data.length() + 1);

  char* token = strtok(buffer, ",");
  while (token != NULL && index < MAX_RAW) {
    unsigned long val = strtoul(token, NULL, 10);
    if (val > 65535) val = 65535;
    rawData[index++] = (uint16_t)val;
    token = strtok(NULL, ",");
  }
  delete[] buffer;

  if (index < 3) {
    Serial.println("RAW terlalu pendek, batal kirim");
    return;
  }

  Serial.print("Mengirim RAW, jumlah elemen: ");
  Serial.println(index);
  irsend.sendRaw(rawData, index, 38);
  Serial.println("RAW terkirim");
}

bool sendByProtocol(String protocol, uint64_t code, int bits) {
  if      (protocol == "NEC")        { irsend.sendNEC(code, bits);               }
  else if (protocol == "SONY")       { irsend.sendSony(code, bits);              }
  else if (protocol == "SAMSUNG")    { irsend.sendSAMSUNG(code, bits);           }
  else if (protocol == "SAMSUNG36")  { irsend.sendSamsung36(code, bits);         }
  else if (protocol == "MIDEA")      { irsend.sendMidea(code, bits);             }
  else if (protocol == "MIDEA24")    { irsend.sendMidea24(code, bits);           }
  else if (protocol == "LG")         { irsend.sendLG(code, bits);                }
  else if (protocol == "LG2")        { irsend.sendLG2(code, bits);               }
  else if (protocol == "PANASONIC")  { irsend.sendPanasonic(0x4004, code);       }
  else if (protocol == "JVC")        { irsend.sendJVC(code, bits);               }
  else if (protocol == "SHARP")      { irsend.sendSharp(code >> 8, code & 0xFF); }
  else if (protocol == "DENON")      { irsend.sendDenon(code, bits);             }
  else if (protocol == "RC5")        { irsend.sendRC5(code, bits);               }
  else if (protocol == "RC6")        { irsend.sendRC6(code, bits);               }
  else if (protocol == "COOLIX")     { irsend.sendCOOLIX(code, bits);            }
  else if (protocol == "NIKAI")      { irsend.sendNikai(code, bits);             }
  else if (protocol == "DAIKIN64")   { irsend.sendDaikin64(code, bits);          }
  else if (protocol == "MITSUBISHI") { irsend.sendMitsubishi(code, bits);        }
  else if (protocol == "WHYNTER")    { irsend.sendWhynter(code, bits);           }
  else if (protocol == "DISH")       { irsend.sendDISH(code, bits);              }
  else if (protocol == "RC5X")       { irsend.sendRC5(code, bits);               }
  else { return false; }
  return true;
}

void callback(char* topic, byte* payload, unsigned int length) {

  Serial.print("Panjang data diterima: ");
  Serial.println(length);

  DynamicJsonDocument doc(8192);
  DeserializationError err = deserializeJson(doc, payload, length);

  if (err) {
    Serial.print("JSON parse gagal: ");
    Serial.println(err.c_str());
    return;
  }

  Serial.print("Dari device : "); Serial.println(doc["deviceName"] | "tidak ada");
  Serial.print("GUID        : "); Serial.println(doc["guid"]       | "tidak ada");
  Serial.print("MAC         : "); Serial.println(doc["mac"]        | "tidak ada");

  String protocol = doc["protocol"] | "";
  String rawStr   = doc["raw"]      | "";

  if (protocol.length() > 0) {

    String codeStr = doc["code"] | "";
    int    bits    = doc["bits"] | 0;

    if (codeStr.length() == 0 || bits == 0) {
      Serial.println("Field protocol tidak lengkap");
      Serial.print("  code="); Serial.println(codeStr);
      Serial.print("  bits="); Serial.println(bits);
      return;
    }

    uint64_t code = strtoull(codeStr.c_str(), NULL, 16);

    Serial.print("Protokol   : "); Serial.println(protocol);
    Serial.print("Code       : "); Serial.println(codeStr);
    Serial.print("Bits       : "); Serial.println(bits);
    Serial.print("RAW ada    : "); Serial.println(rawStr.length() > 0 ? "Ya" : "Tidak");

    bool sent = sendByProtocol(protocol, code, bits);

    if (sent) {
      Serial.println("IR terkirim via protokol: " + protocol);
      return;
    }

    Serial.println("Protokol tidak terdaftar, mencoba fallback RAW");

    if (rawStr.length() > 0) {
      sendRawFromString(rawStr);
      return;
    }

    if (bits > 0 && code > 0) {
      Serial.println("Fallback ke NEC");
      irsend.sendNEC(code, bits);
      Serial.println("IR terkirim via NEC fallback");
      return;
    }

    Serial.println("Semua metode gagal, sinyal tidak terkirim");
    return;
  }

  if (rawStr.length() > 0) {
    Serial.println("Tidak ada protokol, kirim via RAW");
    sendRawFromString(rawStr);
    return;
  }

  Serial.println("Tidak ada protocol maupun raw, sinyal tidak terkirim");
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Connecting MQTT...");

    String clientId = "IR_TX_";
    clientId += macAddress;

    if (client.connect(clientId.c_str(), mqtt_user, mqtt_pass)) {
      Serial.println("Connected");
      digitalWrite(LEDWIFI, HIGH);
      client.subscribe(topic_ir.c_str());
      Serial.print("Subscribe topic: ");
      Serial.println(topic_ir);
    } else {
      Serial.print("Failed rc=");
      digitalWrite(LEDWIFI, LOW);
      Serial.println(client.state());
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  digitalWrite(LEDWIFI, LOW);
  pinMode (LEDWIFI, OUTPUT);
  delay(100);
  setup_wifi();
  irsend.begin();
  dht.begin();
  client.setBufferSize(8192);
  client.setKeepAlive(60);
  client.setSocketTimeout(10);
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
  Serial.println("IR Transmitter Ready");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi putus, restart...");
    delay(1000);
    ESP.restart();
  }

  if (!client.connected()) reconnect();
  client.loop();
}
