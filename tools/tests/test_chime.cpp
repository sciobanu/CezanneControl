// Host tests for chime.h: the "sent" tick and the "confirmed" double chime as PCM samples.
#include "check.h"
#include "chime.h"
#include <math.h>

static int peak(uint8_t snd, int from, int to) {
  int p = 0;
  for (int i = from; i < to; i++) { int v = abs(chimeSample(snd, i)); if (v > p) p = v; }
  return p;
}
TEST(chime_lengths) {
  CHECK(chimeFrames(SND_TICK) > CHIME_RATE * 0.05 && chimeFrames(SND_TICK) < CHIME_RATE * 0.15);
  CHECK(chimeFrames(SND_CHIME) > CHIME_RATE * 0.4 && chimeFrames(SND_CHIME) < CHIME_RATE * 0.7);
  CHECK(chimeFrames(0) == 0);
}
TEST(chime_loud_enough_never_clips) {
  CHECK(peak(SND_TICK, 0, chimeFrames(SND_TICK)) > 4000);
  CHECK(peak(SND_CHIME, 0, chimeFrames(SND_CHIME)) > 4000);
  CHECK(peak(SND_CHIME, 0, chimeFrames(SND_CHIME)) < 32000);
}
TEST(chime_starts_and_ends_quiet) {  // no click at either end
  for (uint8_t s : {SND_TICK, SND_CHIME}) {
    CHECK(abs(chimeSample(s, 0)) < 500);
    CHECK(peak(s, chimeFrames(s) - 16, chimeFrames(s)) < 300);
    CHECK(chimeSample(s, chimeFrames(s) + 10) == 0);
  }
}
TEST(chime_has_two_notes) {  // the second note starts after the first: energy after 0.15 s
  int second = (int)(CHIME_RATE * 0.2);
  CHECK(peak(SND_CHIME, second, second + 400) > 3000);
}
int main() {
  RUN(chime_lengths); RUN(chime_loud_enough_never_clips); RUN(chime_starts_and_ends_quiet); RUN(chime_has_two_notes);
  return REPORT("test_chime");
}
