# ESP32 Widget Dashboard

Standalone replacement firmware for the SmartEQ adapter board with a 4 MB ESP32-WROOM-32. Flashing replaces the telescope controller. The merged image also overwrites saved NVS settings. Back up any settings you need first.

## Install

[Open the USB installer](https://aviralverma-8877.github.io/esp32-widget-dashboard/) in desktop Chrome or Edge with a USB data cable. Close serial monitors first. Choose **Update dashboard** to preserve settings on an existing dashboard with the matching partition layout, or **First install** to overwrite the controller and settings. Verify the board is the SmartEQ adapter before confirming.

### PlatformIO

Use PlatformIO Core in this directory with the board connected via USB.

    pio run
    pio run -t upload

Alternatively flash the supplied dashboard.bin at offset 0x0 using esptool 4.

    python -m esptool --chip esp32 --port /dev/ttyUSB0 write_flash 0x0 dashboard.bin

Adjust the serial port as needed. To recreate dashboard.bin after building, run sh merge.sh from the PlatformIO Python environment. Use the normal PlatformIO upload for firmware updates to preserve settings.

## Set up

1. Scan the QR code on the setup screen with your phone's camera or Wi-Fi scanner and confirm the prompt to join. You can also select the Widget-xxxx hotspot and enter the displayed password manually. The password changes each time setup starts. Stay connected if your phone warns that the network has no internet.
2. Open http://192.168.4.1 in a browser with JavaScript enabled. Enter the exact 2.4 GHz Wi-Fi name and password. Select Open network for a network without a password.
3. Pick screens and a POSIX time zone. Choose an enabled screen under **Screen on startup**, or leave the default to open the first enabled screen. UTC is the default. For example, use EST5EDT,M3.2.0,M11.1.0 for New York.
4. Save and restart. The setup network closes. If joining fails within 25 seconds, setup returns with a new key. Reset to retry the saved network.
5. Tap A or B for previous or next. The selected screen stays visible while data refreshes. Hold both for 1.5 seconds to reopen setup. You can also hold both while resetting. Blank password and key fields retain stored values unless explicitly cleared.

On home Wi-Fi, open the displayed HTTP address (for example, http://192.168.1.40/) to edit settings at any time. Anyone who can reach the device can view and change settings without signing in.

Use a trusted network. HTTP does not encrypt submitted settings. Keep the displayed key private. Settings including credentials are stored in unencrypted flash. Anyone with physical access can change settings.

## Widgets

- Clock uses NTP and 24-hour local time. Allow access to UDP port 123. HTTPS feeds wait for time synchronization.
- Weather uses Open-Meteo current conditions every 15 minutes. Enter decimal latitude and longitude, negative for south and west. London is the initial example. Changing the label alone does not change the coordinates. Wind stays in km/h. Data by [Open-Meteo](https://open-meteo.com/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
- Stock polls one US ticker in USD every 15 seconds during regular trading hours and every minute otherwise. The schedule uses New York time independently of the display time zone and includes [NYSE holidays and early closes](https://www.nyse.com/trade/hours-calendars) for 2026?2028. Outside these years it uses weekday hours. Slow network calls can delay a poll. Failed quotes back off to one minute. Get a personal key from [Finnhub](https://finnhub.io/). Quotes can be delayed. The age shown is time since the last successful request when displaying a quote, independent of trading hours.
- Network shows SSID, IP and signal strength in dBm with a Strong, Fair or Weak label. The top dot indicates Wi-Fi connectivity. Red means disconnected.

Use short ASCII labels for the built-in font. The clock and network screens start enabled. A single enabled screen stays visible. After a failed update, the display keeps the last good reading with an amber stale warning and its original age. Failed weather updates retry after one minute. Check Wi-Fi, NTP, API credentials and provider limits if errors persist.

## Hardware and dependencies

ST7789 landscape 320×240, rotation 3, inversion off, 24 MHz SPI. SCLK 18, MOSI 23, MISO 19, CS 25, DC 26, RST 27. SD CS 33 and touch CS 13 are parked high. Buttons A and B use GPIO36 and GPIO39 with the board's external pull-ups. GPS, RS-232 and Bluetooth are unused.

The checked-in roots.bin contains public trust anchors derived from Mozilla via certifi (MPL 2.0). Regenerate with python bundle.py after installing certifi and cryptography. Rebuild after updating trust anchors.

## Maintain the web installer

After regenerating dashboard.bin, run `python prepare_installer.py` and commit the updated image and docs directory together. GitHub Pages serves docs from main. The standalone installer bundles esptool-js 0.7.1 and spark-md5 3.0.2. See [licenses](docs/licenses.txt).

For local testing, serve `python -m http.server 8937 --bind 127.0.0.1 --directory docs` and run `python test_installer.py` with Playwright Chromium installed. The test simulates the serial device and does not write hardware.
