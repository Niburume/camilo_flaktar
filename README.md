# Camilo fan control

ESP8266 firmware for three NodeMCU boards, one per fan. The main board serves
the shared control page and forwards commands to the other two boards.

| FAN_NUMBER | Fan | Hostname | Role |
| --- | --- | --- | --- |
| 1 | Eldstad | flaktar.local | Main board and shared control page |
| 2 | Fläkt på vinden (sovrum) | flakt-2.local | Second fan |
| 3 | Fläkt 3 | flakt-3.local | Third fan |

## Build and upload

Clone into a directory named `camilo` so Arduino's sketch folder matches
`camilo.ino`.

```sh
git clone https://github.com/Niburume/camilo_flaktar.git camilo
cd camilo
```

1. Install the ESP8266 Arduino core. Version 3.1.2 was used for these builds.
2. Open `camilo.ino` from the `camilo` directory. Select **NodeMCU 1.0 (ESP-12E Module)**.
3. Open the included `secrets.h` and replace `YOUR_WIFI_SSID` and
   `YOUR_WIFI_PASSWORD` with your own Wi-Fi settings before building.
   Use the same settings for all three boards. Keep these edits local
   and exclude `secrets.h` when committing your changes.
4. Set `FAN_NUMBER` in `fan_config.h` to match the board connected over USB.
   Build and upload separately for each board.

With Arduino CLI, leave the header's default in place and pass the board number
as a compiler flag, for example:

```sh
arduino-cli compile --fqbn esp8266:esp8266:nodemcuv2 \
  --build-property compiler.cpp.extra_flags=-DFAN_NUMBER=2 \
  --output-dir build/fan-2 .
arduino-cli upload --fqbn esp8266:esp8266:nodemcuv2 \
  --port /dev/cu.usbserial-110 --input-file build/fan-2/camilo.ino.bin
```

Replace the example USB port with the port for the selected board. Build each firmware binary locally. The binary contains the Wi-Fi settings
used for that build.

## Operation

Connect the boards to the same Wi-Fi network and open [flaktar.local].
The boards use DHCP. The main board resolves the other two hostnames via mDNS.
Wi-Fi sleep is disabled on board 3 to address a connectivity issue observed
during installation.

Each panel offers Off and speeds 1–5. The displayed speed is the last command
reported by the board. The shared page's `</>` button opens developer mode,
where the event log shows the last 100 events since the main board started.
The log is stored in RAM. Selector position is available when a hardware
selector input is configured in `fan_config.h`.

## Relay transition test

```sh
c++ -std=c++11 -Wall -Wextra -Werror tests/check_transitions.cpp -o /tmp/camilo-check
/tmp/camilo-check
```

[flaktar.local]: http://flaktar.local/
