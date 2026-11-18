// Alpha D-NOX - STUB neural core (developer builds only, -DDNOX_STUB_NEURAL=ON).
// Mimics the real API/latency with a trivial frame gate so the plugin and UI can be
// built without the Rust toolchain. Release builds always use the real DeepFilterNet3.
#include "dnox_df.h"

#include <cmath>
#include <cstring>
#include <vector>

struct DnoxDf
{
    std::vector<float> line = std::vector<float> (1440, 0.0f);
    size_t pos = 0;
    float gain = 1.0f;
    int focus = 0;
};

extern "C" {

DnoxDf* dnox_df_create (void) { return new DnoxDf(); }
DnoxDf* dnox_df_clone (const DnoxDf* st) { return st != nullptr ? new DnoxDf (*st) : nullptr; }
void dnox_df_free (DnoxDf* st) { delete st; }
size_t dnox_df_frame_size (const DnoxDf*) { return 480; }
size_t dnox_df_sample_rate (const DnoxDf*) { return 48000; }
size_t dnox_df_latency (const DnoxDf*) { return 1440; }
void dnox_df_set_character (DnoxDf* st, int32_t focus) { if (st) st->focus = focus; }

int32_t dnox_df_process (DnoxDf* st, const float* input, float* output, float* lsnr)
{
    if (st == nullptr)
        return -1;
    double e = 0;
    for (int i = 0; i < 480; ++i)
        e += (double) input[i] * input[i];
    const double db = 10.0 * std::log10 (e / 480.0 + 1e-12);
    const float target = db > (st->focus ? -35.0 : -45.0) ? 1.0f : 0.05f;
    for (int i = 0; i < 480; ++i)
    {
        st->gain += 0.002f * (target - st->gain);
        output[i] = st->line[st->pos] * st->gain;
        st->line[st->pos] = input[i];
        st->pos = (st->pos + 1) % st->line.size();
    }
    if (lsnr != nullptr)
        *lsnr = (float) (db + 60.0);
    return 0;
}

} // extern "C"
