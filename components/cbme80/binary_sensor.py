import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.const import (
    DEVICE_CLASS_CONNECTIVITY,
    DEVICE_CLASS_PROBLEM,
    ENTITY_CATEGORY_DIAGNOSTIC,
)

from . import CBME80Component, CONF_CBME80_ID

CONF_ALARM = "alarm"
CONF_WARNING = "warning"
CONF_SOLAR_SHUTTER = "solar_shutter"
CONF_ONLINE = "online"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_CBME80_ID): cv.use_id(CBME80Component),
        # Status bit d14: measurements can't be trusted.
        cv.Optional(CONF_ALARM): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_PROBLEM,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        # Any other fault bit: measurements can still be trusted.
        cv.Optional(CONF_WARNING): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_PROBLEM,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        # Status bit d9: sun in the field of view.
        cv.Optional(CONF_SOLAR_SHUTTER): binary_sensor.binary_sensor_schema(
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            icon="mdi:weather-sunny-alert",
        ),
        # Valid telegrams are arriving.
        cv.Optional(CONF_ONLINE): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_CONNECTIVITY,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_CBME80_ID])
    if key := config.get(CONF_ALARM):
        cg.add(parent.set_alarm_binary_sensor(await binary_sensor.new_binary_sensor(key)))
    if key := config.get(CONF_WARNING):
        cg.add(parent.set_warning_binary_sensor(await binary_sensor.new_binary_sensor(key)))
    if key := config.get(CONF_SOLAR_SHUTTER):
        cg.add(
            parent.set_solar_shutter_binary_sensor(
                await binary_sensor.new_binary_sensor(key)
            )
        )
    if key := config.get(CONF_ONLINE):
        cg.add(parent.set_online_binary_sensor(await binary_sensor.new_binary_sensor(key)))
