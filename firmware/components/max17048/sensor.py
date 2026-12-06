import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import i2c, sensor
from esphome.const import (
    CONF_BATTERY_LEVEL,
    CONF_ID,
    CONF_VOLTAGE,
    DEVICE_CLASS_BATTERY,
    DEVICE_CLASS_VOLTAGE,
    STATE_CLASS_MEASUREMENT,
    UNIT_PERCENT,
    UNIT_VOLT,
)

CODEOWNERS = ["@your-github-handle"]
DEPENDENCIES = ["i2c"]

max17048_ns = cg.esphome_ns.namespace("max17048")
MAX17048Component = max17048_ns.class_("MAX17048Component", cg.PollingComponent, i2c.I2CDevice)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(MAX17048Component),
            cv.Optional(CONF_VOLTAGE): sensor.sensor_schema(
                unit_of_measurement=UNIT_VOLT,
                accuracy_decimals=3,
                device_class=DEVICE_CLASS_VOLTAGE,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            # charge rate in %/hour (register CRATE): > 0 while the battery is charging
            cv.Optional("charge_rate"): sensor.sensor_schema(
                unit_of_measurement="%/h",
                accuracy_decimals=1,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            # diagnostics: how often the gauge restarted (its supply dipped) / did not answer since boot
            cv.Optional("resets"): sensor.sensor_schema(accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
            # battery % from the cell voltage (battery_level.h) instead of the gauge's own estimate
            cv.Optional("level_from_voltage", default=False): cv.boolean,
            cv.Optional("misses"): sensor.sensor_schema(accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
            cv.Optional(CONF_BATTERY_LEVEL): sensor.sensor_schema(
                unit_of_measurement=UNIT_PERCENT,
                accuracy_decimals=1,
                device_class=DEVICE_CLASS_BATTERY,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
        }
    )
    .extend(cv.polling_component_schema("60s"))
    .extend(i2c.i2c_device_schema(0x36))
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await i2c.register_i2c_device(var, config)

    cg.add(var.set_level_from_voltage(config["level_from_voltage"]))

    if CONF_VOLTAGE in config:
        sens = await sensor.new_sensor(config[CONF_VOLTAGE])
        cg.add(var.set_voltage_sensor(sens))

    if CONF_BATTERY_LEVEL in config:
        sens = await sensor.new_sensor(config[CONF_BATTERY_LEVEL])
        cg.add(var.set_battery_level_sensor(sens))

    if "charge_rate" in config:
        sens = await sensor.new_sensor(config["charge_rate"])
        cg.add(var.set_charge_rate_sensor(sens))

    for key, setter in (("resets", var.set_resets_sensor), ("misses", var.set_misses_sensor)):
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(setter(sens))
