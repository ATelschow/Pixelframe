# Verkabelung

ESP32 Dev Module, Anschlussbelegung des Pixelframe.

| Bauteil     | Ader / Pin | ESP32   |
|-------------|------------|---------|
| Zuleitung   | gelb       | 5V      |
| Zuleitung   | braun      | Masse   |
| Zuleitung   | blau       | GPIO16  |
| USB1        | Masse      | Masse   |
| USB1        | Vbus       | 3,3V    |
| USB1        | D-         | GPIO34  |
| USB1        | D+         | GPIO22  |
| USB1        | GND        | GPIO23  |
| USB2        | Masse      | Masse   |
| USB2        | Vbus       | 3,3V    |
| USB2        | D-         | GPIO35  |
| USB2        | D+         | GPIO19  |
| USB2        | GND        | GPIO18  |
| Mikrofon    | GND        | frei ¹  |
| Mikrofon    | VDD        | 3,3V    |
| Mikrofon    | SD         | GPIO13  |
| Mikrofon    | L/R        | frei    |
| Mikrofon    | WS         | GPIO15  |
| Mikrofon    | SCK        | GPIO2   |
| Taster weiß | Pin1       | GPIO25  |
| Taster weiß | PIN2       | 3,3V    |
| Taster rot  | Pin1       | GPIO26  |
| Taster rot  | PIN2       | 3,3V    |

¹ GND bewusst nicht angeschlossen: so verschwanden Störungen im Mikrofonsignal.

## Zuordnung im Code

| Signal                      | GPIO | Konstante (variablen.h)         |
|-----------------------------|------|---------------------------------|
| LED-Daten (WS2812B)         | 16   | `LED_PIN`                       |
| Controller 1 Schieberegler  | 34   | `Joy1_Analog_inPin`             |
| Controller 1 Taste A        | 22   | `Joy1_button_A_inPin`           |
| Controller 1 Taste B        | 23   | `Joy1_button_B_inPin`           |
| Controller 2 Schieberegler  | 35   | `Joy2_Analog_inPin`             |
| Controller 2 Taste A        | 18   | `Joy2_button_A_inPin`           |
| Controller 2 Taste B        | 19   | `Joy2_button_B_inPin`           |
| Mikrofon SD (Daten)         | 13   | `I2S_MIC_SERIAL_DATA`           |
| Mikrofon WS                 | 15   | `I2S_MIC_LEFT_RIGHT_CLOCK`      |
| Mikrofon SCK                | 2    | `I2S_MIC_SERIAL_CLOCK`          |

Die Controller hängen an USB-Buchsen, die nur als Steckverbinder dienen (kein USB-Protokoll).
Taster schalten gegen 3,3V, die Eingänge laufen mit `INPUT_PULLDOWN` (gedrückt = HIGH).
