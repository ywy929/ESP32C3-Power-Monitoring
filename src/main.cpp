#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "time.h"
#include "FS.h"
#include "SPIFFS.h"
#include <Update.h>

// ssid and password for first time setup only
const char *ssid = "";
const char *password = "";

const char *MQTTTopic = "mqtt/AC_Monitoring";

const char *mqttServer = "101.99.74.167";
const int mqttPort = 1883;
const char *mqttUser = "master";
const char *mqttPassword = "";
const char *SubscribedMQTTWIFITopic = "mqtt/AC_Monitoring_SetWIFI";
const char *SubscribedMQTTOTATopic = "mqtt/AC_Monitoring_OTA";
int constantSendInterval = 20000;
int checkACInterval = 5000;
String SPIFFSssid = "";
String SPIFFSpw = "";

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);
String MAC_ADDRESS = WiFi.macAddress();

#define INPUT_PIN 10
long MQTTstartMillis;
long WIFIstartMillis;
long lastSentMillis;
bool firstTimeSend = true;
int lastStatus = 1;
String previousStatuses = "0000000000";

char receivedssid[128];
char receivedpw[128];

// Initialize SPIFFS
void initSPIFFS()
{
  if (!SPIFFS.begin(true))
  {
    Serial.println("An error has occurred while mounting SPIFFS");
  }
  Serial.println("SPIFFS mounted successfully");
}

// File paths to save input values permanently
const char *ssidPath = "/ssid.txt";
const char *passPath = "/pass.txt";

// Write file to SPIFFS
void writeFile(fs::FS &fs, const char *path, const char *message)
{
  Serial.printf("Writing file: %s\r\n", path);

  File file = fs.open(path, FILE_WRITE);
  if (!file)
  {
    Serial.println("- failed to open file for writing");
    return;
  }
  if (file.print(message))
  {
    Serial.println("- file written");
  }
  else
  {
    Serial.println("- write failed");
  }
}
// Read File from SPIFFS
String readFile(fs::FS &fs, const char *path)
{
  Serial.printf("Reading file: %s\r\n", path);

  File file = fs.open(path);

  if (!file || file.isDirectory())
  {
    Serial.println("- failed to open file for reading");
    return String();
  }

  String fileContent;
  while (file.available())
  {
    fileContent = file.readStringUntil('\n');
    break;
  }
  return fileContent;
}

int contentLength = 0;
bool isValidContentType = false;

String getHeaderValue(String header, String headerName)
{
  return header.substring(strlen(headerName.c_str()));
}

String getBinName(String url)
{
  int index = 0;

  // Search for last /
  for (int i = 0; i < url.length(); i++)
  {
    if (url[i] == '/')
    {
      index = i;
    }
  }

  String binName = "";

  // Create binName
  for (int i = index; i < url.length(); i++)
  {
    binName += url[i];
  }

  return binName;
}

String getHostName(String url)
{
  int index = 0;

  // Search for last /
  for (int i = 0; i < url.length(); i++)
  {
    if (url[i] == '/')
    {
      index = i;
    }
  }

  String hostName = "";

  // Create binName
  for (int i = 0; i < index; i++)
  {
    hostName += url[i];
  }

  return hostName;
}



// variables for getting ntp time
const long gmtOffset_sec = 28800;
const int daylightOffset_sec = 0;
const char *ntpServer = "pool.ntp.org";
char currentTime[100];
void getLocalTime()
{
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo))
  {
    Serial.println("Failed to obtain time, retrying..");
    // Setup NTP again
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
    strftime(currentTime, 100, "%Y-%m-%d %H:%M:%S", &timeinfo);
    return;
  }
  else
  {
    strftime(currentTime, 100, "%Y-%m-%d %H:%M:%S", &timeinfo);
    Serial.println(currentTime);
  }
}

