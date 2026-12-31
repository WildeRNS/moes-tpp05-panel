"""Switches for MOES TPP05 Panel settings."""
from __future__ import annotations

from dataclasses import dataclass
from typing import Any

from homeassistant.components.switch import SwitchEntity, SwitchEntityDescription
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator
from .entity import Tpp05Entity


@dataclass(frozen=True, kw_only=True)
class Tpp05SwitchDescription(SwitchEntityDescription):
    setting_key: str


@dataclass(frozen=True, kw_only=True)
class Tpp05RelayDescription(SwitchEntityDescription):
    relay_id: int


RELAYS: tuple[Tpp05RelayDescription, ...] = (
    Tpp05RelayDescription(key="relay_1", name="Реле 1", icon="mdi:electric-switch", relay_id=1),
    Tpp05RelayDescription(key="relay_2", name="Реле 2", icon="mdi:electric-switch", relay_id=2),
)


SWITCHES: tuple[Tpp05SwitchDescription, ...] = (
    Tpp05SwitchDescription(key="auto_brightness", setting_key="auto_brightness",
                           name="Автояскравість", icon="mdi:brightness-auto"),
    Tpp05SwitchDescription(key="presence_on", setting_key="presence_on",
                           name="Сон за присутністю", icon="mdi:bed-clock"),
    Tpp05SwitchDescription(key="lux_theme", setting_key="lux_theme",
                           name="Темна тема за освітленістю", icon="mdi:theme-light-dark"),
    Tpp05SwitchDescription(key="screensaver", setting_key="screensaver",
                           name="Скрінсейвер", icon="mdi:clock-outline"),
    Tpp05SwitchDescription(key="screensaver_lux", setting_key="screensaver_lux",
                           name="Підсвітка скрінсейвера за lux", icon="mdi:brightness-auto"),
    Tpp05SwitchDescription(key="weather_on", setting_key="weather_on",
                           name="Погода на скрінсейвері", icon="mdi:weather-partly-cloudy"),
    Tpp05SwitchDescription(key="assistant_on", setting_key="assistant_on",
                           name="Голосовий асистент", icon="mdi:account-voice"),
    Tpp05SwitchDescription(key="mic_on", setting_key="mic_on",
                           name="Мікрофон", icon="mdi:microphone"),
)


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(Tpp05Switch(coordinator, desc) for desc in SWITCHES)
    async_add_entities(Tpp05RelaySwitch(coordinator, desc) for desc in RELAYS)


class Tpp05Switch(Tpp05Entity, SwitchEntity):
    entity_description: Tpp05SwitchDescription

    def __init__(self, coordinator: Tpp05Coordinator, description: Tpp05SwitchDescription) -> None:
        super().__init__(coordinator, description.key)
        self.entity_description = description

    @property
    def is_on(self) -> bool:
        return bool(self.coordinator.data["settings"].get(self.entity_description.setting_key))

    async def async_turn_on(self, **kwargs: Any) -> None:
        await self.coordinator.async_set_setting(self.entity_description.setting_key, 1)

    async def async_turn_off(self, **kwargs: Any) -> None:
        await self.coordinator.async_set_setting(self.entity_description.setting_key, 0)


class Tpp05RelaySwitch(Tpp05Entity, SwitchEntity):
    entity_description: Tpp05RelayDescription

    def __init__(self, coordinator: Tpp05Coordinator, description: Tpp05RelayDescription) -> None:
        super().__init__(coordinator, description.key)
        self.entity_description = description

    @property
    def is_on(self) -> bool:
        state = self.coordinator.data.get("state", {})
        return bool(int(state.get(f"relay{self.entity_description.relay_id}", 0)))

    async def async_turn_on(self, **kwargs: Any) -> None:
        await self.coordinator.async_control(f"relay{self.entity_description.relay_id}_on")

    async def async_turn_off(self, **kwargs: Any) -> None:
        await self.coordinator.async_control(f"relay{self.entity_description.relay_id}_off")
