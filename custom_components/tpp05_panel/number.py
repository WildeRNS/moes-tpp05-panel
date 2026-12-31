"""Number entities for MOES TPP05 Panel settings."""
from __future__ import annotations

from dataclasses import dataclass
from typing import Any

from homeassistant.components.number import NumberEntity, NumberEntityDescription, NumberMode
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator
from .entity import Tpp05Entity


@dataclass(frozen=True, kw_only=True)
class Tpp05NumberDescription(NumberEntityDescription):
    setting_key: str
    centilux: bool = False


NUMBERS: tuple[Tpp05NumberDescription, ...] = (
    Tpp05NumberDescription(key="bright_min", setting_key="bright_min",
                           name="Мінімальна яскравість", icon="mdi:brightness-5",
                           native_min_value=5, native_max_value=255, native_step=1,
                           native_unit_of_measurement="", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="bright_max", setting_key="bright_max",
                           name="Максимальна яскравість", icon="mdi:brightness-7",
                           native_min_value=5, native_max_value=255, native_step=1,
                           native_unit_of_measurement="", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="presence_dim", setting_key="presence_dim",
                           name="Яскравість у сні", icon="mdi:brightness-4",
                           native_min_value=0, native_max_value=128, native_step=1,
                           native_unit_of_measurement="", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="presence_timeout", setting_key="presence_timeout",
                           name="Час без присутності", icon="mdi:timer-outline",
                           native_min_value=5, native_max_value=3600, native_step=1,
                           native_unit_of_measurement="s", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="presence_dist", setting_key="presence_dist",
                           name="Поріг відстані", icon="mdi:ruler",
                           native_min_value=200, native_max_value=4000, native_step=10,
                           native_unit_of_measurement="mm", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="lux_theme_thresh", setting_key="lux_theme_thresh",
                           name="Поріг темної теми", icon="mdi:brightness-6",
                           native_min_value=0.01, native_max_value=1000.0, native_step=0.01,
                           native_unit_of_measurement="lx", mode=NumberMode.BOX, centilux=True),
    Tpp05NumberDescription(key="lux_bright_max", setting_key="lux_bright_max",
                           name="Повна яскравість при", icon="mdi:brightness-7",
                           native_min_value=0.10, native_max_value=1000.0, native_step=0.01,
                           native_unit_of_measurement="lx", mode=NumberMode.BOX, centilux=True),
    Tpp05NumberDescription(key="screensaver_lux_min", setting_key="screensaver_lux_min",
                           name="Скрінсейвер: нижній поріг", icon="mdi:brightness-5",
                           native_min_value=0.0, native_max_value=999.99, native_step=0.01,
                           native_unit_of_measurement="lx", mode=NumberMode.BOX, centilux=True),
    Tpp05NumberDescription(key="screensaver_lux_max", setting_key="screensaver_lux_max",
                           name="Скрінсейвер: верхній поріг", icon="mdi:brightness-7",
                           native_min_value=0.01, native_max_value=1000.0, native_step=0.01,
                           native_unit_of_measurement="lx", mode=NumberMode.BOX, centilux=True),
    Tpp05NumberDescription(key="screensaver_bright_min", setting_key="screensaver_bright_min",
                           name="Скрінсейвер: мін. яскравість", icon="mdi:brightness-4",
                           native_min_value=0, native_max_value=128, native_step=1,
                           native_unit_of_measurement="", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="bg_opa_dark", setting_key="bg_opa_dark",
                           name="Фон: непрозорість (темна тема)", icon="mdi:opacity",
                           native_min_value=0, native_max_value=100, native_step=1,
                           native_unit_of_measurement="%", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="bg_opa_light", setting_key="bg_opa_light",
                           name="Фон: непрозорість (світла тема)", icon="mdi:opacity",
                           native_min_value=0, native_max_value=100, native_step=1,
                           native_unit_of_measurement="%", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="card_opa_dark", setting_key="card_opa_dark",
                           name="Вікна: непрозорість (темна тема)", icon="mdi:opacity",
                           native_min_value=0, native_max_value=100, native_step=1,
                           native_unit_of_measurement="%", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="card_opa_light", setting_key="card_opa_light",
                           name="Вікна: непрозорість (світла тема)", icon="mdi:opacity",
                           native_min_value=0, native_max_value=100, native_step=1,
                           native_unit_of_measurement="%", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="overlay_return_sec", setting_key="overlay_return_sec",
                           name="Вікна: час повернення", icon="mdi:timer-sand",
                           native_min_value=0, native_max_value=3600, native_step=1,
                           native_unit_of_measurement="s", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="overlay_hold_dist_mm", setting_key="overlay_hold_dist_mm",
                           name="Вікна: утримувати, якщо відстань ≤", icon="mdi:account-eye",
                           native_min_value=0, native_max_value=4000, native_step=10,
                           native_unit_of_measurement="mm", mode=NumberMode.BOX),
    Tpp05NumberDescription(key="volume", setting_key="volume",
                           name="Гучність асистента", icon="mdi:volume-high",
                           native_min_value=0, native_max_value=100, native_step=1,
                           native_unit_of_measurement="%", mode=NumberMode.BOX),
)


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(Tpp05Number(coordinator, desc) for desc in NUMBERS)


class Tpp05Number(Tpp05Entity, NumberEntity):
    entity_description: Tpp05NumberDescription

    def __init__(self, coordinator: Tpp05Coordinator, description: Tpp05NumberDescription) -> None:
        super().__init__(coordinator, description.key)
        self.entity_description = description

    @property
    def native_value(self) -> float | None:
        value = self.coordinator.data["settings"].get(self.entity_description.setting_key)
        return float(value) if value is not None else None

    async def async_set_native_value(self, value: float) -> None:
        if self.entity_description.centilux:
            payload: int | float | str = f"{value:.2f}"
        else:
            payload = int(round(value))
        await self.coordinator.async_set_setting(self.entity_description.setting_key, payload)
