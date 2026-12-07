
#define LGFX_USE_V1
#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <LovyanGFX.hpp>
#include <TJpg_Decoder.h>

#define LCD_WIDTH  480
#define LCD_HEIGHT 320

#define LCD_WR    47
#define LCD_DC    0
#define LCD_RST   4
#define LCD_BL    45

#define LCD_D0    9
#define LCD_D1    46
#define LCD_D2    3
#define LCD_D3    8
#define LCD_D4    18
#define LCD_D5    17
#define LCD_D6    16
#define LCD_D7    15

// Display configuration
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 _panel;
  lgfx::Bus_Parallel8 _bus;
  lgfx::Light_PWM _light;

public:
  LGFX() {
    auto busCfg = _bus.config();

    busCfg.freq_write = 20000000;
    busCfg.pin_wr = LCD_WR;
    busCfg.pin_rd = -1;
    busCfg.pin_rs = LCD_DC;

    busCfg.pin_d0 = LCD_D0;
    busCfg.pin_d1 = LCD_D1;
    busCfg.pin_d2 = LCD_D2;
    busCfg.pin_d3 = LCD_D3;
    busCfg.pin_d4 = LCD_D4;
    busCfg.pin_d5 = LCD_D5;
    busCfg.pin_d6 = LCD_D6;
    busCfg.pin_d7 = LCD_D7;

    _bus.config(busCfg);
    _panel.setBus(&_bus);

    auto panelCfg = _panel.config();

    panelCfg.pin_cs = -1;
    panelCfg.pin_rst = LCD_RST;
    panelCfg.pin_busy = -1;

    panelCfg.panel_width = 320;
    panelCfg.panel_height = 480;

    panelCfg.offset_x = 0;
    panelCfg.offset_y = 0;
    panelCfg.offset_rotation = 0;

    panelCfg.readable = false;
    panelCfg.invert = true;
    panelCfg.dlen_16bit = false;
    panelCfg.bus_shared = false;
    panelCfg.rgb_order = false;
    

    _panel.config(panelCfg);

    auto lightCfg = _light.config();

    lightCfg.pin_bl = LCD_BL;
    lightCfg.invert = false;
    lightCfg.freq = 44100;
    lightCfg.pwm_channel = 7;

    _light.config(lightCfg);
    _panel.setLight(&_light);

    setPanel(&_panel);
  }
};

const char* WIFI_SSID = "YOUR WIFI USERNAME";
const char* WIFI_PASSWORD = "YOUR WIFI PASSOWRD";

const char* SERVER_URL = "YOUR COMPUTERS IP ADDRESS";

LGFX lcd;


#define TOUCH_SDA 6
#define TOUCH_SCL 5
#define TOUCH_INT 7
#define TOUCH_ADDR 0x38

bool readTouch(int16_t &x, int16_t &y) {
  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write(0x02);

  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  if (Wire.requestFrom(TOUCH_ADDR, 5) != 5) {
    return false;
  }

  uint8_t points = Wire.read() & 0x0F;

  uint8_t xHigh = Wire.read();
  uint8_t xLow  = Wire.read();
  uint8_t yHigh = Wire.read();
  uint8_t yLow  = Wire.read();

  if (points == 0) return false;

  // Raw touchscreen coordinates
  int16_t rawX = ((xHigh & 0x0F) << 8) | xLow;
  int16_t rawY = ((yHigh & 0x0F) << 8) | yLow;

  // Rotate coordinates into landscape orientation
  x = rawY;
  y = 305 - rawX;

  return true;
}

bool jpegOutput(
  int16_t x,
  int16_t y,
  uint16_t w,
  uint16_t h,
  uint16_t* bitmap
) {
  if (y >= lcd.height()) return false;

  lcd.pushImage(x, y, w, h, bitmap);
  return true;
}


// Spotify information
String currentSong = "Waiting for Spotify...";
String currentArtist = "";
bool isPlaying = false;

// Top Tracks data
String topTrackNames[5];
String topTrackArtists[5];

String selectedRange = "short_term";
String topTracksStatus = "Loading top tracks...";

unsigned long lastTopTracksFetch = 0;

int songProgress = 0;
int songDuration = 0;

unsigned long lastFetch = 0;

String currentArtwork = "";
String displayedArtwork = "";

uint8_t* jpgBuffer = nullptr;
size_t jpgLength = 0;

