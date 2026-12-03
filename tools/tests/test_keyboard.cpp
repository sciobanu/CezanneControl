// Host tests for keyboard.h: the on-screen keyboard's editing rules.
#include "check.h"
#include "keyboard.h"

TEST(kb_type_and_shift_once) {
  Keyboard k; k.begin("", 20, false);
  k.shift(); k.type("A"); k.type("b");
  CHECK_EQ_STR(k.buf, "Ab");
  CHECK(k.page == KB_LOWER);
}
TEST(kb_caps_lock) {
  Keyboard k; k.begin("", 20, false);
  k.shift(); k.shift(); k.type("A"); k.type("B");
  CHECK_EQ_STR(k.buf, "AB");
  CHECK(k.page == KB_UPPER);
  k.shift();  // third press leaves caps lock
  CHECK(k.page == KB_LOWER);
}
TEST(kb_backspace_utf8) {
  Keyboard k; k.begin("", 20, false);
  k.type("é"); k.type("a");
  k.backspace(); k.backspace();
  CHECK_EQ_STR(k.buf, "");
  k.backspace();  // on empty: no-op
  CHECK_EQ_STR(k.buf, "");
}
TEST(kb_max_chars) {
  Keyboard k; k.begin("", 3, false);
  for (int i = 0; i < 5; i++) k.type("é");
  CHECK(k.chars() == 3);
  CHECK(strlen(k.buf) == 6);
  k.space();
  CHECK(k.chars() == 3);
}
TEST(kb_begin_keeps_text) {
  Keyboard k; k.begin("Living room", 20, false);
  CHECK(k.chars() == 11);
  k.space(); k.type("2");
  CHECK_EQ_STR(k.buf, "Living room 2");
}
TEST(kb_password_shown) {
  Keyboard k; k.begin("", 63, true);
  k.type("a"); k.type("b");
  char out[200];
  CHECK_EQ_STR(k.shown(out, sizeof out), "••");
  k.show = true;
  CHECK_EQ_STR(k.shown(out, sizeof out), "ab");
}
TEST(kb_keys_in_font) {
  const std::string ok = std::string(" !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~")
                         + "°·…’éèêëàâîïôûùçÉÈÊÀÂÔÇ−";
  int keys = 0;
  for (int p = 0; p < 4; p++)
    for (int r = 0; r < 3; r++)
      for (int c = 0; c < 10; c++) {
        const char *key = KB_KEYS[p][r][c];
        if (!key) continue;
        keys++;
        CHECK(key[0] != 0);
        CHECK(ok.find(key) != std::string::npos);
        CHECK(utf8Chars(key) == 1);
      }
  CHECK(keys >= 26 * 2 + 20);
}
int main() {
  RUN(kb_type_and_shift_once); RUN(kb_caps_lock); RUN(kb_backspace_utf8); RUN(kb_max_chars); RUN(kb_begin_keeps_text);
  RUN(kb_password_shown); RUN(kb_keys_in_font);
  return REPORT("test_keyboard");
}
