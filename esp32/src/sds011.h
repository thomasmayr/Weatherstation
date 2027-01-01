#pragma once

#include <stddef.h>
#include <stdint.h>

// Incrementally decode SDS011 active-report frames from a UART byte stream.
// A frame is AA C0, PM2.5 low/high, PM10 low/high, two device-ID bytes,
// checksum, AB. Each unsigned PM value is in tenths of a microgram per m3.
class SDS011FrameReader {
 public:
  // Feed one byte at a time. Return true and update both outputs only when a
  // complete frame with a valid type, checksum, and trailer has been received.
  bool feed(uint8_t byte, float& pm25, float& pm10) {
    if (size_ == 0 && byte != 0xAA) {
      return false;
    }

    frame_[size_++] = byte;
    if (size_ < sizeof(frame_)) {
      return false;
    }

    // The checksum is the low byte of the sum of bytes 2..7, including ID.
    uint8_t checksum = 0;
    for (size_t i = 2; i < 8; ++i) {
      checksum += frame_[i];
    }

    if (frame_[1] == 0xC0 && frame_[9] == 0xAB &&
        checksum == frame_[8]) {
      // Combine each little-endian pair and convert tenths to ug/m3.
      pm25 = (static_cast<uint16_t>(frame_[2]) |
              (static_cast<uint16_t>(frame_[3]) << 8)) / 10.0F;
      pm10 = (static_cast<uint16_t>(frame_[4]) |
              (static_cast<uint16_t>(frame_[5]) << 8)) / 10.0F;
      size_ = 0;
      return true;
    }

    // Keep a possible later AA header after a malformed frame, allowing the
    // stream to resynchronize without discarding the start of the next frame.
    size_t next = 1;
    while (next < sizeof(frame_) && frame_[next] != 0xAA) {
      ++next;
    }
    size_ = sizeof(frame_) - next;
    for (size_t i = 0; i < size_; ++i) {
      frame_[i] = frame_[next + i];
    }
    return false;
  }

 private:
  uint8_t frame_[10] = {};
  size_t size_ = 0;
};
