"""Text entities for MOES TPP05 Panel."""
from __future__ import annotations

from homeassistant.components.text import TextEntity
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator
from .entity import Tpp05Entity


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities([Tpp05WeatherEntityText(coordinator)])


class Tpp05WeatherEntityText(Tpp05Entity, TextEntity):
    _attr_name = "Погода — сутність HA"
    _attr_icon = "mdi:weather-partly-cloudy"
    _attr_native_max = 95

    def __init__(self, coordinator: Tpp05Coordinator) -> None:
        super().__init__(coordinator, "weather_entity")

    @property
    def native_value(self) -> str | None:
        value = self.coordinator.data["settings"].get("weather_entity")
        return str(value) if value is not None else None

    async def async_set_value(self, value: str) -> None:
        await self.coordinator.async_set_setting("weather_entity", value.strip())
