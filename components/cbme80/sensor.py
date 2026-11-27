import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import (
    DEVICE_CLASS_DISTANCE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    UNIT_METER,
)

from . import CBME80Component, CONF_CBME80_ID

CONF_VERTICAL_VISIBILITY = "vertical_visibility"
CONF_MEASURING_RANGE = "measuring_range"
CONF_TOTAL_AMOUNT = "total_amount"
CONF_CLOUD_CEILING = "cloud_ceiling"

NUM_CLOUDS = 3
NUM_LAYERS = 4
UNIT_OKTAS = "/8"

HEIGHT_SCHEMA = sensor.sensor_schema(
    unit_of_measurement=UNIT_METER,
    accuracy_decimals=0,
    device_class=DEVICE_CLASS_DISTANCE,
    state_class=STATE_CLASS_MEASUREMENT,
    icon="mdi:weather-cloudy",
)

AMOUNT_SCHEMA = sensor.sensor_schema(
    unit_of_measurement=UNIT_OKTAS,
    accuracy_decimals=0,
    state_class=STATE_CLASS_MEASUREMENT,
    icon="mdi:weather-partly-cloudy",
)


def cloud_key(i, field):
    return f"cloud_{i + 1}_{field}"


def layer_key(i, field):
    return f"layer_{i + 1}_{field}"


_schema = {
    cv.GenerateID(CONF_CBME80_ID): cv.use_id(CBME80Component),
    cv.Optional(CONF_VERTICAL_VISIBILITY): HEIGHT_SCHEMA,
    cv.Optional(CONF_MEASURING_RANGE): sensor.sensor_schema(
        unit_of_measurement=UNIT_METER,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_DISTANCE,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        icon="mdi:arrow-expand-vertical",
    ),
    cv.Optional(CONF_TOTAL_AMOUNT): AMOUNT_SCHEMA,
    # Lowest broken/overcast layer, or vertical visibility when obscured.
    cv.Optional(CONF_CLOUD_CEILING): sensor.sensor_schema(
        unit_of_measurement=UNIT_METER,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_DISTANCE,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:arrow-collapse-up",
    ),
}
for _i in range(NUM_CLOUDS):
    _schema[cv.Optional(cloud_key(_i, "height"))] = HEIGHT_SCHEMA
    _schema[cv.Optional(cloud_key(_i, "depth"))] = HEIGHT_SCHEMA
for _i in range(NUM_LAYERS):
    _schema[cv.Optional(layer_key(_i, "height"))] = HEIGHT_SCHEMA
    _schema[cv.Optional(layer_key(_i, "amount"))] = AMOUNT_SCHEMA

CONFIG_SCHEMA = cv.Schema(_schema)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_CBME80_ID])

    for i in range(NUM_CLOUDS):
        if key := config.get(cloud_key(i, "height")):
            cg.add(parent.set_cloud_height_sensor(i, await sensor.new_sensor(key)))
        if key := config.get(cloud_key(i, "depth")):
            cg.add(parent.set_cloud_depth_sensor(i, await sensor.new_sensor(key)))

    for i in range(NUM_LAYERS):
        if key := config.get(layer_key(i, "height")):
            cg.add(parent.set_layer_height_sensor(i, await sensor.new_sensor(key)))
        if key := config.get(layer_key(i, "amount")):
            cg.add(parent.set_layer_amount_sensor(i, await sensor.new_sensor(key)))

    if key := config.get(CONF_VERTICAL_VISIBILITY):
        cg.add(parent.set_vertical_visibility_sensor(await sensor.new_sensor(key)))
    if key := config.get(CONF_MEASURING_RANGE):
        cg.add(parent.set_measuring_range_sensor(await sensor.new_sensor(key)))
    if key := config.get(CONF_TOTAL_AMOUNT):
        cg.add(parent.set_total_amount_sensor(await sensor.new_sensor(key)))
    if key := config.get(CONF_CLOUD_CEILING):
        cg.add(parent.set_cloud_ceiling_sensor(await sensor.new_sensor(key)))
