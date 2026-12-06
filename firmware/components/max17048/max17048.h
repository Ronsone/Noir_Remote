#pragma once

#include "esphome/core/component.h"
#include "esphome/components/i2c/i2c.h"
#include "esphome/components/sensor/sensor.h"
#include "battery_level.h"

namespace esphome {
namespace max17048 {

// Driver for the Maxim MAX17048/MAX17049 fuel gauge.
//
// NOT register-compatible with the MAX17043/MAX17044 that ESPHome's built-in
// `max17043` component targets: the VCELL register uses the full 16 bits
// (78.125 uV/LSB) instead of a 12-bit value in the upper bits (1.25 mV/LSB,
// requiring a >>4 shift). Using the stock max17043 component against a
// MAX17048 gives a voltage reading wrong by roughly a factor of 16.
class MAX17048Component : public PollingComponent, public i2c::I2CDevice {
 public:
  void set_voltage_sensor(sensor::Sensor *s) { this->voltage_sensor_ = s; }
  void set_battery_level_sensor(sensor::Sensor *s) { this->battery_level_sensor_ = s; }
  void set_charge_rate_sensor(sensor::Sensor *s) { this->charge_rate_sensor_ = s; }
  void set_resets_sensor(sensor::Sensor *s) { this->resets_sensor_ = s; }
  void set_misses_sensor(sensor::Sensor *s) { this->misses_sensor_ = s; }
  void set_level_from_voltage(bool on) { this->level_from_voltage_ = on; }

  void setup() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

 protected:
  bool read_word_(uint8_t reg, uint16_t &value);
  void count_();
  void miss_(const char *why);   // a reading not used: counted in misses, logged with the reason   // gauge resets (STATUS.RI: its supply dipped) and missed reads, for the diagnostics

  uint32_t resets_{0}, misses_{0};
  bool level_from_voltage_{false};   // battery % from the voltage (battery_level.h) instead of the gauge's estimate
  Level level_;
  sensor::Sensor *resets_sensor_{nullptr};
  sensor::Sensor *misses_sensor_{nullptr};

  sensor::Sensor *voltage_sensor_{nullptr};
  sensor::Sensor *battery_level_sensor_{nullptr};
  sensor::Sensor *charge_rate_sensor_{nullptr};   // %/hour, > 0 = charging (register CRATE)
};

}  // namespace max17048
}  // namespace esphome
