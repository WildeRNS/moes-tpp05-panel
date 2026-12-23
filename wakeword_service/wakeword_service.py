#!/usr/bin/env python3
"""TCP wake-word detector for the MOES TPP05 panel (openWakeWord "alexa", ONNX).

Protocol: client connects to TCP :10710 and streams 16 kHz mono int16 PCM.
The server answers with a single line "DETECT\n" and closes once the wake word is heard.
"""
from __future__ import annotations

import asyncio
import logging
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wakeword_engine import WakeWordEngine  # noqa: E402

PORT = int(os.environ.get("WAKE_PORT", "10710"))
HOST = os.environ.get("WAKE_HOST", "0.0.0.0")
MODELS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "models")
THRESHOLD = float(os.environ.get("WAKE_THRESHOLD", "0.5"))
DEBUG = os.environ.get("WAKE_DEBUG", "0") == "1"

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
log = logging.getLogger("wakeword")


async def handle(reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
    peer = writer.get_extra_info("peername")
    log.info("client connected: %s", peer)
    try:
        engine = await asyncio.to_thread(WakeWordEngine, MODELS, "alexa")
        best = 0.0
        while True:
            data = await reader.read(4096)
            if not data:
                log.info("client closed: %s (best=%.3f)", peer, best)
                break
            score = await asyncio.to_thread(engine.feed, data)
            if score > best:
                best = score
            if DEBUG and score > 0.05:
                log.info("score %.3f", score)
            if score >= THRESHOLD:
                log.info("DETECTED from %s (score=%.3f)", peer, score)
                writer.write(b"DETECT\n")
                await writer.drain()
                break
    except Exception:
        log.exception("client error %s", peer)
    finally:
        try:
            writer.close()
            await writer.wait_closed()
        except Exception:
            pass


async def main() -> None:
    server = await asyncio.start_server(handle, HOST, PORT)
    log.info("wakeword service listening on %s:%d", HOST, PORT)
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    asyncio.run(main())
