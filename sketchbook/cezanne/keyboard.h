// On-screen keyboard model: key pages and the editing rules (shift once / caps lock, UTF-8 safe
// backspace, character limit, password masking). Drawing and touch live in ui.h. Pure C++.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include "settings.h"

enum KbPage : uint8_t { KB_LOWER, KB_UPPER, KB_NUM, KB_ACC };

// 3 rows of up to 10 character keys per page; nullptr = no key. Only characters the fonts have.
static const char *const KB_KEYS[4][3][10] = {
  {{"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"},
   {"a", "s", "d", "f", "g", "h", "j", "k", "l", nullptr},
   {"z", "x", "c", "v", "b", "n", "m", nullptr, nullptr, nullptr}},
  {{"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"},
   {"A", "S", "D", "F", "G", "H", "J", "K", "L", nullptr},
   {"Z", "X", "C", "V", "B", "N", "M", nullptr, nullptr, nullptr}},
  {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
   {"-", "_", ".", ",", ":", ";", "!", "?", "@", "#"},
   {"(", ")", "'", "\"", "/", "&", "+", "*", "=", nullptr}},
  {{"é", "è", "ê", "ë", "à", "â", "î", "ï", "ô", "û"},
   {"ù", "ç", "É", "È", "Ê", "À", "Â", "Ô", "Ç", "’"},
   {"°", "·", "…", "−", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
};

inline int utf8Chars(const char *s) {
  int n = 0;
  for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
  return n;
}

struct Keyboard {
  char buf[PASS_BYTES];
  int maxChars = 20;
  bool password = false, show = false;
  KbPage page = KB_LOWER;
  bool shiftOnce = false;

  void begin(const char *init, int maxCh, bool pw) {
    maxChars = maxCh; password = pw; show = false; page = KB_LOWER; shiftOnce = false;
    copyUtf8(buf, init ? init : "", sizeof buf);
  }
  int chars() const { return utf8Chars(buf); }
  void type(const char *key) {
    size_t len = strlen(buf), add = strlen(key);
    if (chars() >= maxChars || len + add >= sizeof buf) return;
    memcpy(buf + len, key, add + 1);
    if (page == KB_UPPER && shiftOnce) { page = KB_LOWER; shiftOnce = false; }
  }
  void space() { type(" "); }
  void backspace() {
    size_t len = strlen(buf);
    if (!len) return;
    do len--; while (len > 0 && ((unsigned char)buf[len] & 0xC0) == 0x80);
    buf[len] = 0;
  }
  // lower -> upper for one key; pressed again -> caps lock; again -> lower
  void shift() {
    if (page != KB_UPPER) { page = KB_UPPER; shiftOnce = true; }
    else if (shiftOnce) shiftOnce = false;
    else page = KB_LOWER;
  }
  void setPage(KbPage p) { page = p; shiftOnce = false; }
  // The text as drawn: one bullet per character while a password is hidden.
  const char *shown(char *out, size_t n) const {
    if (!password || show) { copyUtf8(out, buf, n); return out; }
    size_t o = 0;
    for (int i = 0, c = chars(); i < c && o + 4 <= n; i++) { memcpy(out + o, "•", 3); o += 3; }
    out[o] = 0;
    return out;
  }
};