// Colours
#define BG          0x1082
#define PANEL       0x2124
#define PANEL_LIGHT 0x3186
#define GREEN       0x07E0
#define WHITE       0xFFFF
#define GREY        0xBDF7
#define DARK_GREY   0x632C

// --------------------------------------------------
// HELPER FUNCTIONS
// --------------------------------------------------

String shortenText(String value, int maxLength) {
  if (value.length() > maxLength) {
    return value.substring(0, maxLength - 3) + "...";
  }
  return value;
}

void drawHeader() {
  lcd.fillRect(0, 0, 480, 48, BG);

  // Spotify icon approximation
  lcd.fillCircle(29, 24, 15, GREEN);
  lcd.drawArc(29, 24, 11, 11, 205, 320, BG);
  lcd.drawArc(29, 24, 8, 8, 205, 320, BG);
  lcd.drawArc(29, 24, 5, 5, 205, 320, BG);

  lcd.setTextColor(GREEN);
  lcd.setTextSize(2);
  lcd.setCursor(53, 15);
  lcd.print("SPOTIFY");

  lcd.setTextColor(GREY);
  lcd.setTextSize(1);
  lcd.setCursor(365, 19);

  if (WiFi.status() == WL_CONNECTED) {
    lcd.print("CONNECTED");
  } else {
    lcd.print("OFFLINE");
  }

  lcd.fillRect(0, 47, 480, 2, GREEN);
}

// --------------------------------------------------
// NOW PLAYING PANEL
// --------------------------------------------------

void drawNowPlayingPanel() {
  // Panel background
  lcd.fillRoundRect(14, 58, 208, 249, 12, PANEL);

  // Section heading
  lcd.setTextColor(GREEN);
  lcd.setTextSize(1);
  lcd.setCursor(27, 70);
  lcd.print("NOW PLAYING");

  // Album artwork placeholder
  lcd.fillRoundRect(61, 91, 114, 114, 8, PANEL_LIGHT);

  lcd.setTextColor(GREEN);
  lcd.setTextSize(4);
  lcd.setCursor(96, 128);
  lcd.print("♪");

  // Song title
  lcd.setTextColor(WHITE);
  lcd.setTextSize(2);
  lcd.setCursor(27, 213);
  lcd.print(shortenText(currentSong, 17));

  // Artist
  lcd.setTextColor(GREY);
  lcd.setTextSize(1);
  lcd.setCursor(27, 238);
  lcd.print(shortenText(currentArtist, 30));

  // Playback status
  lcd.setTextColor(isPlaying ? GREEN : GREY);
  lcd.setCursor(27, 255);
  lcd.print(isPlaying ? "NOW PLAYING" : "PAUSED");
}

// --------------------------------------------------
// PROGRESS BAR
// --------------------------------------------------

void drawProgressBar() {
  // Background
  lcd.fillRoundRect(27, 270, 182, 5, 3, DARK_GREY);

  int progressWidth = 0;

  if (songDuration > 0) {
    progressWidth = (songProgress * 182) / songDuration;
  }

  progressWidth = constrain(progressWidth, 0, 182);

  if (progressWidth > 0) {
    lcd.fillRoundRect(
      27, 270,
      progressWidth, 5,
      3, GREEN
    );
  }

  // Elapsed time
  lcd.setTextColor(GREY);
  lcd.setTextSize(1);
  lcd.setCursor(27, 281);
  lcd.printf("%d:%02d", songProgress / 60, songProgress % 60);

  // Total duration
  lcd.setCursor(175, 281);

  if (songDuration > 0) {
    lcd.printf("%d:%02d", songDuration / 60, songDuration % 60);
  } else {
    lcd.print("--:--");
  }
}

// --------------------------------------------------
// PLAYBACK CONTROLS
// --------------------------------------------------

void drawControls() {
  // Previous
  lcd.fillCircle(68, 296, 9, GREY);
  lcd.fillTriangle(64, 291, 64, 301, 71, 296, PANEL);

  // Play / Pause
  lcd.fillCircle(118, 296, 11, GREEN);

  if (isPlaying) {
    lcd.fillRect(114, 290, 3, 12, BG);
    lcd.fillRect(120, 290, 3, 12, BG);
  } else {
    lcd.fillTriangle(115, 290, 115, 302, 124, 296, BG);
  }

  // Next
  lcd.fillCircle(168, 296, 9, GREY);
  lcd.fillTriangle(172, 291, 172, 301, 165, 296, PANEL);
}

