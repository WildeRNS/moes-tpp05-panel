# Native wake word ("Alexa")

The panel listens for **"Alexa"** locally, without a host service.

- Model: [ESPHome micro-wake-word-models](https://github.com/esphome/micro-wake-word-models)
  `models/v2/alexa.tflite` (55 856 bytes, Apache-2.0, © Kevin Ahrendt), embedded as
  `alexa_model_data.c`.
- Runtime: TensorFlow Lite Micro (`libtensorflow-microlite.a`, aarch64 linux build),
  streaming op set + `MicroResourceVariables`.
- Features: TensorFlow microfrontend (`frontend.cc` etc.), 30 ms window / 10 ms step /
  40 channels, PCAN + log scale, KISS FFT **fixed-point 16**.
- Detection: 5-slice probability average > 0.65 (tuned down from the manifest's 0.9 for the panel's far-field mic), 10-step cooldown after reset. A detection logs `wake: detect avg=… peak=…` before the wake chime.

Measured on the TPP05 (RK3308): ~55× realtime, ≈1.8 % of one core.

Building the TFLM library for the panel (once; override `TFLM_DIR` in `Makefile`):

```sh
cd tflite-micro
make -j4 -f tensorflow/lite/micro/tools/make/Makefile microlite \
  BUILD_TYPE=release_with_logs TARGET=linux TARGET_ARCH=aarch64 \
  TARGET_TOOLCHAIN_ROOT=/home/hermes/.local/opt/aarch64-linux-musl-cross/bin/ \
  TARGET_TOOLCHAIN_PREFIX=aarch64-linux-musl-
```

Then `make -j4` in `panel-ui/` builds `build/lvgl_hello`.
