"""wmbox: liczniki wM-Bus konfigurowane w panelu www (bez kompilacji)."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import time as time_
from esphome.components.esp32 import add_idf_sdkconfig_option, include_builtin_idf_component
from esphome.const import CONF_ID, CONF_TIME_ID, CONF_TRIGGER_ID

from ..wmbus_radio import RadioComponent

DEPENDENCIES = ["wmbus_radio", "wmbus_common", "web_server_base", "wifi", "time"]
AUTO_LOAD = ["json"]

CONF_RADIO_ID = "radio_id"
CONF_MAX_METERS = "max_meters"
CONF_ON_TELEGRAM = "on_telegram"

wmbox_ns = cg.esphome_ns.namespace("wmbox")
WmboxComponent = wmbox_ns.class_("WmboxComponent", cg.Component)
TelegramTrigger = wmbox_ns.class_(
    "TelegramTrigger", automation.Trigger.template(cg.std_string)
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(WmboxComponent),
        cv.GenerateID(CONF_RADIO_ID): cv.use_id(RadioComponent),
        # czas lokalny do zamykania dni historii (w wmbox.yaml: sntp_time)
        cv.Required(CONF_TIME_ID): cv.use_id(time_.RealTimeClock),
        cv.Optional(CONF_MAX_METERS, default=16): cv.int_range(min=1, max=32),
        cv.Optional(CONF_ON_TELEGRAM): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(TelegramTrigger)}
        ),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    radio = await cg.get_variable(config[CONF_RADIO_ID])
    cg.add(var.set_radio(radio))
    cg.add(var.set_max_meters(config[CONF_MAX_METERS]))
    clock = await cg.get_variable(config[CONF_TIME_ID])
    cg.add(var.set_time(clock))
    # Home Assistant przez MQTT (esp-mqtt z ESP-IDF; wyłączany domyślnie przez ESPHome)
    include_builtin_idf_component("mqtt")
    # Zadanie esp-mqtt wysyła jedną wiadomość z kolejki na obieg i potem czeka na dane z brokera do
    # MQTT_POLL_READ_TIMEOUT_MS (domyślnie 1000 ms). Wartości idą z QoS 0 (bez odpowiedzi brokera), więc przy
    # 1000 ms wychodziłaby najwyżej jedna na sekundę, a status "offline" przy wyłączaniu mógłby nie zdążyć.
    add_idf_sdkconfig_option("CONFIG_MQTT_USE_CUSTOM_CONFIG", True)
    add_idf_sdkconfig_option("CONFIG_MQTT_POLL_READ_TIMEOUT_MS", 50)
    # Blynk przez MQTT z TLS (mqtts://blynk.cloud:8883): certyfikaty serwera sprawdzane pakietem CA z ESP-IDF
    add_idf_sdkconfig_option("CONFIG_MBEDTLS_CERTIFICATE_BUNDLE", True)
    add_idf_sdkconfig_option("CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL", True)

    for conf in config.get(CONF_ON_TELEGRAM, []):
        trig = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(trig, [(cg.std_string, "media")], conf)
