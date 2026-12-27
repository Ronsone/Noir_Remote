#pragma once
// Motion: "screen on when you pick it up".
//  - find(): which accelerometer / IMU sits on the I2C bus (ID register at the usual addresses) - Home Assistant shows
//    it as the diagnostic "Motion sensor". Only reads.
//  - moved(): a LIS3DH / LIS2DH12 (the Rev6 has one at 0x19) set up once as a motion detector - 10 Hz low-power,
//    gravity filtered out, a jolt above ~130 mg on any axis - and asked every 100 ms whether it moved. The board calls
//    it and wakes the screen (as a touch does); moving it keeps the screen on.
#include "core.h"
namespace noirapp {
namespace motion {

struct Known { uint8_t addr, reg, id; const char *name; };
inline const Known *table(size_t &n) {
  static const Known k[] = {
      {0x18, 0x0F, 0x33, "LIS3DH/LIS2DH12"}, {0x19, 0x0F, 0x33, "LIS3DH/LIS2DH12"},
      {0x18, 0x0F, 0x44, "LIS2DW12"},        {0x19, 0x0F, 0x44, "LIS2DW12"},
      {0x18, 0x00, 0x13, "BMA423"},          {0x19, 0x00, 0x13, "BMA423"},
      {0x18, 0x00, 0xF9, "BMA400"},          {0x14, 0x00, 0x90, "BMA400"},
      {0x12, 0x00, 0xE7, "QMA7981"},         {0x13, 0x00, 0xE7, "QMA7981"},
      {0x68, 0x75, 0x68, "MPU6050"},         {0x69, 0x75, 0x68, "MPU6050"},
      {0x68, 0x75, 0x70, "MPU6500"},         {0x68, 0x75, 0x67, "ICM-42670"}, {0x69, 0x75, 0x67, "ICM-42670"},
      {0x68, 0x00, 0xD1, "BMI160"},          {0x69, 0x00, 0xD1, "BMI160"},
      {0x68, 0x00, 0x24, "BMI270"},          {0x69, 0x00, 0x24, "BMI270"},
      {0x68, 0x00, 0x43, "BMI323"},          {0x69, 0x00, 0x43, "BMI323"},
      {0x6A, 0x00, 0x05, "QMI8658"},         {0x6B, 0x00, 0x05, "QMI8658"},
      {0x6A, 0x0F, 0x69, "LSM6DS3"},         {0x6B, 0x0F, 0x69, "LSM6DS3"},
      {0x6A, 0x0F, 0x6A, "LSM6DS3TR-C"},     {0x6B, 0x0F, 0x6A, "LSM6DS3TR-C"},
      {0x6A, 0x0F, 0x6C, "LSM6DSO"},         {0x6B, 0x0F, 0x6C, "LSM6DSO"},
      {0x6A, 0x0F, 0x70, "LSM6DSV"},         {0x6B, 0x0F, 0x70, "LSM6DSV"},
  };
  n = sizeof(k) / sizeof(k[0]);
  return k;
}

// "LIS2DH12 @0x19" | "unknown chip @0x6A (id 0x00=..)" | "none" - plus every other address that answers
template <typename Bus> inline std::string find(Bus *bus) {
  if (bus == nullptr) return "no I2C";
  size_t n = 0;
  const Known *k = table(n);
  std::string out;
  for (size_t i = 0; i < n; i++) {
    uint8_t v = 0;
    if (bus->write_readv(k[i].addr, &k[i].reg, 1, &v, 1) != esphome::i2c::ERROR_OK || v != k[i].id) continue;
    char b[48];
    snprintf(b, sizeof(b), "%s @0x%02X", k[i].name, k[i].addr);
    if (out.find(b) == std::string::npos) out += (out.empty() ? "" : ", ") + std::string(b);
  }
  std::string seen;   // all addresses that answer, for a chip not in the table
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (bus->write_readv(a, nullptr, 0, nullptr, 0) != esphome::i2c::ERROR_OK) continue;
    char b[8];
    snprintf(b, sizeof(b), "%s0x%02X", seen.empty() ? "" : " ", a);
    seen += b;
  }
  return (out.empty() ? std::string("none known") : out) + " | bus: " + seen;
}

// LIS3DH / LIS2DH12 as a motion detector (registers from the ST datasheets)
struct Lis { int addr{-1}; bool tried{false}; };
inline Lis &lis() { static Lis l; return l; }
template <typename Bus> inline bool reg_(Bus *bus, uint8_t a, uint8_t r, uint8_t v) {
  const uint8_t b[2] = {r, v};
  return bus->write_readv(a, b, 2, nullptr, 0) == esphome::i2c::ERROR_OK;
}
template <typename Bus> inline bool start_(Bus *bus) {
  Lis &l = lis();
  l.tried = true;
  for (uint8_t a : {(uint8_t) 0x19, (uint8_t) 0x18}) {
    uint8_t who = 0, r = 0x0F;
    if (bus->write_readv(a, &r, 1, &who, 1) != esphome::i2c::ERROR_OK || who != 0x33) continue;
    const bool ok = reg_(bus, a, 0x20, 0x2F)      // CTRL_REG1: 10 Hz, low power, X Y Z on
                    && reg_(bus, a, 0x21, 0x01)   // CTRL_REG2: high-pass (no gravity) for interrupt 1
                    && reg_(bus, a, 0x22, 0x40)   // CTRL_REG3: interrupt 1 also on the INT1 pin
                    && reg_(bus, a, 0x23, 0x00)   // CTRL_REG4: +-2 g
                    && reg_(bus, a, 0x24, 0x08)   // CTRL_REG5: latch interrupt 1 until INT1_SRC is read
                    && reg_(bus, a, 0x25, 0x02)   // CTRL_REG6: INT pins active low (ext1 wakes on low, like the charger)
                    && reg_(bus, a, 0x32, 0x08)   // INT1_THS: 8 x 16 mg = ~130 mg
                    && reg_(bus, a, 0x33, 0x00)   // INT1_DURATION: at once
                    && reg_(bus, a, 0x30, 0x2A);  // INT1_CFG: X, Y or Z high
    uint8_t ref = 0x26, junk = 0;
    bus->write_readv(a, &ref, 1, &junk, 1);       // REFERENCE read: resets the high-pass filter
    if (ok) { l.addr = a; ESP_LOGI("noir", "Motion: LIS3DH/LIS2DH12 at 0x%02X - screen on when picked up", a); }
    return ok;
  }
  return false;
}
// before an idle sleep: read INT1_SRC (clears the latch, INT1 high again) and reset the high-pass filter
template <typename Bus> inline void arm(Bus *bus) {
  Lis &l = lis();
  if (bus == nullptr) return;
  if (l.addr < 0) { if (!l.tried) start_(bus); if (l.addr < 0) return; }
  uint8_t r = 0x31, src = 0, ref = 0x26, junk = 0;
  bus->write_readv((uint8_t) l.addr, &r, 1, &src, 1);
  bus->write_readv((uint8_t) l.addr, &ref, 1, &junk, 1);
}
// true once per movement
template <typename Bus> inline bool moved(Bus *bus) {
  Lis &l = lis();
  if (bus == nullptr) return false;
  if (l.addr < 0) { if (!l.tried) start_(bus); return false; }
  uint8_t r = 0x31, src = 0;   // INT1_SRC: bit 6 = an event (reading it clears the latch)
  if (bus->write_readv((uint8_t) l.addr, &r, 1, &src, 1) != esphome::i2c::ERROR_OK) return false;
  return (src & 0x40) != 0;
}

}  // namespace motion
}  // namespace noirapp
