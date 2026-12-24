/* Local "Alexa" wake-word engine: TFLite Micro + microfrontend.
 *
 * Model: ESPHome micro-wake-word v2 alexa.tflite (Apache-2.0, Kevin Ahrendt)
 * Features: TFLite microfrontend (30 ms window, 10 ms step, 40 channels)
 * Input: 16 kHz signed 16-bit mono, same stream as the rest of the assistant.
 */
#include "wake_local.h"

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <atomic>

#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_allocator.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_resource_variable.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"
#include "tensorflow/lite/experimental/microfrontend/lib/frontend.h"
#include "tensorflow/lite/experimental/microfrontend/lib/frontend_util.h"

extern "C" const unsigned char alexa_model_data[];
extern "C" const unsigned int alexa_model_data_len;

namespace {

constexpr int kFeatureSize = 40;
constexpr int kSlidingWindow = 5;
constexpr int kCutoffPctDefault = 65;  /* average score threshold, percent */
constexpr int kInitialCooldown = 10;   // feature steps (~300 ms) after reset
std::atomic<int> g_cutoff_pct{kCutoffPctDefault};
constexpr size_t kTensorArenaSize = 32768;
constexpr size_t kVarArenaSize = 2048;

alignas(16) uint8_t g_tensor_arena[kTensorArenaSize];
alignas(16) uint8_t g_var_arena[kVarArenaSize];

tflite::MicroMutableOpResolver<20> * g_resolver = nullptr;
tflite::MicroInterpreter * g_interp = nullptr;
tflite::MicroAllocator * g_allocator = nullptr;
tflite::MicroResourceVariables * g_vars = nullptr;
FrontendState g_frontend;
bool g_ready = false;
int g_stride = 1;
int g_stride_idx = 0;
int g_ring[kSlidingWindow];
int g_ring_pos = 0;
int g_ignore_windows = 0;

void wlog(const char * msg)
{
    fprintf(stderr, "wake: %s\n", msg);
    fflush(stderr);
}

} // namespace

int wake_local_init(void)
{
    if (g_ready) return 0;

    static FrontendConfig config;
    FrontendFillConfigWithDefaults(&config);
    config.window.size_ms = 30;
    config.window.step_size_ms = 10;           // v2 manifest feature_step_size
    config.filterbank.num_channels = kFeatureSize;
    config.filterbank.lower_band_limit = 125.0f;
    config.filterbank.upper_band_limit = 7500.0f;
    config.noise_reduction.smoothing_bits = 10;
    config.noise_reduction.even_smoothing = 0.025f;
    config.noise_reduction.odd_smoothing = 0.06f;
    config.noise_reduction.min_signal_remaining = 0.05f;
    config.pcan_gain_control.enable_pcan = true;
    config.pcan_gain_control.strength = 0.95f;
    config.pcan_gain_control.offset = 80.0f;
    config.pcan_gain_control.gain_bits = 21;
    config.log_scale.enable_log = true;
    config.log_scale.scale_shift = 6;
    memset(&g_frontend, 0, sizeof g_frontend);
    if (!FrontendPopulateState(&config, &g_frontend, 16000)) {
        wlog("frontend init failed");
        return -1;
    }

    const tflite::Model * model = tflite::GetModel(alexa_model_data);
    if (model->version() != TFLITE_SCHEMA_VERSION) {
        wlog("model schema mismatch");
        return -1;
    }

    g_resolver = new tflite::MicroMutableOpResolver<20>();
    g_resolver->AddCallOnce();
    g_resolver->AddVarHandle();
    g_resolver->AddReshape();
    g_resolver->AddReadVariable();
    g_resolver->AddStridedSlice();
    g_resolver->AddConcatenation();
    g_resolver->AddAssignVariable();
    g_resolver->AddConv2D();
    g_resolver->AddMul();
    g_resolver->AddAdd();
    g_resolver->AddMean();
    g_resolver->AddFullyConnected();
    g_resolver->AddLogistic();
    g_resolver->AddQuantize();
    g_resolver->AddDepthwiseConv2D();
    g_resolver->AddAveragePool2D();
    g_resolver->AddMaxPool2D();
    g_resolver->AddPad();
    g_resolver->AddPack();
    g_resolver->AddSplitV();

    g_allocator = tflite::MicroAllocator::Create(g_var_arena, kVarArenaSize);
    if (!g_allocator) { wlog("var allocator failed"); return -1; }
    g_vars = tflite::MicroResourceVariables::Create(g_allocator, 20);
    if (!g_vars) { wlog("resource variables failed"); return -1; }

    g_interp = new tflite::MicroInterpreter(model, *g_resolver, g_tensor_arena,
                                            kTensorArenaSize, g_vars);
    if (g_interp->AllocateTensors() != kTfLiteOk) {
        wlog("AllocateTensors failed");
        return -1;
    }
    TfLiteTensor * input = g_interp->input(0);
    TfLiteTensor * output = g_interp->output(0);
    if (!input || !output || input->dims->size != 3 ||
        input->dims->data[0] != 1 || input->dims->data[2] != kFeatureSize ||
        input->type != kTfLiteInt8 || output->type != kTfLiteUInt8) {
        wlog("unexpected model tensors");
        return -1;
    }
    g_stride = input->dims->data[1];
    if (g_stride < 1 || g_stride > 8) { wlog("bad stride"); return -1; }

    g_ready = true;
    wake_local_reset();
    char msg[96];
    snprintf(msg, sizeof msg, "local detector ready (model %u bytes, arena %zu)",
             alexa_model_data_len, g_interp->arena_used_bytes());
    wlog(msg);
    return 0;
}

