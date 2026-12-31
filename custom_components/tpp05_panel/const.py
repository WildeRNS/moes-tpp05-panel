"""Constants for the MOES TPP05 Panel integration."""
from __future__ import annotations

from homeassistant.const import CONF_HOST, CONF_PORT

DOMAIN = "tpp05_panel"
DEFAULT_PORT = 8080
DEFAULT_HOST = "192.168.5.140"

PLATFORMS = ["sensor", "binary_sensor", "switch", "number", "select", "text", "button", "time", "assist_satellite"]

CONF_HAS_WEATHER_ENTITY = "weather_entity"
