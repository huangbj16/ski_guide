// t01 - StickS3 board check: toolchain, display, buttons, speaker, battery, Grove 5 V, MAC address.
//
// Wiring: nothing, or the Unit Joystick2 on the Grove port. Do NOT run the I2C scan (button B)
// with the Chain Key on the Grove port: the scan would drive I2C clocks into the key's UART TX.
//
// Pass when: the board is detected as M5StickS3, A and B light up and beep, the battery reads
// sensibly, "Grove 5V" is ON, and (with the Joystick2 plugged in) button B finds 0x63.
// Copy the printed MAC line into libraries/SkiLink/src/ski_pairing.h as kGuideMac.

#include <M5Unified.h>
#include <Wire.h>
#include <esp_mac.h>

M5Canvas canvas(&M5.Display);

uint8_t mac[6];
String i2cScan = "B: scan Grove I2C";
uint32_t pressesA = 0, pressesB = 0;

void scanGroveI2c() {
  // M5Unified knows each board's Grove pins: SDA G9, SCL G10 on the StickS3.
  Wire.begin(M5.getPin(m5::pin_name_t::port_a_sda), M5.getPin(m5::pin_name_t::port_a_scl), 100000);
  String found;
  for (uint8_t addr = 0x08; addr < 0x78; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      char buf[8];
      snprintf(buf, sizeof(buf), "0x%02X ", addr);
      found += buf;
    }
  }
  i2cScan = found.length() ? "I2C: " + found : "I2C: nothing found";
  Serial.println(i2cScan);
}

void printReport() {
  Serial.println();
  Serial.println("=== t01 board check ===");
  Serial.printf("Board id      : %d (%s)\n", (int)M5.getBoard(),
                M5.getBoard() == m5::board_t::board_M5StickS3 ? "M5StickS3" : "UNEXPECTED");
  Serial.printf("Chip          : %s rev %d, %d cores, %lu MHz\n", ESP.getChipModel(),
                ESP.getChipRevision(), ESP.getChipCores(), (unsigned long)ESP.getCpuFreqMHz());
  Serial.printf("Flash / PSRAM : %lu MB / %lu MB\n", (unsigned long)(ESP.getFlashChipSize() >> 20),
                (unsigned long)(ESP.getPsramSize() >> 20));
  Serial.printf("Arduino core  : %d.%d.%d, ESP-IDF %s\n", ESP_ARDUINO_VERSION_MAJOR,
                ESP_ARDUINO_VERSION_MINOR, ESP_ARDUINO_VERSION_PATCH, esp_get_idf_version());
  Serial.printf("M5Unified     : %d.%d.%d\n", M5UNIFIED_VERSION_MAJOR, M5UNIFIED_VERSION_MINOR,
                M5UNIFIED_VERSION_PATCH);
  Serial.printf("Battery       : %ld %%, %d mV\n", (long)M5.Power.getBatteryLevel(),
                M5.Power.getBatteryVoltage());
  Serial.printf("Grove 5V out  : %s\n", M5.Power.getExtOutput() ? "ON" : "OFF");
  Serial.printf("Wi-Fi STA MAC : %02X:%02X:%02X:%02X:%02X:%02X\n", mac[0], mac[1], mac[2], mac[3],
                mac[4], mac[5]);
  Serial.printf("ski_pairing.h : constexpr uint8_t kGuideMac[6] = {0x%02X, 0x%02X, 0x%02X, 0x%02X, "
                "0x%02X, 0x%02X};\n",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void draw() {
  canvas.fillSprite(TFT_BLACK);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(4, 4);
  canvas.setTextColor(TFT_CYAN);
  canvas.println("t01 board check");
  canvas.setTextColor(TFT_WHITE);
  canvas.printf("MAC %02X:%02X:%02X:%02X:%02X:%02X\n", mac[0], mac[1], mac[2], mac[3], mac[4],
                mac[5]);
  canvas.printf("Batt %ld%% %dmV %s\n", (long)M5.Power.getBatteryLevel(),
                M5.Power.getBatteryVoltage(), M5.Power.isCharging() ? "chg" : "");
  canvas.printf("Grove 5V %s\n", M5.Power.getExtOutput() ? "ON" : "OFF");
  canvas.println(i2cScan);

  // Button indicators along the bottom.
  const int y = canvas.height() - 30;
  canvas.fillRoundRect(4, y, 110, 26, 6, M5.BtnA.isPressed() ? TFT_GREEN : TFT_DARKGREY);
  canvas.fillRoundRect(124, y, 110, 26, 6, M5.BtnB.isPressed() ? TFT_GREEN : TFT_DARKGREY);
  canvas.setTextColor(TFT_BLACK);
  canvas.setTextDatum(middle_center);
  canvas.drawString("A x" + String(pressesA), 59, y + 13);
  canvas.drawString("B x" + String(pressesB), 179, y + 13);
  canvas.setTextDatum(top_left);
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.output_power = true;  // Grove / Hat 5 V on
  M5.begin(cfg);
  M5.Power.setExtOutput(true);  // explicit: the StickS3 docs and M5Unified defaults disagree

  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.setFont(&fonts::Font2);

  esp_read_mac(mac, ESP_MAC_WIFI_STA);

  delay(1500);  // the speaker amp needs ~1 s after start; also gives the USB monitor time to attach
  M5.Speaker.setVolume(96);
  M5.Speaker.tone(1500, 120);
  printReport();
}

void loop() {
  M5.update();
  if (M5.BtnA.wasPressed()) {
    pressesA++;
    M5.Speaker.tone(1000, 60);
    Serial.println("BtnA (KEY1, G11) pressed");
  }
  if (M5.BtnB.wasPressed()) {
    pressesB++;
    M5.Speaker.tone(2000, 60);
    Serial.println("BtnB (KEY2, G12) pressed");
    scanGroveI2c();
  }

  static uint32_t lastDraw = 0, lastReport = 0;
  if (millis() - lastDraw >= 50) {
    lastDraw = millis();
    draw();
  }
  if (millis() - lastReport >= 10000) {  // repeat for monitors attached late
    lastReport = millis();
    printReport();
  }
}
