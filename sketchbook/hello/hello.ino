void setup() {
  Serial.begin(115200);
}

void loop() {
  static uint32_t n = 0;
  Serial.printf("Hello from ESP32-S3! #%lu  PSRAM: %u bytes  Flash: %u bytes\n",
                (unsigned long)n++, ESP.getPsramSize(), ESP.getFlashChipSize());
  delay(1000);
}
