"""Data update coordinator for MOES TPP05 Panel."""
from __future__ import annotations

import asyncio
import logging
from datetime import timedelta
from time import monotonic
from typing import Any

import aiohttp

from homeassistant.config_entries import ConfigEntry
from homeassistant.components.assist_pipeline import OPTION_PREFERRED, async_get_pipelines
from homeassistant.const import CONF_HOST, CONF_PORT
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.update_coordinator import DataUpdateCoordinator, UpdateFailed

from .const import DEFAULT_PORT, DOMAIN

_LOGGER = logging.getLogger(__name__)

UPDATE_INTERVAL = timedelta(seconds=3)
# A panel restart (deploy, reboot, app crash) closes :8080 for a short time.
# Keep serving the last known values during that window instead of raising
# UpdateFailed, which DataUpdateCoordinator logs as an error on every poll.
TRANSIENT_GRACE_SECONDS = 90
RETRY_INTERVAL = timedelta(seconds=30)
REQUEST_TIMEOUT = aiohttp.ClientTimeout(total=5)


class Tpp05Coordinator(DataUpdateCoordinator[dict[str, Any]]):
    """Poll /state and /api/settings from the panel."""

    def __init__(self, hass: HomeAssistant, entry: ConfigEntry) -> None:
        self.entry = entry
        self.host: str = entry.data[CONF_HOST]
        self.port: int = int(entry.data.get(CONF_PORT, DEFAULT_PORT))
        self.base_url = f"http://{self.host}:{self.port}"
        self._session = async_get_clientsession(hass)
        self.pipeline_select = None
        self.pipeline_entity_id: str | None = None
        self._pipeline_synced: str | None = None
        self._last_success: float | None = None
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
            now = monotonic()
            if (
                self.data is not None
                and self._last_success is not None
                and now - self._last_success < TRANSIENT_GRACE_SECONDS
            ):
                _LOGGER.debug(
                    "Panel at %s is unreachable; keeping last data for up to %ss: %s",
                    self.base_url,
                    TRANSIENT_GRACE_SECONDS,
                    err,
                )
                return self.data
            self.update_interval = RETRY_INTERVAL
            raise UpdateFailed(f"Panel at {self.base_url} is unreachable: {err}") from err
        self._last_success = monotonic()
        self.update_interval = UPDATE_INTERVAL
        data = {"state": state, "settings": settings}
        await self.async_sync_pipeline()
        return data

    async def async_sync_pipeline(self) -> None:
        """Push the chosen Assist pipeline id to the panel (empty = preferred)."""
        select = self.pipeline_select
        if select is None:
            return
        option = select.current_option
        if option is None:
            return
        desired = ""
        if option != OPTION_PREFERRED:
            desired = next(
                (pipeline.id for pipeline in async_get_pipelines(self.hass)
                 if pipeline.name == option),
                "",
            )
        if desired == self._pipeline_synced:
            return
        try:
            async with self._session.post(
                f"{self.base_url}/api/assist_pipeline",
                data={"pipeline": desired},
                timeout=REQUEST_TIMEOUT,
            ) as resp:
                if resp.status != 200:
                    _LOGGER.debug("Panel returned HTTP %s for /api/assist_pipeline", resp.status)
                    return
                result = await resp.json(content_type=None)
        except (aiohttp.ClientError, asyncio.TimeoutError) as err:
            _LOGGER.debug("Cannot sync Assist pipeline to panel: %s", err)
            return
        if not isinstance(result, dict) or not result.get("ok"):
            _LOGGER.debug("Panel rejected Assist pipeline %r: %r", desired, result)
            return
        self._pipeline_synced = desired
        _LOGGER.debug("Panel Assist pipeline set to %s", desired or "preferred")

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

    async def async_set_setting(self, key: str, value: int | float | str) -> None:
        await self.async_post("/api/settings", {key: value})

    async def async_control(self, action: str) -> None:
        await self.async_post("/control", {"action": action})
