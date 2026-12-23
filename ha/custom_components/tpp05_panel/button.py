"""Buttons for MOES TPP05 Panel."""
from __future__ import annotations

from dataclasses import dataclass

from homeassistant.components.button import ButtonEntity, ButtonEntityDescription
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator
from .entity import Tpp05Entity


@dataclass(frozen=True, kw_only=True)
class Tpp05ButtonDescription(ButtonEntityDescription):
    action: str


BUTTONS: tuple[Tpp05ButtonDescription, ...] = (
    Tpp05ButtonDescription(key="wake", name="Пробудити екран", icon="mdi:monitor-shimmer",
                           action="wake"),
    Tpp05ButtonDescription(key="theme_toggle", name="Перемкнути тему", icon="mdi:theme-light-dark",
                           action="theme_toggle"),
)


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(Tpp05Button(coordinator, desc) for desc in BUTTONS)


class Tpp05Button(Tpp05Entity, ButtonEntity):
    entity_description: Tpp05ButtonDescription

    def __init__(self, coordinator: Tpp05Coordinator, description: Tpp05ButtonDescription) -> None:
        super().__init__(coordinator, description.key)
        self.entity_description = description

    async def async_press(self) -> None:
        await self.coordinator.async_control(self.entity_description.action)
