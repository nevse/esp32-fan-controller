#include <Arduino.h>
#include <WiFi.h>

#include "secrets.h"

const char *ssid = WIFI_SSID;
const char *password = WIFI_PASSWORD;

const int LED_BUILTIN = 2;

// вентилятор через MOSFET-плату
const int FAN_PIN = 5; // GPIO, который идёт на вход "SIGNAL"
const int FAN_PWM_CHANNEL = 0;
const int FAN_PWM_FREQ = 17000;
const int FAN_PWM_RES = 8; // 0..255

WiFiServer server(80);

int fanDuty = 0;

void setFan(int duty)
{
  if (duty < 0)
    duty = 0;
  if (duty > 255)
    duty = 255;

  // если вент стоял и мы его запускаем — дадим пинок
  if (fanDuty == 0 && duty > 0)
  {
    ledcWrite(FAN_PWM_CHANNEL, 255);
    delay(80);
  }

  fanDuty = duty;
  ledcWrite(FAN_PWM_CHANNEL, fanDuty);
  Serial.print("Fan set to: ");
  Serial.println(fanDuty);
}

void sendMainPage(WiFiClient &client)
{
  client.println("HTTP/1.1 200 OK");
  client.println("Content-type:text/html; charset=utf-8");
  client.println("Connection: close");
  client.println();
  client.println(R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>ESP32 Fan</title>
  <style>
    body { font-family: sans-serif; max-width: 360px; margin: 20px auto; }
    h2 { margin-bottom: 10px; }
    #val { font-weight: bold; }
    input[type=range] { width: 100%; }
    .btns a { margin-right: 5px; display: inline-block; margin-top: 10px; }
  </style>
</head>
<body>
  <h2>ESP32 Fan control</h2>
  <p>Speed: <span id="val">0</span> / 255</p>
  <input type="range" id="fan" min="0" max="255" value="0">
  <div class="btns">
    <button onclick="setFan(0)">OFF</button>
    <button onclick="setFan(80)">LOW</button>
    <button onclick="setFan(150)">MED</button>
    <button onclick="setFan(255)">FULL</button>
  </div>
  <script>
    const slider = document.getElementById('fan');
    const valSpan = document.getElementById('val');

    function setFan(v) {
      slider.value = v;
      valSpan.textContent = v;
      fetch('/set?fan=' + v).catch(e => console.log(e));
    }

    slider.addEventListener('input', e => {
      const v = e.target.value;
      valSpan.textContent = v;
      fetch('/set?fan=' + v).catch(e => console.log(e));
    });

    // установить текущее значение с сервера
    fetch('/curr')
      .then(r => r.text())
      .then(t => {
        const v = parseInt(t);
        if (!isNaN(v)) {
          slider.value = v;
          valSpan.textContent = v;
        }
      });
  </script>
</body>
</html>
  )rawliteral");
}

void setup()
{
  Serial.begin(115200);
  delay(500);

  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  ledcSetup(FAN_PWM_CHANNEL, FAN_PWM_FREQ, FAN_PWM_RES);
  ledcAttachPin(FAN_PIN, FAN_PWM_CHANNEL);
  setFan(0);

  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi connected.");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  server.begin();
  Serial.println("HTTP server started");
}

void loop()
{
  WiFiClient client = server.available();
  if (!client)
    return;

  Serial.println("New client");
  String req = "";
  unsigned long start = millis();

  // читаем запрос (простая реализация)
  while (client.connected() && millis() - start < 2000)
  {
    if (client.available())
    {
      char c = client.read();
      req += c;
      if (c == '\n')
      {
        // первая строка есть, можно разбирать
        if (req.startsWith("GET / "))
        {
          sendMainPage(client);
        }
        else if (req.startsWith("GET /set?fan="))
        {
          // GET /set?fan=123
          int startPos = String("GET /set?fan=").length();
          int endPos = req.indexOf(' ', startPos);
          String val = req.substring(startPos, endPos);
          int duty = val.toInt();
          setFan(duty);

          client.println("HTTP/1.1 200 OK");
          client.println("Content-type:text/plain");
          client.println("Connection: close");
          client.println();
          client.println("OK");
        }
        else if (req.startsWith("GET /curr"))
        {
          client.println("HTTP/1.1 200 OK");
          client.println("Content-type:text/plain");
          client.println("Connection: close");
          client.println();
          client.println(fanDuty);
        }
        else
        {
          client.println("HTTP/1.1 404 Not Found");
          client.println("Connection: close");
          client.println();
        }
        break;
      }
    }
  }

  client.stop();
  Serial.println("Client disconnected");
}