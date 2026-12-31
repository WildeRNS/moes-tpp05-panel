"""Binary sensors for MOES TPP05 Panel."""
from __future__ import annotations

from dataclasses import dataclass
from typing import Any, Callable

from homeassistant.components.binary_sensor import (
    BinarySensorDeviceClass,
    BinarySensorEntity,
    BinarySensorEntityDescription,
)
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator
from .entity import Tpp05Entity


def _flag(key: str) -> Callable[[dict[str, Any]], bool]:
    return lambda data: bool(data["state"].get(key))


@dataclass(frozen=True, kw_only=True)
class Tpp05BinarySensorDescription(BinarySensorEntityDescription):
    value_fn: Callable[[dict[str, Any]], bool]


BINARY_SENSORS: tuple[Tpp05BinarySensorDescription, ...] = (
    Tpp05BinarySensorDescription(
        key="presence",
        name="Присутність",
        icon="mdi:account",
        value_fn=_flag("presence"),
    ),
    Tpp05BinarySensorDescription(
        key="sleeping",
        name="Екран спить",
        icon="mdi:power-sleep",
        value_fn=_flag("sleeping"),
    ),
    Tpp05BinarySensorDescription(
        key="dark",
        name="Темна тема",
        icon="mdi:theme-light-dark",
        value_fn=_flag("dark"),
    ),
    Tpp05BinarySensorDescription(
        key="wifi",
        name="Wi-Fi",
        device_class=BinarySensorDeviceClass.CONNECTIVITY,
        value_fn=_flag("wifi"),
    ),
    Tpp05BinarySensorDescription(
        key="ha_fail",
        name="Помилка зв'язку з HA",
        device_class=BinarySensorDeviceClass.PROBLEM,
        value_fn=_flag("ha_fail"),
    ),
    Tpp05BinarySensorDescription(
        key="mic_muted",
        name="Фізичний mute мікрофона",
        icon="mdi:microphone-off",
        value_fn=_flag("mic_muted"),
    ),
)


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(Tpp05BinarySensor(coordinator, desc) for desc in BINARY_SENSORS)


class Tpp05BinarySensor(Tpp05Entity, BinarySensorEntity):
    entity_description: Tpp05BinarySensorDescription

    def __init__(
        self, coordinator: Tpp05Coordinator, description: Tpp05BinarySensorDescription
    ) -> None:
        super().__init__(coordinator, description.key)
        self.entity_description = description

    @property
    def is_on(self) -> bool:
        return self.entity_description.value_fn(self.coordinator.data)