void OTAUpdate(String url, int port)
{
  String bin = getBinName(url);
  String host = getHostName(url);

  Serial.println("Connecting to: " + host);
  if (wifiClient.connect(host.c_str(), port))
  {
    // Connection Succeed.
    // Fecthing the bin
    Serial.println("Fetching Bin: " + bin);

    // Get the contents of the bin file
    wifiClient.print(String("GET ") + bin + " HTTP/1.1\r\n" +
                     "Host: " + host + "\r\n" +
                     "Cache-Control: no-cache\r\n" +
                     "Connection: close\r\n\r\n");

    unsigned long timeout = millis();

    while (wifiClient.available() == 0)
    {
      if (millis() - timeout > 5000)
      {
        Serial.println("wifiClient Timeout !");
        wifiClient.stop();
        return;
      }
    }
    while (wifiClient.available())
    {
      // read line till /n
      String line = wifiClient.readStringUntil('\n');
      // remove space, to check if the line is end of headers
      line.trim();

      // if the the line is empty,
      // this is end of headers
      // break the while and feed the
      // remaining `wifiClient` to the
      // Update.writeStream();
      if (!line.length())
      {
        // headers ended
        break; // and get the OTA started
      }

      // Check if the HTTP Response is 200
      // else break and Exit Update
      if (line.startsWith("HTTP/1.1"))
      {
        if (line.indexOf("200") < 0)
        {
          Serial.println("Got a non 200 status code from server. Exiting OTA Update.");
          Serial.println(line);
          break;
        }
      }

      // extract headers here
      // Start with content length
      if (line.startsWith("Content-Length: "))
      {
        contentLength = atoi((getHeaderValue(line, "Content-Length: ")).c_str());
        Serial.println("Got " + String(contentLength) + " bytes from server");
      }

      // Next, the content type
      if (line.startsWith("Content-Type: "))
      {
        String contentType = getHeaderValue(line, "Content-Type: ");
        Serial.println("Got " + contentType + " payload.");
        if (contentType == "application/octet-stream")
        {
          isValidContentType = true;
        }
      }
    }
  }
  else
  {
    // Connect to S3 failed
    // May be try?
    // Probably a choppy network?
    Serial.println("Connection to " + host + " failed. Please check your setup");
    // retry??
  }

  // Check what is the contentLength and if content type is `application/octet-stream`
  Serial.println("contentLength : " + String(contentLength) + ", isValidContentType : " + String(isValidContentType));

  // check contentLength and content type
  if (contentLength && isValidContentType)
  {
    // Check if there is enough to OTA Update
    bool canBegin = Update.begin(contentLength);
    if (canBegin)
    {
      Serial.println("Begin OTA. This may take 2 - 5 mins to complete. Things might be quite for a while.. Patience!");
      size_t written = Update.writeStream(wifiClient);

      if (written == contentLength)
      {
        Serial.println("Written : " + String(written) + " successfully");
      }
      else
      {
        Serial.println("Written only : " + String(written) + "/" + String(contentLength) + ". Retry?");
        // retry??
      }

      if (Update.end())
      {
        Serial.println("OTA done!");
        if (Update.isFinished())
        {
          Serial.println("Update successfully completed. Rebooting.");
          // send mqtt to show update completed
          char mqttBuffer[216];
          StaticJsonDocument<216> mqttJsonBuffer;
          mqttJsonBuffer["command"] = "update";
          getLocalTime();
          mqttJsonBuffer["time"] = currentTime;
          mqttJsonBuffer["MAC_id"] = MAC_ADDRESS;
          mqttJsonBuffer["state"] = "SUCCESS";
          size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
          mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
          ESP.restart();
        }
        else
        {
          char mqttBuffer[216];
          StaticJsonDocument<216> mqttJsonBuffer;
          mqttJsonBuffer["command"] = "update";
          getLocalTime();
          mqttJsonBuffer["time"] = currentTime;
          mqttJsonBuffer["MAC_id"] = MAC_ADDRESS;
          mqttJsonBuffer["state"] = "FAIL";
          size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
          mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
          Serial.println("Update not finished? Something went wrong!");
        }
      }
      else
      {
        char mqttBuffer[216];
        StaticJsonDocument<216> mqttJsonBuffer;
        mqttJsonBuffer["command"] = "update";
        getLocalTime();
        mqttJsonBuffer["time"] = currentTime;
        mqttJsonBuffer["MAC_id"] = MAC_ADDRESS;
        mqttJsonBuffer["state"] = "FAIL";
        size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
        mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
        Serial.println("Error Occurred. Error #: " + String(Update.getError()));
      }
    }
    else
    {
      // not enough space to begin OTA
      // Understand the partitions and
      // space availability
      char mqttBuffer[216];
      StaticJsonDocument<216> mqttJsonBuffer;
      mqttJsonBuffer["command"] = "update";
      getLocalTime();
      mqttJsonBuffer["time"] = currentTime;
      mqttJsonBuffer["MAC_id"] = MAC_ADDRESS;
      mqttJsonBuffer["state"] = "FAIL";
      size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
      mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
      Serial.println("Not enough space to begin OTA");
      wifiClient.flush();
    }
  }
  else
  {
    Serial.println("There was no content in the response");
    wifiClient.flush();
  }
}

