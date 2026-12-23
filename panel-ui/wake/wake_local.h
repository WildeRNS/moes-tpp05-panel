/* Local wake-word detector for the MOES TPP05 panel.
 *
 * Uses the ESPHome micro-wake-word "Alexa" v2 model (TFLite Micro) driven by
 * the TFLite microfrontend feature extractor.  No network / host service
 * needed.
 */
#ifndef WAKE_LOCAL_H
#define WAKE_LOCAL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Builds the interpreter and resets the audio frontend.  Returns 0 on ok. */
int wake_local_init(void);

/* Drops buffered audio/features and re-arms detection (cooldown ~300 ms). */
void wake_local_reset(void);

/* Feed 16 kHz mono int16 samples.  Returns 1 when "Alexa" is detected. */
int wake_local_process(const int16_t * samples, int nsamples);

#ifdef __cplusplus
}
#endif

#endif
