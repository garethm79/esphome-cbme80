import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import text_sensor
from esphome.const import CONF_STATUS, ENTITY_CATEGORY_DIAGNOSTIC

from . import CBME80Component, CONF_CBME80_ID

CONF_FAULTS = "faults"
CONF_SKY_CONDITION = "sky_condition"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_CBME80_ID): cv.use_id(CBME80Component),
        # Raw hex status word, e.g. "0020".
        cv.Optional(CONF_STATUS): text_sensor.text_sensor_schema(
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            icon="mdi:information-outline",
        ),
        # Active status bits in words, or "None".
        cv.Optional(CONF_FAULTS): text_sensor.text_sensor_schema(
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            icon="mdi:alert-circle-outline",
        ),
        # Clear / Few / Scattered / Broken / Overcast / Obscured / Unknown.
        cv.Optional(CONF_SKY_CONDITION): text_sensor.text_sensor_schema(
            icon="mdi:weather-partly-cloudy",
        ),
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_CBME80_ID])
    if key := config.get(CONF_STATUS):
        cg.add(parent.set_status_text_sensor(await text_sensor.new_text_sensor(key)))
    if key := config.get(CONF_FAULTS):
        cg.add(parent.set_faults_text_sensor(await text_sensor.new_text_sensor(key)))
    if key := config.get(CONF_SKY_CONDITION):
        cg.add(
            parent.set_sky_condition_text_sensor(await text_sensor.new_text_sensor(key))
        )
