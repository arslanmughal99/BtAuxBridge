#include "audio_out.h"

extern const audio_out_driver_t audio_out_i2s;
extern const audio_out_driver_t audio_out_dac;

const audio_out_driver_t *audio_out_get(void)
{
#if defined(AUDIO_OUT_INTERNAL_DAC)
    return &audio_out_dac;
#else
    return &audio_out_i2s;
#endif
}
