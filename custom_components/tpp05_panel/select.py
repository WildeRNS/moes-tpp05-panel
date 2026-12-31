"""Select entities for MOES TPP05 Panel."""
from __future__ import annotations

from homeassistant.components.assist_pipeline.select import AssistPipelineSelect
from homeassistant.components.select import SelectEntity, SelectEntityDescription
from homeassistant.const import EntityCategory
from homeassistant.core import HomeAssistant
from homeassistant.helpers.device_registry import DeviceInfo
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator
from .entity import Tpp05Entity

THEME_OPTIONS = ["auto", "light", "dark"]
PRESENCE_OPTIONS = {0: "Приглушити", 1: "Вимкнути підсвітку"}


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities([
        Tpp05ThemeSelect(coordinator),
        Tpp05PresenceActionSelect(coordinator),
        Tpp05PipelineSelect(coordinator),
    ])


class Tpp05ThemeSelect(Tpp05Entity, SelectEntity):
    _attr_name = "Режим теми"
    _attr_icon = "mdi:theme-light-dark"

    def __init__(self, coordinator: Tpp05Coordinator) -> None:
        super().__init__(coordinator, "theme_mode")

    @property
    def options(self) -> list[str]:
        return THEME_OPTIONS

    @property
    def current_option(self) -> str | None:
        mode = self.coordinator.data["settings"].get("theme_mode")
        return mode if mode in THEME_OPTIONS else None

    async def async_select_option(self, option: str) -> None:
        await self.coordinator.async_set_setting("theme_mode", option)


class Tpp05PresenceActionSelect(Tpp05Entity, SelectEntity):
    _attr_name = "Дія без присутності"
    _attr_icon = "mdi:monitor-off"

    def __init__(self, coordinator: Tpp05Coordinator) -> None:
        super().__init__(coordinator, "presence_action")

    @property
    def options(self) -> list[str]:
        return list(PRESENCE_OPTIONS.values())

    @property
    def current_option(self) -> str | None:
        value = self.coordinator.data["settings"].get("presence_action")
        return PRESENCE_OPTIONS.get(value)

    async def async_select_option(self, option: str) -> None:
        for value, label in PRESENCE_OPTIONS.items():
            if label == option:
                await self.coordinator.async_set_setting("presence_action", value)
                return


class Tpp05PipelineSelect(AssistPipelineSelect):
    """Assist pipeline selector for the panel (ESPHome-style 'Assistant' select)."""

    entity_description = SelectEntityDescription(
        key="pipeline",
        name="Мовний асистент",
        entity_category=EntityCategory.CONFIG,
    )
    _attr_name = "Мовний асистент"
    _attr_icon = "mdi:robot"
    _attr_has_entity_name = True

    def __init__(self, coordinator: Tpp05Coordinator) -> None:
        self._coordinator = coordinator
        super().__init__(coordinator.hass, DOMAIN, coordinator.entry.entry_id, index=0)
        self._attr_device_info = DeviceInfo(
            identifiers={(DOMAIN, coordinator.entry.entry_id)},
            name="MOES TPP05 Panel",
            manufacturer="MOES",
            model="TPP05 (RK3308, 5\" touch)",
            configuration_url=coordinator.base_url,
        )

    async def async_added_to_hass(self) -> None:
        await super().async_added_to_hass()
        self._coordinator.pipeline_select = self
        self._coordinator.pipeline_entity_id = self.entity_id
        await self._coordinator.async_sync_pipeline()

    async def async_select_option(self, option: str) -> None:
        await super().async_select_option(option)
        await self._coordinator.async_sync_pipeline()