void callback(char *topic, byte *payload, unsigned int length)
{
  if (strcmp(topic, SubscribedMQTTWIFITopic) == 0)
  {
    // whatever you want for this topic
    Serial.print("Callback - ");
    Serial.print("Message:");
    char receivedData;
    StaticJsonDocument<256> incomingMessage;
    deserializeJson(incomingMessage, payload, length);
    strlcpy(receivedssid, incomingMessage["ssid"] | "default", sizeof(receivedssid));
    strlcpy(receivedpw, incomingMessage["pw"] | "default", sizeof(receivedpw));
    WiFi.disconnect();
    WiFi.begin(receivedssid, receivedpw);
    int try_count = 0;
    while (WiFi.status() != WL_CONNECTED)
    {
      try_count += 1;
      if (try_count >= 20)
      {
        break;
      }
      delay(1000);
      Serial.println(receivedssid);
      Serial.println(receivedpw);
      Serial.println("Connecting to WiFi with new SSID and PW..");
    }
    if (try_count >= 20)
    {
      WiFi.disconnect();
      Serial.println("Unable to connect with new credentials, revert to previous SSID and PW..");
      WiFi.begin(SPIFFSssid.c_str(), SPIFFSpw.c_str());
      while (WiFi.status() != WL_CONNECTED)
      {
        delay(500);
        Serial.println("Connecting to WiFi with old ssid and pw..");
        Serial.println(SPIFFSssid.c_str());
        Serial.println(SPIFFSpw.c_str());
      }
      Serial.println("Connected to the WiFi network");
    }
    else
    {
      Serial.println("Connected with new SSID and PW, overwriting SPIFFS");
      writeFile(SPIFFS, ssidPath, receivedssid);
      writeFile(SPIFFS, passPath, receivedpw);
    }
  }

  if (strcmp(topic, SubscribedMQTTOTATopic) == 0)
  {
    payload[length] = '\0';
    String _message = String((char *)payload);
    if (_message.startsWith("https://"))
    {
      _message.replace("https://", "");
    }
    if (_message.startsWith("http://"))
    {
      _message.replace("http://", "");
    }
    OTAUpdate(_message, 80);
  }
}

void setup()
{
  Serial.begin(9600);
  pinMode(INPUT_PIN, INPUT_PULLUP);

  initSPIFFS();
  // if WIFI id and pass already exist in SPIFF, use value in SPIFF, else use predefined
  if (SPIFFS.exists(ssidPath) == 0)
  {
    writeFile(SPIFFS, ssidPath, ssid);
    SPIFFSssid = ssid;
  }
  else
  {
    SPIFFSssid = readFile(SPIFFS, ssidPath);
  }
  if (SPIFFS.exists(passPath) == 0)
  {
    writeFile(SPIFFS, passPath, password);
    SPIFFSpw = password;
  }
  else
  {
    SPIFFSpw = readFile(SPIFFS, passPath);
  }

  // Connect to WIFI
  WiFi.begin(SPIFFSssid.c_str(), SPIFFSpw.c_str());
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.println("Connecting to WiFi..");
    Serial.println(SPIFFSssid.c_str());
    Serial.println(SPIFFSpw.c_str());
  }
  Serial.println("Connected to the WiFi network");

  // Setup NTP
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  // Setup MQTT
  mqttClient.setServer(mqttServer, mqttPort);
  // Set the MQTT callback function
  mqttClient.setCallback(callback);
  // Connect to MQTT
  while (!mqttClient.connected())
  {
    Serial.println("Connecting to MQTT...");

    if (mqttClient.connect("ESP32Client", mqttUser, mqttPassword))
    {
      Serial.println("MQTT connected");
    }
    else
    {
      Serial.print("MQTT failed with state ");
      Serial.print(mqttClient.state());
      delay(2000);
    }
  }
  mqttClient.subscribe(SubscribedMQTTWIFITopic);
  mqttClient.subscribe(SubscribedMQTTOTATopic);
  MQTTstartMillis = millis();
  WIFIstartMillis = millis();
  lastSentMillis = millis();
}

