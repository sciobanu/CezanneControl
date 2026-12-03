// Speaker feedback on the board's ES8311 codec (board only), set up the way Waveshare's ES8311 example
// and factory music player do: codec over I2C, PCM over I2S (MCLK 5, BCLK 16, LRCK 7, DOUT 6; the
// microphone input is not used), amplifier enabled through TCA9554 EXIO3 by the sketch at boot.
// A low-priority task plays queued sounds so the touchscreen never waits for audio.
#pragma once
#include <Arduino.h>
#include "ESP_I2S.h"
#include "es8311.h"
#include "pin_config.h"
#include "chime.h"

namespace snd {
const int RATE = CHIME_RATE, VOLUME = 70, FRAMES = 256;
I2SClass i2s;
QueueHandle_t queue = nullptr;

bool codecInit() {
  es8311_handle_t h = es8311_create(0, ES8311_ADDRRES_0);
  if (!h) return false;
  const es8311_clock_config_t clk = {
    .mclk_inverted = false, .sclk_inverted = false, .mclk_from_mclk_pin = true,
    .mclk_frequency = RATE * 256, .sample_frequency = RATE};
  return es8311_init(h, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) == ESP_OK &&
         es8311_sample_frequency_config(h, clk.mclk_frequency, clk.sample_frequency) == ESP_OK &&
         es8311_microphone_config(h, false) == ESP_OK &&
         es8311_voice_volume_set(h, VOLUME, nullptr) == ESP_OK;
}

void taskFn(void *) {
  static int16_t buf[FRAMES * 2];
  uint8_t s;
  for (;;) {
    if (xQueueReceive(queue, &s, portMAX_DELAY) != pdTRUE) continue;
    int n = chimeFrames(s);
    for (int i = 0; i < n; i += FRAMES) {
      int m = n - i < FRAMES ? n - i : FRAMES;
      for (int k = 0; k < m; k++) buf[2 * k] = buf[2 * k + 1] = chimeSample(s, i + k);
      i2s.write((uint8_t *)buf, m * 4);
    }
    memset(buf, 0, sizeof buf);  // trailing silence: the DMA must not keep repeating the last block
    for (int r = 0; r < 8; r++) i2s.write((uint8_t *)buf, sizeof buf);
  }
}
}  // namespace snd

// Call after Wire.begin() and after the amplifier is enabled; false: no sound (the panel works without it).
bool soundBegin() {
  snd::i2s.setPins(PIN_ES7210_BCLK, PIN_ES7210_LRCK, PIN_ES8311_DOUT, -1, PIN_ES7210_MCLK);
  if (!snd::i2s.begin(I2S_MODE_STD, snd::RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) return false;
  if (!snd::codecInit()) return false;
  snd::queue = xQueueCreate(4, 1);
  xTaskCreatePinnedToCore(snd::taskFn, "sound", 4096, nullptr, 1, nullptr, 1);
  return true;
}
// Queues a sound (SND_TICK / SND_CHIME); dropped if the queue is full.
void soundPlay(uint8_t s) { if (snd::queue) xQueueSend(snd::queue, &s, 0); }