// --------------------------------------------------
// TOP TRACKS PANEL
// --------------------------------------------------



void getTopTracks() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected!");
    return;
  }

  HTTPClient http;

  String url = String(SERVER_URL) +
               "/api/top-tracks?range=" + selectedRange;

  Serial.println("Fetching top tracks...");
  Serial.println(url);

  http.begin(url);
  http.setTimeout(10000);

  int responseCode = http.GET();

  if (responseCode == 200) {
    String payload = http.getString();

    JsonDocument doc;

    DeserializationError error = deserializeJson(doc, payload);

    if (error) {
      Serial.print("Top tracks JSON error: ");
      Serial.println(error.c_str());

      topTracksStatus = "JSON parsing failed";
      http.end();
      return;
    }

    JsonArray tracks = doc["tracks"].as<JsonArray>();

    if (tracks.isNull()) {
      topTracksStatus = "No tracks found";
      http.end();
      return;
    }

    int count = 0;

    for (JsonObject track : tracks) {
      if (count >= 5) break;

      topTrackNames[count] =
        track["name"] | "Unknown track";

      topTrackArtists[count] =
        track["artists"] | "Unknown artist";

      Serial.print(count + 1);
      Serial.print(". ");
      Serial.print(topTrackNames[count]);
      Serial.print(" - ");
      Serial.println(topTrackArtists[count]);

      count++;
    }

    // Clear any remaining entries
    for (int i = count; i < 5; i++) {
      topTrackNames[i] = "";
      topTrackArtists[i] = "";
    }

    topTracksStatus = count > 0
      ? ""
      : "No tracks found";

    Serial.println("Top tracks updated!");

    // Refresh display
    drawTopTracksPanel();

  } else {
    Serial.print("Top tracks HTTP error: ");
    Serial.println(responseCode);

    topTracksStatus = "API request failed";
  }

  http.end();
}

// Send a playback command to the Node.js server
void sendPlaybackCommand(String action) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected!");
    return;
  }

  HTTPClient http;
  String url = String(SERVER_URL) + "/api/" + action;

  http.begin(url);
  http.setTimeout(10000);

  int responseCode = http.POST("");

  Serial.print("Spotify command: ");
  Serial.print(action);
  Serial.print(" | HTTP: ");
  Serial.println(responseCode);

  http.end();

  // Refresh playback information after the command
  lastFetch = 0;
}

// Change the Top Tracks time range
void changeTimeRange(String range) {
  if (selectedRange == range) return;

  selectedRange = range;

  Serial.print("Changing time range to: ");
  Serial.println(selectedRange);

  drawTopTracksPanel();
  getTopTracks();

  // Restore album artwork
  drawAlbumArtwork();

  lastTopTracksFetch = millis();
}




void drawTopTracksPanel() {
  lcd.fillRoundRect(234, 58, 232, 249, 12, PANEL);

  // Heading
  lcd.setTextColor(GREEN);
  lcd.setTextSize(1);
  lcd.setCursor(249, 70);
  lcd.print("TOP TRACKS");

  // Time range selector (4 weeks selected for now)
    // 4 WEEKS
  uint16_t color4Weeks =
    selectedRange == "short_term" ? GREEN : PANEL_LIGHT;

  lcd.fillRoundRect(246, 91, 65, 22, 5, color4Weeks);
  lcd.setTextColor(
    selectedRange == "short_term" ? BG : GREY
  );
  lcd.setCursor(252, 98);
  lcd.print("4 WEEKS");

  // 6 MONTHS
  uint16_t color6Months =
    selectedRange == "medium_term" ? GREEN : PANEL_LIGHT;

  lcd.fillRoundRect(316, 91, 65, 22, 5, color6Months);
  lcd.setTextColor(
    selectedRange == "medium_term" ? BG : GREY
  );
  lcd.setCursor(322, 98);
  lcd.print("6 MONTHS");

  // 1 YEAR
  uint16_t color1Year =
    selectedRange == "long_term" ? GREEN : PANEL_LIGHT;

  lcd.fillRoundRect(386, 91, 65, 22, 5, color1Year);
  lcd.setTextColor(
    selectedRange == "long_term" ? BG : GREY
  );
  lcd.setCursor(394, 98);
  lcd.print("1 YEAR");

  // Show loading/error message
  if (topTracksStatus != "") {
    lcd.setTextColor(GREY);
    lcd.setTextSize(1);
    lcd.setCursor(249, 145);
    lcd.print(topTracksStatus);
    return;
  }

  // Draw actual Spotify top tracks
  for (int i = 0; i < 5; i++) {
    int y = 128 + (i * 34);

    // Divider
    if (i > 0) {
      lcd.drawFastHLine(249, y - 7, 201, PANEL_LIGHT);
    }

    // Ranking
    lcd.setTextColor(GREEN);
    lcd.setTextSize(1);
    lcd.setCursor(250, y);
    lcd.printf("%02d", i + 1);

    // Track name
    lcd.setTextColor(WHITE);
    lcd.setCursor(278, y);
    lcd.print(shortenText(topTrackNames[i], 25));

    // Artist
    lcd.setTextColor(GREY);
    lcd.setCursor(278, y + 13);
    lcd.print(shortenText(topTrackArtists[i], 25));
  }
}