void loop()
{
  long now = millis();
  // if WiFi is down, try reconnecting every 5 seconds
  if ((WiFi.status() != WL_CONNECTED) && (now - WIFIstartMillis >= 5000))
  {
    Serial.println(millis());
    Serial.println("Reconnecting to WiFi...");
    WiFi.disconnect();
    WiFi.reconnect();
    WIFIstartMillis = now;
    return;
  }
  // if MQTT down, try reconnecting every 5 seconds
  if (!mqttClient.connected() && (now - WIFIstartMillis >= 5000))
  {
    Serial.println("Connecting to MQTT...");

    if (mqttClient.connect(MAC_ADDRESS.c_str(), mqttUser, mqttPassword))
    {
      Serial.println("MQTT connected");
      mqttClient.subscribe(SubscribedMQTTWIFITopic);
    }
    else
    {
      Serial.print("MQTT failed with state ");
      Serial.print(mqttClient.state());
    }
    MQTTstartMillis = millis();
    return;
  }

  // If WIFI ok, send MQTT every 10 seconds, and send additional MQTT if detected changed in status
  mqttClient.loop();
  if (now - MQTTstartMillis > checkACInterval)
  {
    char mqttBuffer[216];
    StaticJsonDocument<216> mqttJsonBuffer;
    mqttJsonBuffer["command"] = "constant";
    getLocalTime();
    mqttJsonBuffer["time"] = currentTime;
    mqttJsonBuffer["MAC_id"] = MAC_ADDRESS;

    String currentStatus = String(digitalRead(INPUT_PIN));
    previousStatuses.remove(previousStatuses.length() - 1);
    previousStatuses = currentStatus + previousStatuses;
    Serial.println(previousStatuses);
    int onCount = 0;
    int offCount = 0;
    for (int i = 0; i < 50; i++)
    {
      if (previousStatuses[i] == '1')
      {
        onCount++;
      }
      else
      {
        offCount++;
      }

      if (onCount >= 4 or offCount >= 4)
      {
        break;
      }
    }
    if (onCount >= 4)
    {
      if (firstTimeSend)
      {
        mqttJsonBuffer["state"] = "ON";
        size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
        mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
        Serial.println("SENT TO MQTT: AC ON");
      }
      else
      {
        if (now - lastSentMillis > constantSendInterval)
        {
          mqttJsonBuffer["state"] = "ON";
          size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
          mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
          Serial.println("SENT TO MQTT: AC ON");
          lastSentMillis = now;
        }
      }
      if (lastStatus == 0 and firstTimeSend == false)
      {
        mqttJsonBuffer["command"] = "state_change";
        mqttJsonBuffer["state"] = "ON";
        size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
        mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
        Serial.println("SENT TO MQTT: AC FROM OFF TO ON");
      }
      firstTimeSend = false;
      lastStatus = 1;
    }
    if (offCount >= 4)
    {
      if (firstTimeSend)
      {
        mqttJsonBuffer["state"] = "OFF";
        size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
        mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
        Serial.println("SENT TO MQTT: AC OFF");
      }
      else
      {
        if (now - lastSentMillis > constantSendInterval)
        {
          mqttJsonBuffer["state"] = "OFF";
          size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
          mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
          Serial.println("SENT TO MQTT: AC OFF");
          lastSentMillis = now;
        }
      }
      // status changed, send additional MQTT
      if (lastStatus == 1 and firstTimeSend == false)
      {
        mqttJsonBuffer["command"] = "state_change";
        mqttJsonBuffer["state"] = "OFF";
        size_t toSend = serializeJson(mqttJsonBuffer, mqttBuffer);
        mqttClient.publish(MQTTTopic, mqttBuffer, toSend);
        Serial.println("SENT TO MQTT: AC FROM ON TO OFF");
      }
      firstTimeSend = false;
      lastStatus = 0;
    }
    MQTTstartMillis = now;
  }
}
