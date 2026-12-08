// OpenAI ChatGPT assisted with the watering logic, USB logging, and history handling.
#include <LiquidCrystal_I2C.h>
#include <Wire.h>
#include <stdio.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);

const int RELAY_PIN = 7;
const int CAP_PIN = A0;
const int RES_PIN = A1;

// Provisional raw cutoffs based on the Uno readings from 26 November.
const int CAP_DRY_THRESHOLD = 330;
const int RES_DRY_THRESHOLD = 240;
const int MAX_CONSECUTIVE_RUNS = 3;
const unsigned long irrTime = 3000;
const unsigned long waitTime = 700;
const unsigned long waitRecordInterval = 5000;

bool isPumpRunning = false;
unsigned long pumpStartTime = 0;
unsigned long pumpDuration = 0;

void StartPump() {
  if (isPumpRunning) {
    return;
  }

  digitalWrite(RELAY_PIN, HIGH);
  pumpStartTime = millis();
  isPumpRunning = true;
}

void StopPump() {
  digitalWrite(RELAY_PIN, LOW);

  if (isPumpRunning) {
    pumpDuration = millis() - pumpStartTime;
    isPumpRunning = false;
  }
}

void SendRecord(unsigned long startTime, unsigned long duration,
                int resReading, int capReading) {
  Serial.print(startTime);
  Serial.print(',');
  Serial.print(duration);
  Serial.print(',');
  Serial.print(resReading);
  Serial.print(',');
  Serial.println(capReading);
}

void SendPumpRecord() {
  int resReading = analogRead(RES_PIN);
  int capReading = analogRead(CAP_PIN);
  SendRecord(pumpStartTime, pumpDuration, resReading, capReading);
}

void SendWaitRecord(int resReading, int capReading) {
  static bool hasSentReading = false;
  static unsigned long lastReadingTime = 0;
  const unsigned long now = millis();
  if (!hasSentReading || now - lastReadingTime >= waitRecordInterval) {
    // Zero duration marks an observation with the pump off.
    SendRecord(now, 0, resReading, capReading);
    hasSentReading = true;
    lastReadingTime = now;
  }
}

void loadHistory() {
  Serial.println(F("HISTORY"));  // Ask the Mac for the saved rows.
  unsigned long recordsRead = 0;
  char lastStart[16] = "";

  while (true) {
    String line = Serial.readStringUntil('\n');
    line.trim();

    if (line == "END") {
      Serial.print(F("History rows read: "));
      Serial.println(recordsRead);
      if (recordsRead > 0) {
        Serial.print(F("History last start: "));
        Serial.println(lastStart);
      }
      return;
    }

    if (line.length() == 0) {
      Serial.println(F("History request timed out"));
      return;
    }

    unsigned long startTime, duration;
    int resReading, capReading;
    if (sscanf(line.c_str(), "%lu,%lu,%d,%d",
               &startTime, &duration, &resReading, &capReading) == 4) {
      snprintf(lastStart, sizeof(lastStart), "%02lu:%02lu:%03lu",
               startTime / 60000UL,
               (startTime / 1000UL) % 60UL,
               startTime % 1000UL);
      ++recordsRead;
    }
  }
}

void DecideAdvice(int capReading, int resReading, bool hasRecentReadings) {
  static int consecutiveRuns = 0;
  const bool bothDry = capReading > CAP_DRY_THRESHOLD && resReading > RES_DRY_THRESHOLD;
  if (!hasRecentReadings || (bothDry && consecutiveRuns >= MAX_CONSECUTIVE_RUNS)) {
    StopPump();
    Serial.println("Inspect");
    lcd.setCursor(4, 0);
    lcd.print("Inspect ");
  } else if (bothDry) {
    Serial.println("Irrigate");
    lcd.setCursor(4, 0);
    lcd.print("Irrigate");
    StartPump();
    delay(irrTime);
    StopPump();
    ++consecutiveRuns;
    SendPumpRecord();
  } else {
    consecutiveRuns = 0;
    StopPump();
    Serial.println("Wait");
    lcd.setCursor(4, 0);
    lcd.print("Wait    ");
    SendWaitRecord(resReading, capReading);
  }
}

void setup() {
  digitalWrite(RELAY_PIN, LOW);
  pinMode(RELAY_PIN, OUTPUT);
  Serial.begin(9600);
  lcd.init();
  lcd.backlight();
}

void loop() {
  // The pump is off between watering cycles, while history is being read.
  if (Serial.available() > 0) {
    String command = Serial.readStringUntil('\n');
    command.trim();
    if (command == "LOAD_HISTORY") {
      loadHistory();
      return;
    }
  }

  int capReading = analogRead(CAP_PIN);
  int resReading = analogRead(RES_PIN);

  // Pad both readings so that shorter numbers erase the previous digits.
  char bottomLine[17];
  snprintf(bottomLine, sizeof(bottomLine),
           "Res:%-4dCap:%-4d", resReading, capReading);
  lcd.setCursor(0, 1);
  lcd.print(bottomLine);


// Both readings were just taken. This does not detect a disconnected probe.
  DecideAdvice(capReading, resReading, true);
  delay(waitTime);
}
