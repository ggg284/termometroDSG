#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Wire.h>
#include <Adafruit_MLX90614.h>

// ===== AP (Punto de Acceso) =====
const char* AP_SSID = "TermometroESP";
const char* AP_PASS = "12345678";
IPAddress AP_IP(192,168,4,1);
IPAddress AP_GW(192,168,4,1);
IPAddress AP_MASK(255,255,255,0);

#define ONE_WIRE_BUS D4    
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

Adafruit_MLX90614 mlx;
bool mlxReady = false;

#define BUZZER_PIN D8
#define LED_ROJO   D3
#define LED_VERDE  D6

ESP8266WebServer server(80);

float tempUmbral = 30.0;
bool  activarPorAlta = true;   // true = alarma por alta temperatura

float t_ds_valid      = NAN;   // DS18B20
float t_mlx_obj_valid = NAN;   // MLX OBJ

//Establecemos un rango de -50 a 200 ºC para evitar los datos erroneos que tomas los sensores (-127ºC y 1037ºC respectivamente)
const float T_MIN = -50.0f;
const float T_MAX = 200.0f;

unsigned long lastTempRead = 0;
const unsigned long TEMP_READ_INTERVAL = 1000;  // 1 s

void handleRoot();
void handleSet();
void handleStatus();
String generateHTML();

inline bool validDS(float t) {
  if (t <= -126.5f) return false;                 
  return (t >= T_MIN && t <= T_MAX);
}
inline bool validMLX(float t) {
  if (fabs(t - 1037.45f) < 0.01f) return false;  
  return (t >= T_MIN && t <= T_MAX);
}

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("===== TERMÓMETRO =====");

  sensors.begin();
  Wire.begin(D2, D1);              
  mlxReady = mlx.begin();
  Serial.println(mlxReady ? "MLX90614: OK" : "MLX90614: NO DETECTADO");

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_ROJO, OUTPUT);
  pinMode(LED_VERDE, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_ROJO, LOW);
  digitalWrite(LED_VERDE, LOW);

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_IP, AP_GW, AP_MASK);
  bool ap_ok = WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("AP %s: %s\n", AP_SSID, ap_ok ? "INICIADO" : "FALLO");
  Serial.print("IP AP: "); Serial.println(WiFi.softAPIP());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/set", HTTP_GET, handleSet);
  server.on("/status", HTTP_GET, handleStatus);
  server.begin();
  Serial.println("Servidor web en puerto 80 listo.");
}

void loop() {
  server.handleClient();

  unsigned long now = millis();
  if (now - lastTempRead >= TEMP_READ_INTERVAL) {
    lastTempRead = now;

    // DS18B20
    sensors.requestTemperatures();
    float t_ds_raw = sensors.getTempCByIndex(0);

    // MLX90614
    float t_mlx_obj_raw = NAN;
    if (mlxReady) {
      t_mlx_obj_raw = mlx.readObjectTempC();
    }

    bool ds_ok  = validDS(t_ds_raw);
    bool mlx_ok = mlxReady && validMLX(t_mlx_obj_raw);

    if (ds_ok && mlx_ok) {
      t_ds_valid      = t_ds_raw;
      t_mlx_obj_valid = t_mlx_obj_raw;
      Serial.print("OK -> DS: "); Serial.print(t_ds_valid);
      Serial.print(" °C | MLX Obj: "); Serial.print(t_mlx_obj_valid);
      Serial.println(" °C");
    } 
    else {
      Serial.print("INV -> DS_raw: "); Serial.print(t_ds_raw);
      Serial.print(" | MLX_obj_raw: "); Serial.println(t_mlx_obj_raw);
    }
  }

  bool activarAlarma = false;
  if (!isnan(t_ds_valid) && !isnan(t_mlx_obj_valid)) {
    if (activarPorAlta) {
      if (t_ds_valid >= tempUmbral || t_mlx_obj_valid >= tempUmbral) activarAlarma = true;
    } 
    else {
      if (t_ds_valid <= tempUmbral || t_mlx_obj_valid <= tempUmbral) activarAlarma = true;
    }
  } 
  else {
    activarAlarma = false; 
  }
  if (activarAlarma) {
    digitalWrite(BUZZER_PIN, HIGH);
    digitalWrite(LED_VERDE, LOW);
    digitalWrite(LED_ROJO, HIGH); delay(500);
    digitalWrite(LED_ROJO, LOW);  delay(500);
  } 
  else {
    digitalWrite(BUZZER_PIN, LOW);
    digitalWrite(LED_ROJO, LOW);
    digitalWrite(LED_VERDE, HIGH);
  }
}

