// Feedback sounds as 16 kHz PCM, computed sample by sample (no tables): a short high tick when a command
// leaves the panel, a rising double chime when the heater replies. Same notes as the design canvas.
// Pure C++: tested on the PC; the board streams it to the ES8311 codec (see sound.h).
#pragma once
#include <stdint.h>
#include <math.h>

enum ChimeSound : uint8_t { SND_TICK = 1, SND_CHIME = 2 };
const int CHIME_RATE = 16000;

struct ChimeNote { float hz, start, dur, amp; };

inline int chimeNotes(uint8_t snd, const ChimeNote *&notes) {
  static const ChimeNote TICK[] = {{1568, 0, 0.08f, 0.45f}};
  static const ChimeNote CHIME[] = {{784, 0, 0.25f, 0.40f}, {1175, 0.15f, 0.35f, 0.40f}};
  if (snd == SND_TICK) { notes = TICK; return 1; }
  if (snd == SND_CHIME) { notes = CHIME; return 2; }
  notes = nullptr;
  return 0;
}

inline int chimeFrames(uint8_t snd) {
  const ChimeNote *n;
  int k = chimeNotes(snd, n);
  float end = 0;
  for (int i = 0; i < k; i++) if (n[i].start + n[i].dur > end) end = n[i].start + n[i].dur;
  return (int)(end * CHIME_RATE);
}

// Sample i (mono). Each note: 5 ms attack, then an exponential decay to 1 % at its end.
inline int16_t chimeSample(uint8_t snd, int i) {
  const ChimeNote *n;
  int k = chimeNotes(snd, n);
  float t = (float)i / CHIME_RATE, v = 0;
  for (int j = 0; j < k; j++) {
    float u = t - n[j].start;
    if (u < 0 || u >= n[j].dur) continue;
    float env = (u < 0.005f ? u / 0.005f : 1.0f) * expf(-4.6f * u / n[j].dur);
    v += n[j].amp * env * sinf(2 * 3.14159265f * n[j].hz * u);
  }
  return (int16_t)(v * 32767);
}
