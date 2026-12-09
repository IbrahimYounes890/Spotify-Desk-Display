
#include <TFT_eSPI.h>
#include <TJpg_Decoder.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include "mbedtls/base64.h"

// ---------- Settings you may need to change ----------
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";

#define TOUCH_PIN 27    
#define ART_SIZE  120    
  
// -----------------------------------------------------

TFT_eSPI tft = TFT_eSPI();
WebServer server(80);

String track = "Waiting for PC";
String artist = "";
String album = "";
bool playing = false;

long total = -1;         
long today = -1;         
String topArtist = "";   

uint8_t artBuf[16000];
size_t artLen = 0;
bool haveArt = false;

int page = 0;           
bool redraw = true;      

bool tftOutput(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
  tft.pushImage(x, y, w, h, bitmap);
  return true;
}

// ---------- Drawing ----------

void drawNowPlaying() {
  tft.fillScreen(TFT_BLACK);

  if (haveArt) {
    TJpgDec.drawJpg(10, 10, artBuf, artLen);
  } else {
    tft.drawRect(10, 10, ART_SIZE, ART_SIZE, TFT_DARKGREY);
  }

  int x = ART_SIZE + 20;

  tft.setTextColor(playing ? TFT_GREEN : TFT_ORANGE, TFT_BLACK);
  tft.drawString(playing ? "NOW PLAYING" : "PAUSED", x, 10, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(track, x, 40, 2);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString(artist, x, 70, 2);

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString(album, x, 100, 2);
}

void drawStats() {
  tft.fillScreen(TFT_BLACK);

  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString("LISTENING STATS", 10, 10, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Total scrobbles: " + String(total), 10, 50, 2);
  tft.drawString("Scrobbles today: " + String(today), 10, 80, 2);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString("Top artist this week:", 10, 120, 2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(topArtist, 10, 145, 2);
}

// ---------- Touch sensor ----------

void checkTouch() {
  static bool wasTouched = false;
  bool touched = (digitalRead(TOUCH_PIN) == HIGH);   

  if (touched && !wasTouched) {     
    page = 1 - page;                
    redraw = true;
  }
  wasTouched = touched;
}

// ---------- Messages from the PC ----------

void handleUpdate() {
  StaticJsonDocument<512> doc;
  DeserializationError error = deserializeJson(doc, server.arg("plain"));
  if (error) {
    server.send(400, "text/plain", "Bad JSON");
    return;
  }

  if (!doc["track"].isNull()) {
    track  = doc["track"].as<String>();
    artist = doc["artist"].as<String>();
    album  = doc["album"].as<String>();
  }
  if (!doc["playing"].isNull()) {
    playing = doc["playing"].as<bool>();
  }
  if (!doc["total"].isNull()) {
    total     = doc["total"].as<long>();
    today     = doc["today"].as<long>();
    topArtist = doc["top_artist"].as<String>();
  }

  redraw = true;
  server.send(200, "text/plain", "OK");
}

void handleArt() {
  String body = server.arg("plain");

  if (body == "none") {
    haveArt = false;
  } else {
    haveArt = false;   
    size_t len = 0;
    int result = mbedtls_base64_decode(artBuf, sizeof(artBuf), &len,
                                       (const unsigned char*)body.c_str(), body.length());
    if (result != 0) {
      server.send(400, "text/plain", "Bad image");
      return;
    }
    artLen = len;
    haveArt = true;
  }

  redraw = true;
  server.send(200, "text/plain", "OK");
}

// ---------- Setup and loop ----------

void setup() {
  Serial.begin(115200);
  pinMode(TOUCH_PIN, INPUT);

  tft.init();
  tft.setRotation(1);          
  tft.setSwapBytes(true);      
  tft.fillScreen(TFT_BLACK);

  TJpgDec.setJpgScale(1);
  TJpgDec.setCallback(tftOutput);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Connecting to Wi-Fi...", 10, 10, 2);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  artist = WiFi.localIP().toString();
  Serial.println(artist);

  server.on("/update", HTTP_POST, handleUpdate);
  server.on("/art", HTTP_POST, handleArt);
  server.begin();
}

void loop() {
  server.handleClient();   
  checkTouch();           
  if (redraw) {
    redraw = false;
    if (page == 0) drawNowPlaying();
    else           drawStats();
  }
}
