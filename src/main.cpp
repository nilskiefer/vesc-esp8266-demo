#include <Arduino.h>
#include <SoftwareSerial.h>
#include <VescUart.h>
#include <buffer.h>
#include <crc.h>
#include <user_interface.h>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

constexpr uint32_t kConsoleBaud = 115200;
constexpr uint32_t kVescBaud = 38400;
constexpr uint8_t kVescTx = D5;
constexpr uint8_t kVescRx = D6;
constexpr uint32_t kDutyPeriodMs = 100;
constexpr uint32_t kPollPeriodMs = 200;
constexpr uint32_t kReplyTimeoutMs = 80;

// COMM_GET_VALUES_SELECTIVE returns these fields in mask order.
constexpr uint32_t kStatusMask = (1UL << 2) | (1UL << 6) | (1UL << 7) |
                                 (1UL << 8) | (1UL << 15);
constexpr uint8_t kShortFrame = 2;
constexpr uint8_t kFrameEnd = 3;
constexpr uint8_t kStatusBytes = 18;

enum class Link { Starting, Offline, Fault, Ready };

struct Feedback {
  float motorCurrent;
  float duty;
  int32_t erpm;
  float voltage;
  uint8_t fault;
};

static SoftwareSerial vescPort;
static VescUart vesc;
static Link link = Link::Starting;
static Feedback feedback{};
static float requestedDuty = 0.0f;
static uint32_t lastDutyMs = 0;
static uint32_t pollStartedMs = 0;
static bool waitingForReply = false;
static uint16_t rxBytes = 0;
static uint16_t lastRxBytes = 0;
static unsigned linkError = 0;
static uint8_t reply[kStatusBytes + 5];
static size_t replySize = 0;
static char line[32];
static size_t lineLength = 0;

static const char* linkName() {
  switch (link) {
    case Link::Starting: return "STARTING";
    case Link::Offline: return "OFFLINE";
    case Link::Fault: return "FAULT";
    case Link::Ready: return "READY";
  }
  return "UNKNOWN";
}

static void stopDrive() {
  requestedDuty = 0.0f;
  vesc.setCurrent(0.0f);
}

static void setLink(Link next) {
  stopDrive();
  link = next;
  if (lineLength != 0) {
    lineLength = sizeof line;  // A command already in progress must end before rearming.
  }
}

static void requestFeedback(uint32_t now) {
  uint8_t frame[10] = {kShortFrame, 5, COMM_GET_VALUES_SELECTIVE};
  int32_t index = 3;
  buffer_append_uint32(frame, kStatusMask, &index);
  buffer_append_uint16(frame, crc16(frame + 2, frame[1]), &index);
  frame[index++] = kFrameEnd;
  replySize = 0;
  rxBytes = 0;
  waitingForReply = true;
  pollStartedMs = now;
  vescPort.write(frame, index);
}

static void readFeedbackByte(uint8_t byte) {
  ++rxBytes;
  if (replySize == 0 && byte != kShortFrame) {
    return;
  }
  if (replySize == 1 && byte != kStatusBytes) {
    replySize = byte == kShortFrame ? 1 : 0;
    return;
  }
  reply[replySize++] = byte;
  if (replySize != sizeof reply) {
    return;
  }
  replySize = 0;

  uint8_t* payload = reply + 2;
  int32_t crcIndex = 2 + kStatusBytes;
  int32_t index = 1;
  if (reply[sizeof reply - 1] != kFrameEnd ||
      buffer_get_uint16(reply, &crcIndex) != crc16(payload, kStatusBytes) ||
      payload[0] != COMM_GET_VALUES_SELECTIVE ||
      buffer_get_uint32(payload, &index) != kStatusMask) {
    return;
  }

  waitingForReply = false;
  lastRxBytes = rxBytes;
  const uint8_t previousFault = feedback.fault;
  feedback.motorCurrent = buffer_get_float32(payload, 100.0f, &index);
  feedback.duty = buffer_get_float16(payload, 1000.0f, &index);
  feedback.erpm = buffer_get_int32(payload, &index);
  feedback.voltage = buffer_get_float16(payload, 10.0f, &index);
  feedback.fault = payload[index];
  linkError = feedback.fault == 0 ? 0 : 203;

  if (feedback.fault != 0) {
    if (link != Link::Fault || feedback.fault != previousFault) {
      setLink(Link::Fault);
      Serial.printf("ERR 203 VESC_FAULT fault=%u\n", static_cast<unsigned>(feedback.fault));
    }
  } else if (link != Link::Ready) {
    setLink(Link::Ready);
    Serial.println(F("READY Enter a new duty command to run."));
  }
}

