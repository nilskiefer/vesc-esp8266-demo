#include <Arduino.h>
#include <SoftwareSerial.h>
#include <VescUart.h>

SoftwareSerial vescSerial;
VescUart vesc;

void setup() {
  vescSerial.begin(38400, SWSERIAL_8N1, D6, D5);  // RX on D6, TX on D5.
  vesc.setSerialPort(&vescSerial);

  // 50 commands spaced 100 ms apart take about five seconds.
  for (int i = 0; i < 50; ++i) {
    vesc.setDuty(0.20f);  // 20% duty.
    delay(100);
  }

  vesc.setCurrent(0.0f);  // Release motor drive.
}

void loop() {}
