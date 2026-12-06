#include "max17048.h"

#include "esphome/core/log.h"
#include "battery_level.h"

namespace esphome {
namespace max17048 {

static const char *const TAG = "max17048";

// MAX17048/49 register map (Maxim datasheet).
static const uint8_t REG_VCELL = 0x02;
static const uint8_t REG_SOC = 0x04;
static const uint8_t REG_VERSION = 0x08;
static const uint8_t REG_CRATE = 0x16;
static const uint8_t REG_STATUS = 0x1A;  // high byte bit 0 = RI: the gauge (re)started - its supply from the cell dipped   // signed, 0.208 %/hour per LSB: > 0 = charging

bool MAX17048Component::read_word_(uint8_t reg, uint16_t &value) {
  uint8_t buf[2];
  const i2c::ErrorCode err = this->read_register(reg, buf, 2);
  if (err != i2c::ERROR_OK) {
    // the kind of failure tells a loose wire / busy bus (no ack, timeout) from noise - see i2c::ErrorCode
    ESP_LOGW(TAG, "I2C read of register 0x%02X failed (error %d)", reg, (int) err);
    return false;
  }
  value = (static_cast<uint16_t>(buf[0]) << 8) | buf[1];
  return true;
}

void MAX17048Component::setup() {
  uint16_t version = 0;
  if (!this->read_word_(REG_VERSION, version)) {
    // Not marked failed: one missed read at boot (pull-ups just powered, gauge just reset after a flat battery)
    // would otherwise leave the battery % empty until the next restart. update() keeps trying.
    ESP_LOGW(TAG, "No answer from MAX17048 at start - trying again every update");
    this->status_set_warning();
    return;
  }
  ESP_LOGCONFIG(TAG, "MAX17048 detected, version register: 0x%04X", version);
}

void MAX17048Component::count_() {
  uint16_t st = 0;
  if (this->read_word_(REG_STATUS, st) && (st & 0x0100)) {
    this->resets_++;
    ESP_LOGW(TAG, "Fuel gauge restarted (reset #%u): its estimate starts over from the voltage", (unsigned) this->resets_);
    st &= ~0x0100;
    const uint8_t b[2] = {static_cast<uint8_t>(st >> 8), static_cast<uint8_t>(st & 0xFF)};
    this->write_bytes(REG_STATUS, b, 2);
  }
  if (this->resets_sensor_ != nullptr) this->resets_sensor_->publish_state(this->resets_);
  if (this->misses_sensor_ != nullptr) this->misses_sensor_->publish_state(this->misses_);
}

void MAX17048Component::miss_(const char *why) {
  ESP_LOGW(TAG, "Battery reading not used: %s", why);
  this->misses_++;
  if (this->misses_sensor_ != nullptr) this->misses_sensor_->publish_state(this->misses_);
  this->status_set_warning();
}

void MAX17048Component::update() {
  // VCELL: full 16 bits, 78.125 uV per LSB (not the MAX17043's 12-bit 1.25 mV scaling). Read twice: both reads must
  // answer, be possible for a cell and agree - one odd reading (0 V, 2.4 V seen in Dec 2026) is dropped.
  uint16_t a = 0, b = 0;
  if (!this->read_word_(REG_VCELL, a) || !this->read_word_(REG_VCELL, b)) return this->miss_("no answer");
  const float va = a * 0.000078125f, vb = b * 0.000078125f;
  if (!agree(va, vb)) {
    char why[48];
    snprintf(why, sizeof why, "odd voltage %.3f / %.3f V", va, vb);
    return this->miss_(why);
  }
  this->status_clear_warning();
  const float v = (va + vb) / 2.0f;

  if (this->level_from_voltage_) {
    this->level_.add(v);
    if (this->voltage_sensor_ != nullptr) this->voltage_sensor_->publish_state(this->level_.volt);
    if (this->battery_level_sensor_ != nullptr) this->battery_level_sensor_->publish_state(this->level_.pct);
  } else {
    if (this->voltage_sensor_ != nullptr) this->voltage_sensor_->publish_state(v);
    uint16_t soc_raw = 0;   // upper byte = whole percent, lower byte = 1/256ths
    if (this->battery_level_sensor_ != nullptr && this->read_word_(REG_SOC, soc_raw))
      this->battery_level_sensor_->publish_state(std::min(100.0f, soc_raw / 256.0f));
  }

  uint16_t crate_raw = 0;   // %/hour, > 0 = charging; a real charger gives well under 200 %/h
  if (this->charge_rate_sensor_ != nullptr && this->read_word_(REG_CRATE, crate_raw)) {
    const float rate = static_cast<int16_t>(crate_raw) * 0.208f;
    if (std::abs(rate) < 200.0f) this->charge_rate_sensor_->publish_state(rate);
  }
  this->count_();
}

void MAX17048Component::dump_config() {
  ESP_LOGCONFIG(TAG, "MAX17048:");
  LOG_I2C_DEVICE(this);
  if (this->is_failed()) {
    ESP_LOGE(TAG, "  Communication with MAX17048 failed!");
  }
  LOG_SENSOR("  ", "Voltage", this->voltage_sensor_);
  LOG_SENSOR("  ", "Battery Level", this->battery_level_sensor_);
  ESP_LOGCONFIG(TAG, "  Battery level from: %s", this->level_from_voltage_ ? "the voltage" : "the gauge's estimate");
}

}  // namespace max17048
}  // namespace esphome