// ======== HTML ======== Creado por ChatGPT
String generateHTML() {
  String html = "<!doctype html><html><head><meta charset='utf-8'><title>Termómetro de Diego</title>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<style>body{font-family:Arial;margin:20px;background:#f7f9fc;color:#111}"
          "h2{color:#003366}p{font-size:16px}input,button{font-size:16px}"
          "hr{margin:20px 0}code{background:#eef;padding:2px 4px;border-radius:4px}</style>";
  html += "<script>";
  html += "function fmt(v){return (v===null)?'--':(v.toFixed(2)+' °C');}";
  html += "function actualizar(){fetch('/status').then(r=>r.json()).then(d=>{";
  html += "document.getElementById('temp_ds').innerText=fmt(d.ds18b20);";
  html += "document.getElementById('temp_mlx_obj').innerText=fmt(d.mlx_obj);";
  html += "document.getElementById('umbral').innerText=d.umbral.toFixed(2)+' °C';";
  html += "document.getElementById('modo').innerText=(d.modo=='ALTA'?'ALTA (pitar si >= umbral)':'BAJA (pitar si <= umbral)');";
  html += "document.getElementById('estado').innerText=(d.alerta?'⚠️ ALERTA':'✅ NORMAL');";
  html += "});}";
  html += "setInterval(actualizar,2000);window.onload=actualizar;";
  html += "</script></head><body>";

  html += "<h2>Termómetro de Diego</h2>";
  html += "<p><b>DS18B20:</b> <span id='temp_ds'>--</span></p>";
  html += "<p><b>MLX Obj:</b> <span id='temp_mlx_obj'>--</span></p>";
  html += "<p><b>Umbral:</b> <span id='umbral'>--</span></p>";
  html += "<p><b>Modo:</b> <span id='modo'>--</span></p>";
  html += "<p><b>Estado alarma:</b> <span id='estado'>--</span></p>";
  html += "<hr>";

  html += "<form action='/set' method='get'>"
          "<label>Umbral (°C): <input type='number' name='threshold' step='0.1' required></label><br><br>"
          "<label>Modo: </label>"
          "<label><input type='radio' name='mode' value='alta' checked> ALTA</label>"
          "<label><input type='radio' name='mode' value='baja'> BAJA</label><br><br>"
          "<input type='submit' value='Establecer'>"
          "</form>";

  html += "</body></html>";
  return html;
}

// ======== HANDLERS ========
void handleRoot() {
  server.send(200, "text/html", generateHTML());
}

void handleSet() {
  if (server.hasArg("threshold")) {
    tempUmbral = server.arg("threshold").toFloat();
  }
  if (server.hasArg("mode")) {
    String modo = server.arg("mode");
    modo.toLowerCase();
    activarPorAlta = (modo == "alta");
  }

  Serial.print("Config web → Umbral: ");
  Serial.print(tempUmbral);
  Serial.print(" °C | Modo: ");
  Serial.println(activarPorAlta ? "ALTA" : "BAJA");

  server.sendHeader("Location", "/");
  server.send(303);
}

void handleStatus() {
  // Alerta solo si hay datos válidos (ambos) y se incumple umbral
  bool tieneAmbos = (!isnan(t_ds_valid) && !isnan(t_mlx_obj_valid));
  bool alerta = false;
  if (tieneAmbos) {
    if (activarPorAlta) alerta = (t_ds_valid >= tempUmbral) || (t_mlx_obj_valid >= tempUmbral);
    else                alerta = (t_ds_valid <= tempUmbral) || (t_mlx_obj_valid <= tempUmbral);
  }

  // JSON: null cuando no hay dato válido (para que el front muestre "--")
  String json = "{";
  if (isnan(t_ds_valid))       json += "\"ds18b20\":null,"; else json += "\"ds18b20\":" + String(t_ds_valid, 2) + ",";
  if (isnan(t_mlx_obj_valid))  json += "\"mlx_obj\":null,"; else json += "\"mlx_obj\":" + String(t_mlx_obj_valid, 2) + ",";
  json += "\"umbral\":" + String(tempUmbral, 2) + ",";
  json += "\"modo\":\"" + String(activarPorAlta ? "ALTA" : "BAJA") + "\",";
  json += "\"alerta\":" + String(alerta ? "true" : "false");
  json += "}";
  server.send(200, "application/json", json);
}
