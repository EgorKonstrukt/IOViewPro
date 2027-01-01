/*
 * esp8266_test_firmware.ino - IOViewPro hardware test firmware for ESP8266.
 *
 * Target board : NodeMCU ESP-12E (4 MB flash, DIO, 40 MHz SPI, 80 MHz CPU)
 * Serial       : 115200 8N1, no flow control
 * Protocol     : newline-terminated ASCII commands plus binary BIN frames.
 *                See README.md for the full reference.
 * Dependencies : Arduino ESP8266 core only (target core 3.1.2).
 *
 * The sketch never touches WiFi and never erases or writes flash.
 */

#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

#ifndef LED_BUILTIN
#define LED_BUILTIN 2
#endif

#define IOV_FW_VERSION "1.0.0"
#define IOV_LINE_MAX 159

static char lineBuf[IOV_LINE_MAX + 1];
static uint16_t lineLen = 0;
static bool lineOverflow = false;

static bool ledState = false;     /* logical LED state: true = lit (pin LOW) */
static uint32_t hbPeriod = 1000;  /* heartbeat period in ms; 0 = disabled */
static uint32_t hbSeq = 0;        /* heartbeat sequence, starts at 0 */
static uint32_t lastHb = 0;       /* heartbeat timer baseline */
static uint32_t binSeq = 0;       /* BIN frame sequence, continues across commands */

static const char *skipSpaces(const char *s) {
  while (*s == ' ' || *s == '\t') {
    s++;
  }
  return s;
}

/* Parse a decimal integer that spans the whole string (outer spaces allowed). */
static bool parseNumber(const char *s, long *out) {
  char *end = NULL;
  long v;

  s = skipSpaces(s);
  if (*s == '\0') {
    return false;
  }
  v = strtol(s, &end, 10);
  if (end == s) {
    return false;
  }
  while (*end == ' ' || *end == '\t') {
    end++;
  }
  if (*end != '\0') {
    return false;
  }
  *out = v;
  return true;
}

static void ledWrite(bool on) {
  ledState = on;
  /* LED is active low on NodeMCU / D1 mini (LED_BUILTIN = GPIO2). */
  digitalWrite(LED_BUILTIN, on ? LOW : HIGH);
}

static void printLed() {
  Serial.print(F("LED="));
  Serial.print(ledState ? 1 : 0);
  Serial.print('\n');
}

static void printInfo() {
  Serial.print(F("INFO fw=" IOV_FW_VERSION " chip=0x"));
  Serial.print((uint32_t)ESP.getChipId(), HEX);
  Serial.print(F(" flash="));
  Serial.print((uint32_t)ESP.getFlashChipRealSize());
  Serial.print(F(" heap="));
  Serial.print((uint32_t)ESP.getFreeHeap());
  Serial.print(F(" uptime="));
  Serial.print(millis());
  Serial.print(F(" rst="));
  Serial.print(ESP.getResetReason());
  Serial.print('\n');
}

static void heartbeat() {
  uint32_t now = millis();

  if (hbPeriod == 0) {
    lastHb = now;
    return;
  }
  if ((uint32_t)(now - lastHb) >= hbPeriod) {
    lastHb += hbPeriod;
    /* After a long command burst catch up to one beat, do not replay them. */
    if ((uint32_t)(now - lastHb) >= hbPeriod) {
      lastHb = now;
    }
    Serial.print(F("HB seq="));
    Serial.print(hbSeq);
    Serial.print(F(" ms="));
    Serial.print(now);
    Serial.print(F(" heap="));
    Serial.print((uint32_t)ESP.getFreeHeap());
    Serial.print(F(" led="));
    Serial.print(ledState ? 1 : 0);
    Serial.print('\n');
    hbSeq++;
  }
}

/* CRC-16/MODBUS: poly 0x8005 reflected (0xA001), init 0xFFFF, no xorout. */
static uint16_t crc16Modbus(const uint8_t *data, uint16_t len) {
  uint16_t crc = 0xFFFF;
  uint16_t i;
  uint8_t bit;

  for (i = 0; i < len; i++) {
    crc ^= (uint16_t)data[i];
    for (bit = 0; bit < 8; bit++) {
      if (crc & 0x0001u) {
        crc = (uint16_t)((crc >> 1) ^ 0xA001u);
      } else {
        crc = (uint16_t)(crc >> 1);
      }
    }
  }
  return crc;
}

static void doRate(uint32_t n) {
  uint32_t i;

  for (i = 0; i < n; i++) {
    Serial.print(F("RATE i="));
    Serial.print(i);
    Serial.print(F(" ms="));
    Serial.print(millis());
    Serial.print('\n');
    if ((i & 31u) == 31u) {
      yield();
    }
  }
  Serial.print(F("RATE DONE n="));
  Serial.print(n);
  Serial.print('\n');
}