static void serviceVesc() {
  for (size_t count = 0; count < 64 && vescPort.available(); ++count) {
    const auto byte = static_cast<uint8_t>(vescPort.read());
    if (waitingForReply) {
      readFeedbackByte(byte);
    }
  }

  const uint32_t now = millis();
  if (waitingForReply && now - pollStartedMs >= kReplyTimeoutMs) {
    waitingForReply = false;
    lastRxBytes = rxBytes;
    const unsigned previousError = linkError;
    linkError = rxBytes == 0 ? 201 : 202;
    if (link != Link::Offline || linkError != previousError) {
      setLink(Link::Offline);
      Serial.printf("ERR %u %s rx_bytes=%u\n", linkError,
                    rxBytes == 0 ? "VESC_TIMEOUT" : "VESC_BAD_REPLY",
                    static_cast<unsigned>(rxBytes));
    }
  }

  if (waitingForReply) {
    return;
  }
  if (link == Link::Ready && requestedDuty != 0.0f && now - lastDutyMs >= kDutyPeriodMs) {
    vesc.setDuty(requestedDuty);
    lastDutyMs = now;
  }
  if (now - pollStartedMs >= kPollPeriodMs) {
    requestFeedback(now);
  }
}

static void printStatus() {
  Serial.printf("STATUS state=%s requested_pct=%.2f link_error=%u rx_bytes=%u",
                linkName(), requestedDuty * 100.0f, linkError, static_cast<unsigned>(lastRxBytes));
  if (link == Link::Ready || link == Link::Fault) {
    Serial.printf(" duty_pct=%.2f erpm=%ld motor_A=%.2f input_V=%.1f fault=%u",
                  feedback.duty * 100.0f, static_cast<long>(feedback.erpm),
                  feedback.motorCurrent, feedback.voltage, static_cast<unsigned>(feedback.fault));
  }
  Serial.println();
}

static void applyCommand() {
  char* start = line;
  while (std::isspace(static_cast<unsigned char>(*start))) {
    ++start;
  }
  char* tail = line + lineLength;
  while (tail > start && std::isspace(static_cast<unsigned char>(tail[-1]))) {
    --tail;
  }
  *tail = '\0';
  if (std::strcmp(start, "status") == 0) {
    printStatus();
    return;
  }
  char* end;
  const float percent = std::strtof(start, &end);
  if (end == start || *end != '\0' || !std::isfinite(percent) || percent < -100.0f || percent > 100.0f) {
    Serial.println(F("ERR 101 BAD_COMMAND Enter a duty percent from -100 to 100 or status."));
    return;
  }
  if (percent == 0.0f) {
    stopDrive();
    Serial.println(F("OK STOP"));
    return;
  }
  if (link != Link::Ready) {
    Serial.printf("ERR 103 VESC_NOT_READY state=%s link_error=%u rx_bytes=%u\n",
                  linkName(), linkError, static_cast<unsigned>(lastRxBytes));
    return;
  }

  requestedDuty = percent / 100.0f;
  lastDutyMs = millis() - kDutyPeriodMs;
  Serial.printf("OK requested_pct=%.2f\n", percent);
}

static void serviceConsole() {
  for (size_t count = 0; count < 64 && Serial.available(); ++count) {
    const auto c = static_cast<char>(Serial.read());
    if (c == '\r' || c == '\n') {
      if (lineLength == sizeof line) {
        Serial.println(F("ERR 102 INVALID_LINE Please enter the command again."));
      } else if (lineLength != 0) {
        line[lineLength] = '\0';
        applyCommand();
      }
      lineLength = 0;
    } else if (lineLength < sizeof line - 1 && c != '\0') {
      line[lineLength++] = c;
    } else {
      lineLength = sizeof line;
    }
  }
}

void setup() {
  Serial.begin(kConsoleBaud);
  Serial.printf("\nBOOT reset_code=%u reset_reason=%s\n",
                static_cast<unsigned>(ESP.getResetInfoPtr()->reason),
                ESP.getResetReason().c_str());
  vescPort.begin(kVescBaud, SWSERIAL_8N1, kVescRx, kVescTx);
  vesc.setSerialPort(&vescPort);
  stopDrive();
  pollStartedMs = millis() - kPollPeriodMs;
  Serial.println(F("WAITING Enter status for feedback or 0 to stop."));
}

void loop() {
  serviceConsole();
  serviceVesc();
  yield();
}
