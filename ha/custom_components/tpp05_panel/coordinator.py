"""Data update coordinator for MOES TPP05 Panel."""
from __future__ import annotations

import asyncio
import logging
from datetime import timedelta
from typing import Any

import aiohttp

from homeassistant.config_entries import ConfigEntry
from homeassistant.const import CONF_HOST, CONF_PORT
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.update_coordinator import DataUpdateCoordinator, UpdateFailed

from .const import DEFAULT_PORT, DOMAIN

_LOGGER = logging.getLogger(__name__)

UPDATE_INTERVAL = timedelta(seconds=3)
REQUEST_TIMEOUT = aiohttp.ClientTimeout(total=5)


class Tpp05Coordinator(DataUpdateCoordinator[dict[str, Any]]):
    """Poll /state and /api/settings from the panel."""

    def __init__(self, hass: HomeAssistant, entry: ConfigEntry) -> None:
        self.entry = entry
        self.host: str = entry.data[CONF_HOST]
        self.port: int = int(entry.data.get(CONF_PORT, DEFAULT_PORT))
        self.base_url = f"http://{self.host}:{self.port}"
        self._session = async_get_clientsession(hass)
        super().__init__(
            hass,
            _LOGGER,
            name=f"{DOMAIN}_{entry.entry_id}",
            update_interval=UPDATE_INTERVAL,
        )

    async def _get_json(self, path: str) -> dict[str, Any]:
        async with self._session.get(f"{self.base_url}{path}", timeout=REQUEST_TIMEOUT) as resp:
            resp.raise_for_status()
            data = await resp.json(content_type=None)
            if not isinstance(data, dict):
                raise ValueError("expected a JSON object")
            return data

    async def _async_update_data(self) -> dict[str, Any]:
        try:
            state, settings = await asyncio.gather(
                self._get_json("/state"),
                self._get_json("/api/settings"),
            )
        except (aiohttp.ClientError, asyncio.TimeoutError, ValueError) as err:
            raise UpdateFailed(f"Panel at {self.base_url} is unreachable: {err}") from err
        return {"state": state, "settings": settings}

    async def async_post(self, path: str, payload: dict[str, Any]) -> None:
        """POST a form payload and refresh the data."""
        try:
            async with self._session.post(
                f"{self.base_url}{path}", data=payload, timeout=REQUEST_TIMEOUT
            ) as resp:
                if resp.status != 200:
                    raise HomeAssistantError(f"Panel returned HTTP {resp.status} for {path}")
                result = await resp.json(content_type=None)
        except (aiohttp.ClientError, asyncio.TimeoutError) as err:
            raise HomeAssistantError(f"Cannot reach panel at {self.base_url}: {err}") from err
        if not isinstance(result, dict) or not result.get("ok"):
            raise HomeAssistantError(f"Panel rejected request {path}: {result!r}")
        await self.async_request_refresh()

    async def async_set_setting(self, key: str, value: int | str) -> None:
        await self.async_post("/api/settings", {key: value})

    async def async_control(self, action: str) -> None:
        await self.async_post("/control", {"action": action})