static void doBin(uint32_t n) {
  uint8_t frame[16];
  uint32_t i;

  for (i = 0; i < n; i++) {
    uint16_t s = (uint16_t)(binSeq & 0xFFFFu);
    uint16_t crc;

    binSeq++;

    frame[0] = 0xAA;
    frame[1] = 0x55;
    /* seq u16 little-endian */
    frame[2] = (uint8_t)(s & 0xFFu);
    frame[3] = (uint8_t)((s >> 8) & 0xFFu);
    /* payload length = 8, u16 little-endian */
    frame[4] = 0x08;
    frame[5] = 0x00;
    /* payload: seq low, seq high, DE AD BE EF 01 02 */
    frame[6] = (uint8_t)(s & 0xFFu);
    frame[7] = (uint8_t)((s >> 8) & 0xFFu);
    frame[8] = 0xDE;
    frame[9] = 0xAD;
    frame[10] = 0xBE;
    frame[11] = 0xEF;
    frame[12] = 0x01;
    frame[13] = 0x02;
    /* CRC-16/MODBUS over bytes [2..13], u16 little-endian */
    crc = crc16Modbus(&frame[2], 12);
    frame[14] = (uint8_t)(crc & 0xFFu);
    frame[15] = (uint8_t)((crc >> 8) & 0xFFu);

    Serial.write(frame, sizeof(frame));

    if ((i & 31u) == 31u) {
      yield();
    }
  }
  Serial.print('\n');
  Serial.print(F("BIN DONE n="));
  Serial.print(n);
  Serial.print('\n');
}

static void doReset() {
  Serial.print(F("RESET\n"));
  Serial.flush();
  delay(50);
  ESP.restart();
  /* Not reached; safety loop. */
  while (true) {
    delay(100);
  }
}

static void printHelp() {
  Serial.print(F("HELP commands: PING ECHO INFO LED PERIOD RATE BIN RESET HELP\n"));
  Serial.print(F("HELP END\n"));
}

static void handleLine(const char *line) {
  long v = 0;

  if (line[0] == '\0') {
    return;
  }

  if (strcmp(line, "PING") == 0) {
    Serial.print(F("PONG ms="));
    Serial.print(millis());
    Serial.print('\n');
    return;
  }

  if (strcmp(line, "ECHO") == 0) {
    Serial.print(F("ECHO\n"));
    return;
  }
  if (strncmp(line, "ECHO ", 5) == 0) {
    Serial.print(F("ECHO "));
    Serial.print(line + 5);
    Serial.print('\n');
    return;
  }

  if (strcmp(line, "INFO") == 0) {
    printInfo();
    return;
  }

  if (strcmp(line, "LED ON") == 0) {
    ledWrite(true);
    printLed();
    return;
  }
  if (strcmp(line, "LED OFF") == 0) {
    ledWrite(false);
    printLed();
    return;
  }
  if (strcmp(line, "LED TOGGLE") == 0) {
    ledWrite(!ledState);
    printLed();
    return;
  }

  if (strncmp(line, "PERIOD", 6) == 0 && (line[6] == ' ' || line[6] == '\t')) {
    if (parseNumber(line + 6, &v)) {
      uint32_t p;
      if (v == 0) {
        p = 0;
      } else if (v < 50) {
        p = 50;
      } else if (v > 60000) {
        p = 60000;
      } else {
        p = (uint32_t)v;
      }
      hbPeriod = p;
      lastHb = millis();
      Serial.print(F("PERIOD "));
      Serial.print(hbPeriod);
      Serial.print('\n');
      return;
    }
  }

  if (strncmp(line, "RATE", 4) == 0 && (line[4] == ' ' || line[4] == '\t')) {
    if (parseNumber(line + 4, &v)) {
      uint32_t n;
      if (v < 1) {
        n = 1;
      } else if (v > 2000) {
        n = 2000;
      } else {
        n = (uint32_t)v;
      }
      doRate(n);
      return;
    }
  }

  if (strncmp(line, "BIN", 3) == 0 && (line[3] == ' ' || line[3] == '\t')) {
    if (parseNumber(line + 3, &v)) {
      uint32_t n;
      if (v < 1) {
        n = 1;
      } else if (v > 500) {
        n = 500;
      } else {
        n = (uint32_t)v;
      }
      doBin(n);
      return;
    }
  }

  if (strcmp(line, "RESET") == 0) {
    doReset();
    return;
  }

  if (strcmp(line, "HELP") == 0) {
    printHelp();
    return;
  }

  Serial.print(F("ERR unknown="));
  Serial.print(line);
  Serial.print('\n');
}

static void pollSerial() {
  while (Serial.available() > 0) {
    int c = Serial.read();

    if (c < 0) {
      break;
    }
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      if (lineOverflow) {
        lineOverflow = false;
        lineLen = 0;
        lineBuf[0] = '\0';
        continue;
      }
      lineBuf[lineLen] = '\0';
      lineLen = 0;
      handleLine(lineBuf);
      lineBuf[0] = '\0';
      continue;
    }
    if (lineOverflow) {
      continue;
    }
    if (lineLen >= IOV_LINE_MAX) {
      lineOverflow = true;
      Serial.print(F("ERR line too long\n"));
      continue;
    }
    lineBuf[lineLen] = (char)c;
    lineLen++;
  }
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  ledWrite(false);

  Serial.begin(115200);
  Serial.setDebugOutput(false);

  lineLen = 0;
  lineBuf[0] = '\0';
  lineOverflow = false;
  hbPeriod = 1000;
  hbSeq = 0;
  binSeq = 0;

  Serial.print(F("IOV8266 READY fw=" IOV_FW_VERSION " chip=0x"));
  Serial.print((uint32_t)ESP.getChipId(), HEX);
  Serial.print(F(" flash="));
  Serial.print((uint32_t)ESP.getFlashChipRealSize());
  Serial.print(F(" heap="));
  Serial.print((uint32_t)ESP.getFreeHeap());
  Serial.print(F(" rst="));
  Serial.print(ESP.getResetReason());
  Serial.print('\n');

  lastHb = millis();
}

void loop() {
  pollSerial();
  heartbeat();
  yield();
}