// --------------------------------------------------
// COMPLETE UI
// --------------------------------------------------

void drawSpotifyUI() {
  lcd.fillScreen(BG);

  drawHeader();
  drawNowPlayingPanel();
  drawProgressBar();
  drawControls();
  drawTopTracksPanel();
}

// --------------------------------------------------
// UPDATE NOW PLAYING INFORMATION
// --------------------------------------------------


void downloadAlbumArtwork() {
  if (currentArtwork == "") {
    Serial.println("No artwork URL available");
    return;
  }

  if (currentArtwork == displayedArtwork && jpgBuffer != nullptr) {
    return;
  }

  // Free the previous album artwork before downloading a new one
if (jpgBuffer != nullptr) {
  Serial.println("Freeing previous album artwork...");

  free(jpgBuffer);

  jpgBuffer = nullptr;
  jpgLength = 0;
  displayedArtwork = "";

  Serial.printf("Free heap after freeing: %u\n", ESP.getFreeHeap());
  Serial.printf("Free PSRAM after freeing: %u\n", ESP.getFreePsram());
}

  Serial.println("Downloading album artwork...");

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(20000);

  if (!http.begin(client, currentArtwork)) {
    Serial.println("Could not begin artwork connection");
    return;
  }

  http.addHeader("User-Agent", "ESP32-Spotify-Display");

  int responseCode = http.GET();

  if (responseCode != 200) {
    Serial.print("Artwork HTTP error: ");
    Serial.println(responseCode);
    http.end();
    return;
  }

  int imageSize = http.getSize();

  Serial.print("Expected image size: ");
  Serial.println(imageSize);

  // Read the image into a dynamically growing buffer.
  WiFiClient* stream = http.getStreamPtr();

  const size_t MAX_IMAGE_SIZE = 1000000;
  size_t capacity = imageSize > 0 ? imageSize : 32768;

  if (capacity > MAX_IMAGE_SIZE) {
    Serial.println("Image too large");
    http.end();
    return;
  }

  Serial.println("--- ARTWORK MEMORY CHECK ---");

Serial.printf("Requested: %u bytes\n", capacity);
Serial.printf("Free PSRAM: %u bytes\n", ESP.getFreePsram());
Serial.printf("Free heap: %u bytes\n", ESP.getFreeHeap());

uint8_t* newBuffer = nullptr;

if (psramFound()) {
  newBuffer = (uint8_t*)ps_malloc(capacity);

  Serial.printf("Largest free block: %u bytes\n",
              ESP.getMaxAllocHeap());

Serial.printf("Free heap: %u bytes\n",
              ESP.getFreeHeap());

Serial.printf("Requested image: %u bytes\n",
              capacity);
}

if (newBuffer == nullptr) {
  Serial.println("PSRAM allocation failed. Trying regular RAM...");
  newBuffer = (uint8_t*)malloc(capacity);

  Serial.printf("Largest free block: %u bytes\n",
              ESP.getMaxAllocHeap());

Serial.printf("Free heap: %u bytes\n",
              ESP.getFreeHeap());

Serial.printf("Requested image: %u bytes\n",
              capacity);
}

if (newBuffer == nullptr) {
  Serial.println("Both memory allocations failed!");
  http.end();
  return;
}

Serial.println("Artwork buffer allocated successfully!");

  if (newBuffer == nullptr) {
    newBuffer = (uint8_t*)malloc(capacity);
  }

  if (newBuffer == nullptr) {
    Serial.println("Could not allocate image memory");
    http.end();
    return;
  }

  size_t totalRead = 0;
  unsigned long lastDataTime = millis();

  while (http.connected() && totalRead < MAX_IMAGE_SIZE) {
    size_t availableBytes = stream->available();

    if (availableBytes > 0) {
      if (totalRead + availableBytes > capacity) {
        size_t newCapacity = capacity * 2;

        if (newCapacity > MAX_IMAGE_SIZE) {
          newCapacity = MAX_IMAGE_SIZE;
        }

        uint8_t* largerBuffer = (uint8_t*)ps_malloc(newCapacity);

        if (largerBuffer == nullptr) {
          largerBuffer = (uint8_t*)malloc(newCapacity);
        }

        if (largerBuffer == nullptr) {
          Serial.println("Could not expand image buffer");
          free(newBuffer);
          http.end();
          return;
        }

        memcpy(largerBuffer, newBuffer, totalRead);
        free(newBuffer);
        newBuffer = largerBuffer;
        capacity = newCapacity;
      }

      size_t bytesToRead = availableBytes;

      if (bytesToRead > capacity - totalRead) {
        bytesToRead = capacity - totalRead;
      }

      size_t bytesRead = stream->read(
        newBuffer + totalRead,
        bytesToRead
      );

      totalRead += bytesRead;
      lastDataTime = millis();
    } else if (millis() - lastDataTime > 5000) {
      break;
    }

    delay(1);
  }

  http.end();

  Serial.print("Actually received: ");
  Serial.println(totalRead);

  if (totalRead == 0) {
    Serial.println("No image data received");
    free(newBuffer);
    return;
  }

  jpgBuffer = newBuffer;
  jpgLength = totalRead;
  displayedArtwork = currentArtwork;

  Serial.print("Artwork downloaded successfully: ");
  Serial.print(jpgLength);
  Serial.println(" bytes");
}


