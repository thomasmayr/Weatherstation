#include "../src/sds011.h"

#include <assert.h>
#include <math.h>

int main() {
  SDS011FrameReader reader;
  float pm25 = -1;
  float pm10 = -1;
  const uint8_t valid[] = {0xAA, 0xC0, 0x7B, 0x00, 0xC8,
                           0x01, 0x01, 0x02, 0x47, 0xAB};
  for (size_t i = 0; i < sizeof(valid) - 1; ++i) {
    assert(!reader.feed(valid[i], pm25, pm10));
  }
  assert(reader.feed(valid[9], pm25, pm10));
  assert(fabs(pm25 - 12.3F) < 0.01F);
  assert(fabs(pm10 - 45.6F) < 0.01F);

  const uint8_t bad[] = {0xAA, 0xC0, 0xAA, 0x00, 0xC8,
                         0x01, 0x01, 0x02, 0x00, 0xAB};
  for (uint8_t byte : bad) {
    assert(!reader.feed(byte, pm25, pm10));
  }
  assert(!reader.feed(0x55, pm25, pm10));
  bool received = false;
  for (uint8_t byte : valid) {
    received |= reader.feed(byte, pm25, pm10);
  }
  assert(received);
  assert(fabs(pm25 - 12.3F) < 0.01F);

  const uint8_t response[] = {0xAA, 0xC5, 0x7B, 0x00, 0xC8,
                              0x01, 0x01, 0x02, 0x47, 0xAB};
  for (uint8_t byte : response) {
    assert(!reader.feed(byte, pm25, pm10));
  }

  const uint8_t zero[] = {0xAA, 0xC0, 0, 0, 0, 0, 0, 0, 0, 0xAB};
  received = false;
  for (uint8_t byte : zero) {
    received |= reader.feed(byte, pm25, pm10);
  }
  assert(received && pm25 == 0 && pm10 == 0);
}
