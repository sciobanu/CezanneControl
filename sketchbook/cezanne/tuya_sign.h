// Tuya OpenAPI request signing (HMAC-SHA256), self-contained so it builds on the PC and the ESP32 alike.
// stringToSign = METHOD \n sha256(body) \n \n path?query
// token request:    sign = HMAC(secret, clientId + t + stringToSign)
// business request: sign = HMAC(secret, clientId + accessToken + t + stringToSign)
#pragma once
#include <stdint.h>
#include <string>

namespace tuya_sign_detail {
inline uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

struct Sha256 {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  uint8_t buf[64];
  uint64_t len = 0;
  size_t fill = 0;

  void block(const uint8_t *p) {
    static const uint32_t K[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
      0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
      0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
      0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
      0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
      0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
      uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (int i = 0; i < 64; i++) {
      uint32_t t1 = k + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
      uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
  }
  void update(const uint8_t *p, size_t n) {
    len += n;
    while (n--) { buf[fill++] = *p++; if (fill == 64) { block(buf); fill = 0; } }
  }
  void final(uint8_t out[32]) {
    uint64_t bits = len * 8;
    uint8_t pad = 0x80;
    update(&pad, 1);
    uint8_t zero = 0;
    while (fill != 56) update(&zero, 1);
    for (int i = 7; i >= 0; i--) { uint8_t b = (uint8_t)(bits >> (8 * i)); update(&b, 1); }
    for (int i = 0; i < 8; i++) for (int j = 0; j < 4; j++) out[4 * i + j] = (uint8_t)(h[i] >> (24 - 8 * j));
  }
};

inline std::string hex(const uint8_t *p, size_t n, bool upper) {
  const char *d = upper ? "0123456789ABCDEF" : "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; i++) { s += d[p[i] >> 4]; s += d[p[i] & 15]; }
  return s;
}
inline void sha256(const std::string &data, uint8_t out[32]) {
  Sha256 s;
  s.update((const uint8_t *)data.data(), data.size());
  s.final(out);
}
}  // namespace tuya_sign_detail

inline std::string sha256Hex(const std::string &data) {
  uint8_t d[32];
  tuya_sign_detail::sha256(data, d);
  return tuya_sign_detail::hex(d, 32, false);
}

inline std::string hmacSha256HexUpper(const std::string &key, const std::string &msg) {
  using namespace tuya_sign_detail;
  uint8_t k[64] = {0};
  if (key.size() > 64) sha256(key, k);
  else for (size_t i = 0; i < key.size(); i++) k[i] = (uint8_t)key[i];
  uint8_t ipad[64], opad[64];
  for (int i = 0; i < 64; i++) { ipad[i] = k[i] ^ 0x36; opad[i] = k[i] ^ 0x5c; }
  uint8_t inner[32], out[32];
  Sha256 a; a.update(ipad, 64); a.update((const uint8_t *)msg.data(), msg.size()); a.final(inner);
  Sha256 b; b.update(opad, 64); b.update(inner, 32); b.final(out);
  return hex(out, 32, true);
}

inline std::string tuyaSign(const std::string &clientId, const std::string &secret, const std::string &token,
                            const std::string &tMs, const char *method, const std::string &pathAndQuery,
                            const std::string &body) {
  std::string stringToSign = std::string(method) + "\n" + sha256Hex(body) + "\n\n" + pathAndQuery;
  return hmacSha256HexUpper(secret, clientId + token + tMs + stringToSign);
}
