"""Time entities for the MOES TPP05 Panel assistant schedule."""
from __future__ import annotations

from datetime import time

from homeassistant.components.time import TimeEntity
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator
from .entity import Tpp05Entity

# Panel stores schedule bounds as minutes since midnight (Kyiv local time).
SCHEDULE_TIMES: tuple[tuple[str, str, str], ...] = (
    ("assist_start", "Асистент: початок", "mdi:clock-start"),
    ("assist_end", "Асистент: кінець", "mdi:clock-end"),
)


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(
        Tpp05ScheduleTime(coordinator, key, name, icon)
        for key, name, icon in SCHEDULE_TIMES
    )


class Tpp05ScheduleTime(Tpp05Entity, TimeEntity):
    """Schedule bound exposed as a time of day."""

    def __init__(
        self, coordinator: Tpp05Coordinator, key: str, name: str, icon: str
    ) -> None:
        super().__init__(coordinator, key)
        self._setting_key = key
        self._attr_name = name
        self._attr_icon = icon

    @property
    def native_value(self) -> time | None:
        raw = self.coordinator.data["settings"].get(self._setting_key)
        try:
            minutes = int(raw)
        except (TypeError, ValueError):
            return None
        if not 0 <= minutes < 24 * 60:
            return None
        return time(hour=minutes // 60, minute=minutes % 60)

    async def async_set_value(self, value: time) -> None:
        await self.coordinator.async_set_setting(
            self._setting_key, value.hour * 60 + value.minute
        )
