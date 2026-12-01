#include <Arduino.h>
#include <VescUart.h>
#include <cctype>
#include <cmath>
#include <cstdlib>

constexpr uint32_t kBaudRate = 115200;
constexpr uint32_t kRefreshMs = 100;

static VescUart vesc;
static float activeDuty = 0.0f;
static uint32_t lastSentMs = 0;
static char line[32];
static size_t lineLength = 0;

static void applyDutyCommand() {
  char* end;
  const float percent = std::strtof(line, &end);
  if (end == line) {
    Serial.println(F("Enter a number from -100 to 100."));
    return;
  }
  while (std::isspace(static_cast<unsigned char>(*end))) {
    ++end;
  }
  if (*end != '\0' || !std::isfinite(percent) || percent < -100.0f || percent > 100.0f) {
    Serial.println(F("Enter a number from -100 to 100."));
    return;
  }

  activeDuty = percent / 100.0f;
  if (activeDuty == 0.0f) {
    vesc.setCurrent(0.0f);
  } else {
    vesc.setDuty(activeDuty);
  }
  lastSentMs = millis();

  Serial.print(F("Duty command: "));
  Serial.print(percent, 2);
  Serial.println(F("%"));
}

void setup() {
  Serial.begin(kBaudRate);
  Serial1.begin(kBaudRate, SERIAL_8N1, SERIAL_TX_ONLY);
  vesc.setSerialPort(&Serial1);
  Serial.println(F("Enter a duty percent from -100 to 100. Enter 0 to stop."));
}

void loop() {
  while (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r' || c == '\n') {
      if (lineLength == sizeof line) {
        Serial.println(F("Invalid command."));
      } else if (lineLength != 0) {
        line[lineLength] = '\0';
        applyDutyCommand();
      }
      lineLength = 0;
    } else if (lineLength < sizeof line - 1 && c != '\0') {
      line[lineLength++] = c;
    } else {
      lineLength = sizeof line;
    }
  }

  if (activeDuty != 0.0f && millis() - lastSentMs >= kRefreshMs) {
    vesc.setDuty(activeDuty);
    lastSentMs = millis();
  }
}
