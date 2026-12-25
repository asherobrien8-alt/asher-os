# ESP32 link: Bluetooth headphones with working buttons

An ESP32 (WROOM-32) takes the iPod's sound through a PCM1808 board, sends it to
Bluetooth headphones, and sends the headphones' play, next and back to the iPod.
Without the sound board it plays soft beeps, so pairing and buttons can be tried first.

| ESP32 | to |
|---|---|
| 5V, 3V3, GND | PCM1808 5V, 3.3, GND |
| 26 / 25 / 33 / 27 | PCM1808 BCK / LRC / OUT / SCK (FMT, MD0, MD1 stay empty) |
| 17, GND | iPod dock connector pin 13 (serial in), pin 11 (serial ground) |

One source lists dock pins 12 and 13 the other way round; if the iPod doesn't react, try 12.

The iPod needs Asher OS 2.11.2 or later (`ext/remote.c`): the buttons then always go to the
music, whatever is on screen. Message: `FF 55 07 02 00 <1 play | 8 next | 16 back> 00 00 00 A5 <checksum>`, 115200 baud.

Build: ESP-IDF 5.2.3 with `../esp32_button_test/esp-idf-5.2.3.patch`, then `idf.py build`.
`test.c` checks the sound buffer on a PC. `ext/emulator/remote.py` checks the buttons in the iPod firmware.

Tested so far: buttons with real headphones (in the older button test) and the message against the
iPod firmware in the emulator. The sound board and the serial wire have not been tried on real parts yet.