void drawAlbumArtwork() {
  if (jpgBuffer == nullptr) {
    return;
  }

  // Spotify artwork is normally 640x640.
  // Scale 8 produces approximately 80x80 pixels.
  TJpgDec.setJpgScale(8);

  // Center artwork inside the album area
  TJpgDec.drawJpg(
    78,
    108,
    jpgBuffer,
    jpgLength
  );
}

void updateNowPlayingUI() {
  // Update song information
  lcd.fillRect(20, 208, 195, 58, PANEL);

  lcd.setTextColor(WHITE);
  lcd.setTextSize(2);
  lcd.setCursor(27, 213);
  lcd.print(shortenText(currentSong, 17));

  lcd.setTextColor(GREY);
  lcd.setTextSize(1);
  lcd.setCursor(27, 238);
  lcd.print(shortenText(currentArtist, 30));

  lcd.setTextColor(isPlaying ? GREEN : GREY);
  lcd.setCursor(27, 255);
  lcd.print(isPlaying ? "NOW PLAYING" : "PAUSED");

  // Update progress bar
  drawProgressBar();

  // Update playback controls
  drawControls();
}

void getSpotifyData() {

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected!");
    return;
  }

  HTTPClient http;

  String url = String(SERVER_URL) + "/api/now-playing";

  http.begin(url);
  http.setTimeout(10000);

  int responseCode = http.GET();

  Serial.print("HTTP status: ");
  Serial.println(responseCode);

  if (responseCode == 200) {
    String payload = http.getString();

    Serial.println("Received from server:");
    Serial.println(payload);

    JsonDocument doc;

    DeserializationError error = deserializeJson(doc, payload);

    if (error) {
      Serial.println("JSON parsing failed!");
      http.end();
      return;
    }

    bool playing = doc["playing"] | false;

    if (doc["song"].is<const char*>()) {
      currentSong = doc["song"].as<String>();
      currentArtist = doc["artist"] | "Unknown";
      currentArtwork = doc["artwork"] | "";
    } else {
      currentSong = "Nothing playing";
      currentArtist = "";
      currentArtwork = "";
    }

    songProgress = doc["progress_ms"] | 0;
    songDuration = doc["duration_ms"] | 0;

    songProgress /= 1000;
    songDuration /= 1000;

    isPlaying = playing;

    Serial.println("--------------------");
    Serial.println("Song: " + currentSong);
    Serial.println("Artist: " + currentArtist);
    Serial.println(isPlaying ? "Playing" : "Paused");

// Check whether the downloaded artwork is different
Serial.println("----- ARTWORK DEBUG -----");
Serial.println("Current URL: " + currentArtwork);
Serial.println("Displayed URL: " + displayedArtwork);

if (currentArtwork != "" && currentArtwork != displayedArtwork) {

  Serial.println("New artwork detected!");

  downloadAlbumArtwork();

  if (displayedArtwork == currentArtwork && jpgBuffer != nullptr) {
    Serial.println("Drawing new artwork!");

    // Clear old artwork
    lcd.fillRoundRect(61, 91, 114, 114, 8, PANEL_LIGHT);

    // Draw new artwork
    drawAlbumArtwork();
  } else {
    Serial.println("Artwork download unsuccessful. Will retry.");
  }
}

Serial.println("------------------------");


// Update only the changing UI elements
updateNowPlayingUI();

  } else {
    Serial.print("HTTP error: ");
    Serial.println(responseCode);
  }

  http.end();
}


