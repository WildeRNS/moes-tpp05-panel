"""Sensors for MOES TPP05 Panel."""
from __future__ import annotations

from dataclasses import dataclass
from typing import Any, Callable

from homeassistant.components.sensor import (
    SensorDeviceClass,
    SensorEntity,
    SensorEntityDescription,
    SensorStateClass,
)
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator
from .entity import Tpp05Entity


def _val(key: str, min_value: float | None = None) -> Callable[[dict[str, Any]], Any]:
    def getter(data: dict[str, Any]) -> Any:
        value = data["state"].get(key)
        if value is None:
            return None
        if min_value is not None and value < min_value:
            return None
        return value

    return getter


@dataclass(frozen=True, kw_only=True)
class Tpp05SensorDescription(SensorEntityDescription):
    value_fn: Callable[[dict[str, Any]], Any]


SENSORS: tuple[Tpp05SensorDescription, ...] = (
    Tpp05SensorDescription(
        key="lux",
        translation_key=None,
        name="Освітленість",
        icon="mdi:brightness-6",
        device_class=SensorDeviceClass.ILLUMINANCE,
        native_unit_of_measurement="lx",
        state_class=SensorStateClass.MEASUREMENT,
        suggested_display_precision=2,
        value_fn=_val("lux", 0),
    ),
    Tpp05SensorDescription(
        key="distance_mm",
        name="Відстань",
        icon="mdi:ruler",
        device_class=SensorDeviceClass.DISTANCE,
        native_unit_of_measurement="mm",
        state_class=SensorStateClass.MEASUREMENT,
        value_fn=_val("distance_mm", 0),
    ),
    Tpp05SensorDescription(
        key="brightness",
        name="Яскравість екрана",
        icon="mdi:brightness-6",
        state_class=SensorStateClass.MEASUREMENT,
        value_fn=_val("brightness", 0),
    ),
)


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(Tpp05Sensor(coordinator, desc) for desc in SENSORS)


class Tpp05Sensor(Tpp05Entity, SensorEntity):
    entity_description: Tpp05SensorDescription

    def __init__(self, coordinator: Tpp05Coordinator, description: Tpp05SensorDescription) -> None:
        super().__init__(coordinator, description.key)
        self.entity_description = description

    @property
    def native_value(self) -> Any:
        return self.entity_description.value_fn(self.coordinator.data)
