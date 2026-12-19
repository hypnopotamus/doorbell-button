#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <time.h>

#if defined(__has_include)
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#endif

#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif

#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif

namespace
{
  constexpr uint8_t BUTTON_PIN = 13;
  constexpr unsigned long SEND_INTERVAL_MS = 250;
  constexpr unsigned long RECONNECT_INTERVAL_MS = 5000;
  constexpr time_t VALID_EPOCH = 1700000000;

  WiFiClient networkClient;
  PubSubClient mqttClient(networkClient);
  unsigned long lastSend = 0;
  unsigned long lastReconnectAttempt = 0;
  bool wifiConnectedLogged = false;

  void startWifi()
  {
    if (WIFI_SSID[0] == '\0')
    {
      Serial.println("Set WIFI_SSID and WIFI_PASSWORD in include/secrets.h.");
      return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  }

  void maintainConnections(unsigned long now)
  {
    if (WIFI_SSID[0] == '\0' || now - lastReconnectAttempt < RECONNECT_INTERVAL_MS)
    {
      return;
    }
    lastReconnectAttempt = now;

    if (WiFi.status() != WL_CONNECTED)
    {
      wifiConnectedLogged = false;
      Serial.printf("Wi-Fi not connected (status=%d); retrying.\n", WiFi.status());
      WiFi.reconnect();
      return;
    }

    if (!wifiConnectedLogged)
    {
      Serial.print("Wi-Fi connected, IP: ");
      Serial.println(WiFi.localIP());
      wifiConnectedLogged = true;
    }

    if (!mqttClient.connected())
    {
      if (!mqttClient.connect("doorbell-button"))
      {
        Serial.printf("MQTT connection failed, state=%d\n", mqttClient.state());
      }
    }
  }

  bool publishRing()
  {
    if (!mqttClient.connected())
    {
      Serial.println("not connected");
      return false;
    }

    const time_t utcNow = time(nullptr);
    if (utcNow < VALID_EPOCH)
    {
      Serial.println("UTC time is not synchronized; skipping ring message.");
      return false;
    }

    struct tm utc;
    if (gmtime_r(&utcNow, &utc) == nullptr)
    {
      Serial.println("Could not format UTC time; skipping ring message.");
      return false;
    }

    char payload[96];
    if (strftime(payload, sizeof(payload), "{\"location\":\"front door\",\"time\":\"%Y-%m-%dT%H:%M:%SZ\"}", &utc) == 0)
    {
      Serial.println("UTC payload was too large; skipping ring message.");
      return false;
    }

    if (!mqttClient.publish("ring", payload))
    {
      Serial.println("MQTT ring publish failed.");
      return false;
    }

    Serial.println("MQTT ring publish succeeded.");
    return true;
  }
}

void setup()
{
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  mqttClient.setServer("doorbell.mynetworksettings.com", 1883);
  mqttClient.setSocketTimeout(1);
  startWifi();
}

void loop()
{
  const unsigned long now = millis();

  maintainConnections(now);
  mqttClient.loop();

  if (digitalRead(BUTTON_PIN) == LOW && now - lastSend >= SEND_INTERVAL_MS)
  {
    if (publishRing())
    {
      lastSend = now;
    }
  }

  delay(1);
}
