import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import uart
from esphome.const import CONF_ID, CONF_TIMEOUT, CONF_TRIGGER_ID

DEPENDENCIES = ["uart"]
AUTO_LOAD = ["binary_sensor", "sensor", "text_sensor"]

CONF_CBME80_ID = "cbme80_id"
CONF_CHECK_LRC = "check_lrc"
CONF_ON_SIGNAL_PROFILE = "on_signal_profile"

cbme80_ns = cg.esphome_ns.namespace("cbme80")
CBME80Component = cbme80_ns.class_("CBME80Component", cg.Component, uart.UARTDevice)
SignalProfileTrigger = cbme80_ns.class_(
    "SignalProfileTrigger", automation.Trigger.template(cg.std_string)
)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(CBME80Component),
            # Verify the XOR checksum sent after each <ETX>. Turn off if the
            # log shows "LRC mismatch" for every telegram.
            cv.Optional(CONF_CHECK_LRC, default=True): cv.boolean,
            # Mark the ceilometer offline and clear all readings if no valid
            # telegram arrives for this long. It reports every 15-120 s.
            cv.Optional(
                CONF_TIMEOUT, default="5min"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_ON_SIGNAL_PROFILE): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(SignalProfileTrigger)}
            ),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(uart.UART_DEVICE_SCHEMA)
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema("cbme80", require_rx=True)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    cg.add(var.set_check_lrc(config[CONF_CHECK_LRC]))
    cg.add(var.set_timeout(config[CONF_TIMEOUT]))

    for conf in config.get(CONF_ON_SIGNAL_PROFILE, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(trigger, [(cg.std_string, "x")], conf)
