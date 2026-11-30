#pragma once
// Motion sensor finder: which accelerometer / IMU (if any) sits on the I2C bus. Reads the chip's ID register at the
// usual addresses and names it - first step towards "screen on when you pick it up". Shown in Home Assistant as the
// diagnostic "Motion sensor" (board file). Only reads, writes nothing.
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

}  // namespace motion
}  // namespace noirapp