void handleTouch(int16_t x, int16_t y) {

  Serial.printf("Button touch: X=%d Y=%d\n", x, y);

  // Playback controls: y around 296

  if (y >= 280 && y <= 315) {

    if (x >= 48 && x <= 88) {
      Serial.println("PREVIOUS");
      sendPlaybackCommand("previous");
    }

    else if (x >= 98 && x <= 138) {
      Serial.println("PLAY / PAUSE");

      if (isPlaying) {
        sendPlaybackCommand("pause");
      } else {
        sendPlaybackCommand("play");
      }
    }

    else if (x >= 148 && x <= 188) {
      Serial.println("NEXT");
      sendPlaybackCommand("next");
    }

    return;
  }

  // Top Tracks time range buttons

  if (y >= 85 && y <= 120) {

    if (x >= 246 && x <= 311) {
      changeTimeRange("short_term");
    }

    else if (x >= 316 && x <= 381) {
      changeTimeRange("medium_term");
    }

    else if (x >= 386 && x <= 451) {
      changeTimeRange("long_term");
    }
  }
}

// --------------------------------------------------
// SETUP
// --------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(2000);

  Serial.println("ESP32 STARTED!");

  lcd.init();
  Serial.println("\n--- MEMORY CHECK ---");

Serial.print("PSRAM detected: ");
Serial.println(psramFound() ? "YES" : "NO");

Serial.print("Total PSRAM: ");
Serial.println(ESP.getPsramSize());

Serial.print("Free PSRAM: ");
Serial.println(ESP.getFreePsram());

Serial.print("Total heap: ");
Serial.println(ESP.getHeapSize());

Serial.print("Free heap: ");
Serial.println(ESP.getFreeHeap());

Serial.println("--------------------");
  lcd.setRotation(1);
  lcd.setBrightness(255);

  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  Wire.setClock(400000);

Serial.println("Touchscreen initialized");

  TJpgDec.setCallback(jpegOutput);
TJpgDec.setJpgScale(8);
TJpgDec.setSwapBytes(true);

  drawSpotifyUI();

  

  Serial.println("Connecting to WiFi...");

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi connected!");
  Serial.println(WiFi.localIP());

  getSpotifyData();
  getTopTracks();
  lastTopTracksFetch = millis();
  
}

// --------------------------------------------------
// LOOP
// --------------------------------------------------
void loop() {

  static bool wasTouched = false;
  static unsigned long lastTouch = 0;

  int16_t touchX, touchY;

  bool touched = readTouch(touchX, touchY);

  // Only trigger once per tap
  if (touched && !wasTouched &&
      millis() - lastTouch > 300) {

    lastTouch = millis();

    handleTouch(touchX, touchY);
  }

  wasTouched = touched;

  // Refresh currently playing song every 5 seconds
  if (millis() - lastFetch >= 5000) {
    lastFetch = millis();
    getSpotifyData();
  }

  // Refresh Top Tracks every 60 seconds
  if (millis() - lastTopTracksFetch >= 60000) {
    lastTopTracksFetch = millis();
    getTopTracks();
  }

  delay(10);


  static unsigned long lastWiFiCheck = 0;

if (millis() - lastWiFiCheck >= 3000) {
  lastWiFiCheck = millis();

  Serial.print("WiFi status: ");
  Serial.println(WiFi.status());

  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  drawHeader();
}

}
