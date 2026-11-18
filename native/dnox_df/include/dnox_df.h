// Alpha D-NOX neural core - C API (implemented in Rust, see ../src/lib.rs)
// DeepFilterNet3, 48 kHz mono, 480-sample frames.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DnoxDf DnoxDf;

/** Creates an instance (slow: do not call on the audio thread). NULL on failure. */
DnoxDf* dnox_df_create (void);
/** Clones a not-yet-used instance (fast). NULL on failure. */
DnoxDf* dnox_df_clone (const DnoxDf* st);
void dnox_df_free (DnoxDf* st);

size_t dnox_df_frame_size (const DnoxDf* st);
size_t dnox_df_sample_rate (const DnoxDf* st);
/** Input-to-output delay in samples at the internal rate. */
size_t dnox_df_latency (const DnoxDf* st);

/** 0 = NATURAL, 1 = FOCUS */
void dnox_df_set_character (DnoxDf* st, int32_t focus);

/** Processes one frame. Returns 0 on success, -1 on failure (output = input). */
int32_t dnox_df_process (DnoxDf* st, const float* input, float* output, float* lsnr);

#ifdef __cplusplus
}
#endif
