#include <Arduino.h>

// =================================================================
//  L1 SERIAL & DEBUGGING LAB  (Track A - learning)
//
//  Proves PC <-> ESP32-S3 bidirectional serial over USB
//  (USB-Serial/JTAG console, CDC on boot - see platformio.ini).
//
//  Reference: Freenove Tutorial_No_Touch Chapter 1 (Serial).
// =================================================================

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L1 serial lab | boot OK");
  Serial.printf("Chip      : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("CPU clock : %u MHz\n", F_CPU / 1000000UL);
  Serial.printf("Flash     : %u MB\n", ESP.getFlashChipSize() / (1024UL * 1024UL));
  Serial.printf("Free heap : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("Boot time : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

void setup() {
  Serial.begin(921600);

  // Small safety guard: don't hang forever if no USB serial host is open.
  for (int i = 0; i < 20 && !Serial; i++) {
    delay(50);
  }

  printBootInfo();
  logLine("TRACE", "setup complete, entering loop");
  Serial.println("> Type a line + Enter - you'll see it echoed back:");
}

void loop() {
  // Heartbeat every 5 s so we can always tell the link is alive.
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }

  // Bidirectional echo + first command parser.
  //   "info"  -> re-print boot info on demand
  //   <other> -> echo the line back
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        logLine("ECHO-IN", line.c_str());
        if (line == "info") {
          printBootInfo();
        } else {
          Serial.printf("> You wrote (echo): %s\n", line.c_str());
        }
        line = "";
      }
    } else {
      line += c;
    }
  }
}