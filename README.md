# Spotify Player for ESP32

A small Node.js server and ESP32 touchscreen project for showing Spotify playback information and sending playback controls. The Node server talks to Spotify's Web API; the ESP32 calls the server over your local Wi-Fi network and draws the response on its display.

The repository contains the Node.js server (`server.js`) and the Arduino sketch (`Spotify_Player_Display.ino`). Remove any real Wi-Fi credentials from the sketch before sharing it, and open it in an Arduino project to compile.

## What you need

- Node.js 18 or newer on a computer that can stay on while the display is in use.
- An ESP32 board compatible with the GPIO assignments below, and a 480 × 320 ST7796 display with a touch controller at I²C address `0x38`.
- PSRAM is recommended for downloading and decoding album artwork.
- A Spotify account and a Spotify Developer app.
- The ESP32 and the computer running the Node server on the same local network.

The GPIO map looks intended for an ESP32-S3-style board; confirm the exact board and display revision before wiring. ESP32-S3 Wi-Fi uses the 2.4 GHz band, so use a 2.4 GHz network if that is your board's chip. [Espressif ESP32-S3 overview](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/product-overview.html)

## 1. Create or configure a Spotify app

1. Create an app in the [Spotify Developer Dashboard](https://developer.spotify.com/dashboard).
2. In the app settings, add this Redirect URI exactly:

   ```text
   http://127.0.0.1:8888/callback
   ```

   The URI must match the value in `server.js`; Spotify does not treat `localhost` as interchangeable with `127.0.0.1`. See Spotify's [redirect URI requirements](https://developer.spotify.com/documentation/web-api/concepts/redirect_uri).

3. Copy the app's Client ID. In `server.js`, replace the value of `CLIENT_ID` if the existing ID is not for an app you control.

This server uses Spotify's Authorization Code with PKCE flow, so it does not use a Spotify Client Secret. When you authorize the app, it requests playback read, current-track read, playback control, and top-tracks permissions. See Spotify's [PKCE guide](https://developer.spotify.com/documentation/web-api/tutorials/code-pkce-flow) and [scope list](https://developer.spotify.com/documentation/web-api/concepts/scopes).

## 2. Install and start the Node.js server

From the project directory:

```sh
npm ci
node server.js
```

The server listens on port `8888` on all network interfaces. Keep this terminal open. It should print a message that the Spotify server is running.

On the **same computer** that runs the server, open:

```text
http://127.0.0.1:8888/login
```

Sign in to Spotify and approve the requested permissions. The callback page should say **Spotify connected!** The browser must be on the server computer because the callback uses the loopback address `127.0.0.1`.

The access and refresh tokens are held in the Node process's memory. If you stop or restart the server, visit `/login` again.

## 3. Install and configure the Arduino sketch

In Arduino IDE (or an equivalent Arduino build environment):

1. Install Espressif's ESP32 board support and select the board definition that matches your hardware. Enable PSRAM in the board settings if the board has it.
2. Install these libraries using Library Manager:
   - **ArduinoJson 7** (`JsonDocument` is used by the sketch)
   - **LovyanGFX**
   - **TJpg_Decoder**
3. In the sketch, set your Wi-Fi name and password and the LAN address of the computer running the Node server:

   ```cpp
   const char* WIFI_SSID = "YOUR_2_4_GHZ_WIFI_NAME";
   const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
   const char* SERVER_URL = "http://192.168.1.42:8888";
   ```

   Replace `192.168.1.42` with the computer's current local IPv4 address. On macOS, `ipconfig getifaddr en0` often prints the Wi-Fi address; otherwise check the computer's Network settings. Do not use `localhost` or `127.0.0.1` for `SERVER_URL`: those would point back to the ESP32 itself. Do not commit a real Wi-Fi password to GitHub.
4. Confirm that the display wiring matches the sketch's pin map below. Upload the sketch.
5. Open Serial Monitor at **115200 baud**. The sketch prints its Wi-Fi status and ESP32 IP address there.

### Pin map expected by the supplied sketch

These are the GPIO numbers configured in the sketch, not universal wiring instructions. Follow the schematic for your exact ESP32/display board and change the sketch's pin constants if needed.

| Display signal | ESP32 GPIO |
| --- | ---: |
| WR | 47 |
| DC / RS | 0 |
| Reset | 4 |
| Backlight | 45 |
| D0 | 9 |
| D1 | 46 |
| D2 | 3 |
| D3 | 8 |
| D4 | 18 |
| D5 | 17 |
| D6 | 16 |
| D7 | 15 |

| Touch signal | ESP32 GPIO / value |
| --- | ---: |
| SDA | 6 |
| SCL | 5 |
| I²C address | `0x38` |
| INT | 7 (declared in the sketch, but not currently used) |

The display driver is configured for an ST7796 panel. It sets the panel dimensions to 320 × 480 and rotates the display to landscape, giving a 480 × 320 UI.

## 4. Find and set the server's LAN address

The Node server must be running before the ESP32 can use it. Set `SERVER_URL` to the computer's **LAN IP address** plus port `8888`, for example:

```cpp
const char* SERVER_URL = "http://192.168.1.42:8888";
```

The example address is a placeholder. The computer's address may change when it reconnects to Wi-Fi; update `SERVER_URL` if it does. The ESP32's printed IP address is its own address and is not the value to put in `SERVER_URL`.

Make sure both devices are on the same network, the router allows devices to communicate with each other, and the computer's firewall allows incoming connections to Node.js on port `8888`.

## API endpoints

The ESP32 uses these routes:

| Method | Route | Purpose |
| --- | --- | --- |
| `GET` | `/api/now-playing` | Current track, artist, album, artwork URL, playback state, and progress. |
| `GET` | `/api/top-tracks?range=short_term` | Up to five top tracks. Supported ranges are `short_term`, `medium_term`, and `long_term`; omitted or invalid ranges default to `short_term`. |
| `POST` | `/api/play` | Resume playback. |
| `POST` | `/api/pause` | Pause playback. |
| `POST` | `/api/next` | Skip to the next track. |
| `POST` | `/api/previous` | Skip to the previous track. |

You can check the server from the computer that runs it:

```sh
curl http://127.0.0.1:8888/api/now-playing
curl "http://127.0.0.1:8888/api/top-tracks?range=medium_term"
curl -X POST http://127.0.0.1:8888/api/pause
```

The display refreshes playback information every five seconds and top tracks every 60 seconds. It fetches album art directly from the artwork URL returned by the server. Spotify playback controls may require a Premium account and an active Spotify Connect device; see Spotify's [playback API documentation](https://developer.spotify.com/documentation/web-api/reference/start-a-users-playback).

## Troubleshooting

| Symptom | Things to check |
| --- | --- |
| ESP32 keeps printing dots and never says Wi-Fi connected | Check `WIFI_SSID` and `WIFI_PASSWORD`. Confirm the selected network's band is supported by your board; ESP32-S3 uses 2.4 GHz Wi-Fi. Check that the router is not requiring a browser sign-in or enterprise authentication. |
| ESP32 connects to Wi-Fi but server requests fail | Confirm Node is still running, `SERVER_URL` uses the computer's LAN IP (not `localhost`, `127.0.0.1`, or the ESP32's IP), both devices are on the same LAN, and the computer firewall allows port `8888`. Guest Wi-Fi or router client isolation can block device-to-device traffic. |
| `/login` returns an authorization error or Spotify cannot reach the callback | Check that the Spotify app Redirect URI is exactly `http://127.0.0.1:8888/callback`. Start a new login from the browser on the computer running Node. |
| API says Spotify is not connected | Open `http://127.0.0.1:8888/login` and authorize again. The server forgets tokens when it restarts. |
| Playback controls fail | Make sure Spotify is playing on an available Spotify Connect device. Spotify may require Premium for playback-control endpoints. Reauthorize after changing app permissions. |
| Top tracks or current track is empty | Confirm the Spotify account has listening/playback data and that authorization completed. A `204` response from Spotify for playback is returned as `{"playing":false,"message":"Nothing is playing."}`. |
| Album art does not appear | Check the Serial Monitor for download or memory errors. PSRAM is recommended. Artwork is downloaded by the ESP32, not proxied through Node. |
| Display compiles but the touch points are wrong or do not register | Check the touch controller wiring and I²C address `0x38`. The sketch rotates raw coordinates for landscape mode; adjust `readTouch()` if your panel's orientation differs. |
| `JsonDocument` is not recognized while compiling | Install ArduinoJson 7 and confirm Arduino IDE is using that library version. |

## Network and credential notes

- The server binds to `0.0.0.0:8888`, and its API routes do not require a password. Keep it on a trusted local network; do not forward port `8888` to the public internet.
- The supplied sketch contains hard-coded Wi-Fi credentials. If those values are real, replace them before sharing or publishing the sketch; change the Wi-Fi password if it has already been exposed outside your trusted environment.
- The ESP32 downloads artwork over HTTPS using `setInsecure()`, which skips certificate verification. This is convenient for a prototype but does not verify the artwork server's identity.
- The Node server keeps Spotify tokens in process memory and supports one in-memory authorization session at a time. Restarting Node requires signing in again.
