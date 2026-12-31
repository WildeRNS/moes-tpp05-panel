"""Assist satellite entity for MOES TPP05 Panel.

The panel runs its own local wake word and talks to HA over the Assist
pipeline WebSocket, so this entity is the HA-side presence of that satellite:
it makes the panel visible in the Assist devices list (area, pipeline select)
while wake word selection and audio streaming stay on the panel itself.
"""
from __future__ import annotations

from homeassistant.components.assist_satellite import (
    AssistSatelliteConfiguration,
    AssistSatelliteEntity,
    AssistSatelliteEntityDescription,
)
from homeassistant.components.assist_pipeline import PipelineEvent
from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers.device_registry import DeviceInfo
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import DOMAIN
from .coordinator import Tpp05Coordinator


async def async_setup_entry(
    hass: HomeAssistant, entry, async_add_entities: AddEntitiesCallback
) -> None:
    coordinator: Tpp05Coordinator = hass.data[DOMAIN][entry.entry_id]
    async_add_entities([Tpp05AssistSatellite(coordinator)])


class Tpp05AssistSatellite(AssistSatelliteEntity):
    """Assist satellite backed by the panel's local wake word client."""

    _attr_has_entity_name = True
    _attr_name = "Асистент"
    entity_description = AssistSatelliteEntityDescription(key="assist_satellite")

    def __init__(self, coordinator: Tpp05Coordinator) -> None:
        self.coordinator = coordinator
        self._attr_unique_id = f"{coordinator.entry.entry_id}_assist_satellite"
        self._attr_device_info = DeviceInfo(
            identifiers={(DOMAIN, coordinator.entry.entry_id)},
            name="MOES TPP05 Panel",
            manufacturer="MOES",
            model="TPP05 (RK3308, 5\" touch)",
            configuration_url=coordinator.base_url,
        )
        self._satellite_config = AssistSatelliteConfiguration(
            available_wake_words=[],
            active_wake_words=[],
            max_active_wake_words=0,
        )

    @property
    def pipeline_entity_id(self) -> str | None:
        """Pipeline select entity used for the next conversation."""
        return self.coordinator.pipeline_entity_id

    @callback
    def async_get_configuration(self) -> AssistSatelliteConfiguration:
        return self._satellite_config

    async def async_set_configuration(
        self, config: AssistSatelliteConfiguration
    ) -> None:
        self._satellite_config = config

    @callback
    def on_pipeline_event(self, event: PipelineEvent) -> None:
        """The panel runs its pipeline over its own WebSocket connection."""
