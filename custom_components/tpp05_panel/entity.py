"""Base entity for MOES TPP05 Panel."""
from __future__ import annotations

from homeassistant.helpers.device_registry import DeviceInfo
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from .const import DOMAIN
from .coordinator import Tpp05Coordinator


class Tpp05Entity(CoordinatorEntity[Tpp05Coordinator]):
    """Base entity with common device info / unique id."""

    _attr_has_entity_name = True

    def __init__(self, coordinator: Tpp05Coordinator, key: str) -> None:
        super().__init__(coordinator)
        self._attr_unique_id = f"{coordinator.entry.entry_id}_{key}"
        self._attr_device_info = DeviceInfo(
            identifiers={(DOMAIN, coordinator.entry.entry_id)},
            name="MOES TPP05 Panel",
            manufacturer="MOES",
            model="TPP05 (RK3308, 5\" touch)",
            configuration_url=coordinator.base_url,
        )
