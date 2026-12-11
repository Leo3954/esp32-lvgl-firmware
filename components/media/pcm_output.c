#include "pcm_output.h"
#include "board_media.h"
#include <math.h>
#include <stdatomic.h>

enum {
    UNITY_Q15 = 32768,
    VOLUME_MAX_Q15 = 11469,   // 35% of full scale for the board's 12 dB amplifier gain.
    SOFT_KNEE_Q23 = 2264924,  // 27% of full scale.
    PEAK_MARGIN_Q23 = 251658, // Approaches 30% of full scale.
    SPEAKER_HIGH_PASS_HZ = 95,
    BASS_SHELF_HZ = 250,
    LOUD_VOLUME_START = 60,
    MAX_BASS_CUT_Q15 = 26214, // Remove up to 80% of the low-frequency component.
};

static atomic_uint peak_percent;
static atomic_uint elapsed_seconds;
static atomic_uint volume = 60;
static uint32_t sample_rate;
static uint32_t samples_elapsed;
static int gain_q15, bass_cut_q15;
static int high_pass_q15, bass_follow_q15;
static int dc_input, dc_output, bass_q23;

void pcm_reset_meter(void)
{
    atomic_store(&peak_percent, 0);
    atomic_store(&elapsed_seconds, 0);
}

void pcm_start(uint32_t rate)
{
    sample_rate = rate;
    samples_elapsed = 0;
    gain_q15 = bass_cut_q15 = 0;
    high_pass_q15 = lroundf(UNITY_Q15 * expf(-6.2831853f * SPEAKER_HIGH_PASS_HZ / rate));
    bass_follow_q15 = lroundf(UNITY_Q15 * (1.0f - expf(-6.2831853f * BASS_SHELF_HZ / rate)));
    dc_input = dc_output = bass_q23 = 0;
    pcm_reset_meter();
}

unsigned media_audio_level(void) { return atomic_load(&peak_percent); }
unsigned media_audio_seconds(void) { return atomic_load(&elapsed_seconds); }
unsigned media_volume(void) { return atomic_load(&volume); }

void media_change_volume(int step)
{
    int next = (int)media_volume() + step;
    if (next < 0) next = 0;
    if (next > 100) next = 100;
    atomic_store(&volume, (unsigned)next);
}

static void meter(unsigned peak, size_t frames)
{
    unsigned level = peak * 100 / 32768;
    unsigned previous = media_audio_level();
    atomic_store(&peak_percent, level > previous ? level : (previous * 13 + level * 3) / 16);
    samples_elapsed += frames;
    if (sample_rate) atomic_store(&elapsed_seconds, samples_elapsed / sample_rate);
}

void pcm_meter_samples(const int16_t *input, size_t frames)
{
    unsigned peak = 0;
    for (size_t i = 0; i < frames; ++i) {
        int sample = input[i];
        unsigned magnitude = sample < 0 ? -sample : sample;
        if (magnitude > peak) peak = magnitude;
    }
    meter(peak, frames);
}

static int32_t soften_peak(int32_t sample)
{
    int32_t magnitude = sample < 0 ? -sample : sample;
    if (magnitude <= SOFT_KNEE_Q23) return sample;

    // Continue with unit slope at the knee and round off only the excess peak.
    int32_t excess = magnitude - SOFT_KNEE_Q23;
    int32_t rounded = SOFT_KNEE_Q23 +
                      (int32_t)((int64_t)PEAK_MARGIN_Q23 * excess / (PEAK_MARGIN_Q23 + excess));
    return sample < 0 ? -rounded : rounded;
}

static int ramp_toward(int current, int target)
{
    int change = target - current;
    return current + (change > 64 ? 64 : change < -64 ? -64 : change);
}

media_state_t pcm_write_mono(const int16_t *input, size_t frames, unsigned channels)
{
    int32_t mono[PCM_BLOCK_FRAMES];
    while (frames) {
        size_t block = frames < PCM_BLOCK_FRAMES ? frames : PCM_BLOCK_FRAMES;
        int percent = (int)media_volume();
        int squared = percent * percent;
        int target_gain = (2 * VOLUME_MAX_Q15 * squared) / (10000 + squared);
        int loud_steps = percent > LOUD_VOLUME_START ? percent - LOUD_VOLUME_START : 0;
        int loud_range = 100 - LOUD_VOLUME_START;
        // Keep the original curve through 60%, then reduce full-volume gain by 25%.
        target_gain -= target_gain * loud_steps / (4 * loud_range);
        int target_bass_cut = MAX_BASS_CUT_Q15 * loud_steps / loud_range;
        unsigned meter_sum = 0;
        for (size_t i = 0; i < block; ++i) {
            int32_t sample = (int32_t)input[i * channels] * 256;
            if (channels == 2) {
                // Retain the right channel while giving the left channel precedence.
                // An equal mix cancels opposite-phase material in spatial stereo tracks.
                sample = (sample * 3 + (int32_t)input[i * 2 + 1] * 256) / 4;
            }
            int filtered = sample - dc_input + (int)((int64_t)dc_output * high_pass_q15 / UNITY_Q15);
            dc_input = sample;
            dc_output = filtered;
            unsigned visual_sample = filtered < 0 ? -filtered : filtered;
            meter_sum += visual_sample / 256;
            // Track bass continuously so volume changes do not reset the filter.
            bass_q23 += (int32_t)((int64_t)(filtered - bass_q23) * bass_follow_q15 / UNITY_Q15);
            bass_cut_q15 = ramp_toward(bass_cut_q15, target_bass_cut);
            filtered -= (int32_t)((int64_t)bass_q23 * bass_cut_q15 / UNITY_Q15);
            gain_q15 = ramp_toward(gain_q15, target_gain);
            int32_t output = soften_peak((int32_t)((int64_t)filtered * gain_q15 / UNITY_Q15));
            mono[i] = output * 256;
        }
        if (board_audio_write(mono, block) != ESP_OK) {
            return MEDIA_AUDIO_ERROR;
        }
        unsigned mean = meter_sum / block;
        meter(mean > 32768 ? 32768 : mean, block);
        input += block * channels;
        frames -= block;
    }
    return MEDIA_READY;
}

media_state_t pcm_drain(void)
{
    return board_audio_drain() == ESP_OK ? MEDIA_READY : MEDIA_AUDIO_ERROR;
}
