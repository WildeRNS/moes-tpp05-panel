
"""Minimal openWakeWord inference (ONNX) for Home Assistant, based on openWakeWord 0.6.0 AudioFeatures (Apache-2.0)."""
from __future__ import annotations

from collections import deque
import time
import numpy as np
import onnxruntime as ort


class WakeWordEngine:
    def __init__(self, model_dir: str, wakeword: str = "alexa", threshold: float = 0.5, debounce_s: float = 1.5) -> None:
        so = ort.SessionOptions()
        so.inter_op_num_threads = 1
        so.intra_op_num_threads = 1
        self.mel_sess = ort.InferenceSession(f"{model_dir}/melspectrogram.onnx", sess_options=so, providers=["CPUExecutionProvider"])
        self.emb_sess = ort.InferenceSession(f"{model_dir}/embedding_model.onnx", sess_options=so, providers=["CPUExecutionProvider"])
        self.ww_sess = ort.InferenceSession(f"{model_dir}/{wakeword}_v0.1.onnx", sess_options=so, providers=["CPUExecutionProvider"])
        self.mel_in = self.mel_sess.get_inputs()[0].name
        self.emb_in = self.emb_sess.get_inputs()[0].name
        self.ww_in = self.ww_sess.get_inputs()[0].name
        self.ww_features = int(self.ww_sess.get_inputs()[0].shape[1])
        self.threshold = threshold
        self.debounce_s = debounce_s
        self._last_detect = 0.0
        self.reset()

    def reset(self) -> None:
        self.raw_data_buffer: deque[int] = deque(maxlen=16000 * 10)
        self.melspectrogram_buffer = np.ones((76, 32), dtype=np.float32)
        self.melspectrogram_max_len = 10 * 97
        self.accumulated_samples = 0
        self.raw_data_remainder = np.empty(0, dtype=np.int16)
        self.feature_buffer = self._get_embeddings(
            np.random.randint(-1000, 1000, 16000 * 4).astype(np.int16)
        )
        self.feature_buffer_max_len = 120
        self._pending = np.empty(0, dtype=np.int16)

    def _get_melspectrogram(self, x: np.ndarray) -> np.ndarray:
        x = np.asarray(x, dtype=np.float32)[None, :]
        out = self.mel_sess.run(None, {self.mel_in: x})[0]
        spec = np.squeeze(out)
        if spec.ndim == 1:
            spec = spec[None, :]
        return spec / 10.0 + 2.0

    def _get_embeddings_from_melspec(self, batch: np.ndarray) -> np.ndarray:
        out = self.emb_sess.run(None, {self.emb_in: batch.astype(np.float32)})[0]
        # [batch, 1, 1, 96] -> [batch, 96]
        return out[:, 0, 0, :]

    def _get_embeddings(self, x: np.ndarray) -> np.ndarray:
        spec = self._get_melspectrogram(x)
        windows = []
        for i in range(0, spec.shape[0], 8):
            window = spec[i : i + 76]
            if window.shape[0] == 76:
                windows.append(window)
        if not windows:
            return np.zeros((0, 96), dtype=np.float32)
        batch = np.expand_dims(np.array(windows), axis=-1).astype(np.float32)
        return self._get_embeddings_from_melspec(batch)

    def _streaming_melspectrogram(self, n_samples: int) -> None:
        tail = np.array(list(self.raw_data_buffer)[-n_samples - 160 * 3 :], dtype=np.int16)
        spec = self._get_melspectrogram(tail)
        self.melspectrogram_buffer = np.vstack((self.melspectrogram_buffer, spec))
        if self.melspectrogram_buffer.shape[0] > self.melspectrogram_max_len:
            self.melspectrogram_buffer = self.melspectrogram_buffer[-self.melspectrogram_max_len :, :]

    def _streaming_features(self, x: np.ndarray) -> int:
        processed = 0
        if self.raw_data_remainder.shape[0] != 0:
            x = np.concatenate((self.raw_data_remainder, x))
            self.raw_data_remainder = np.empty(0, dtype=np.int16)
        if self.accumulated_samples + x.shape[0] >= 1280:
            remainder = (self.accumulated_samples + x.shape[0]) % 1280
            if remainder != 0:
                x_even = x[:-remainder]
                self.raw_data_buffer.extend(x_even.tolist())
                self.accumulated_samples += len(x_even)
                self.raw_data_remainder = x[-remainder:]
            else:
                self.raw_data_buffer.extend(x.tolist())
                self.accumulated_samples += x.shape[0]
                self.raw_data_remainder = np.empty(0, dtype=np.int16)
        else:
            self.accumulated_samples += x.shape[0]
            self.raw_data_buffer.extend(x.tolist())
        if self.accumulated_samples >= 1280 and self.accumulated_samples % 1280 == 0:
            self._streaming_melspectrogram(self.accumulated_samples)
            for i in range(self.accumulated_samples // 1280 - 1, -1, -1):
                ndx = -8 * i
                ndx = ndx if ndx != 0 else len(self.melspectrogram_buffer)
                seg = self.melspectrogram_buffer[-76 + ndx : ndx].astype(np.float32)[None, :, :, None]
                if seg.shape[1] == 76:
                    emb = self._get_embeddings_from_melspec(seg)
                    self.feature_buffer = np.vstack((self.feature_buffer, emb))
            processed = self.accumulated_samples
            self.accumulated_samples = 0
        if self.feature_buffer.shape[0] > self.feature_buffer_max_len:
            self.feature_buffer = self.feature_buffer[-self.feature_buffer_max_len :, :]
        return processed

    def _get_features(self) -> np.ndarray:
        return self.feature_buffer[-self.ww_features :, :][None, :, :].astype(np.float32)

    def feed(self, pcm_bytes: bytes) -> float:
        """Feed 16 kHz mono int16 PCM; return the maximum wake-word score seen (0 if none)."""
        x = np.frombuffer(pcm_bytes, dtype="<i2")
        if x.size == 0:
            return 0.0
        if self._pending.size:
            x = np.concatenate((self._pending, x))
        usable = (x.size // 1280) * 1280
        self._pending = x[usable:]
        best = 0.0
        for off in range(0, usable, 1280):
            block = x[off : off + 1280]
            if self._streaming_features(block) >= 1280:
                if self.feature_buffer.shape[0] >= self.ww_features:
                    scores = self.ww_sess.run(None, {self.ww_in: self._get_features()})[0]
                    score = float(np.asarray(scores).reshape(-1)[0])
                    if score > best:
                        best = score
        return best

    def detect(self, pcm_bytes: bytes) -> bool:
        score = self.feed(pcm_bytes)
        now = time.monotonic()
        if score >= self.threshold and now - self._last_detect >= self.debounce_s:
            self._last_detect = now
            return True
        return False