void wake_local_set_cutoff_pct(int pct)
{
    if (pct < 30) pct = 30;
    if (pct > 95) pct = 95;
    g_cutoff_pct.store(pct);
    char msg[64];
    snprintf(msg, sizeof msg, "cutoff set to %d%%", pct);
    wlog(msg);
}

void wake_local_reset(void)
{
    if (!g_ready) return;
    FrontendReset(&g_frontend);
    memset(g_ring, 0, sizeof g_ring);
    g_ring_pos = 0;
    g_ignore_windows = -kInitialCooldown;
    g_stride_idx = 0;
    TfLiteTensor * input = g_interp->input(0);
    if (input) memset(input->data.int8, 0, (size_t)g_stride * kFeatureSize);
}

int wake_local_process(const int16_t * samples, int nsamples)
{
    if (!g_ready || !samples || nsamples <= 0) return 0;
    const float cutoff = g_cutoff_pct.load() / 100.0f;
    int8_t * in = g_interp->input(0)->data.int8;
    int pos = 0;
    while (pos < nsamples) {
        size_t used = 0;
        FrontendOutput out = FrontendProcessSamples(&g_frontend, samples + pos,
                                                    (size_t)(nsamples - pos), &used);
        if (used == 0) break;
        pos += (int)used;
        if (out.size != kFeatureSize) continue;

        /* Match ESPHome's microfrontend -> int8 tensor scaling. */
        for (int i = 0; i < kFeatureSize; i++) {
            int32_t v = ((int32_t)out.values[i] * 256 + 333) / 666;
            v += INT8_MIN;
            if (v < INT8_MIN) v = INT8_MIN;
            if (v > INT8_MAX) v = INT8_MAX;
            in[g_stride_idx * kFeatureSize + i] = (int8_t)v;
        }
        g_stride_idx++;
        if (g_stride_idx < g_stride) continue;
        g_stride_idx = 0;

        if (g_interp->Invoke() != kTfLiteOk) {
            wlog("Invoke failed");
            continue;
        }
        int p = g_interp->output(0)->data.uint8[0];
        g_ring[g_ring_pos] = p;
        g_ring_pos = (g_ring_pos + 1) % kSlidingWindow;
        if (p < (int)(cutoff * 255.0f)) {
            if (g_ignore_windows < 0) g_ignore_windows++;
        }
        if (g_ignore_windows >= 0) {
            int sum = 0;
            for (int i = 0; i < kSlidingWindow; i++) sum += g_ring[i];
            if (sum > (int)(cutoff * 255.0f * kSlidingWindow)) {
                int mx = 0;
                for (int i = 0; i < kSlidingWindow; i++) if (g_ring[i] > mx) mx = g_ring[i];
                char msg[96];
                snprintf(msg, sizeof msg, "detect avg=%.2f peak=%.2f cut=%d%%",
                         sum / (255.0f * kSlidingWindow), mx / 255.0f, g_cutoff_pct.load());
                wlog(msg);
                memset(g_ring, 0, sizeof g_ring);
                g_ring_pos = 0;
                g_ignore_windows = -kInitialCooldown;
                return 1;
            }
        }
    }
    return 0;
}
