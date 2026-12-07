// Speaker on PA0 (TIM2_CH1): 31.25 kHz PWM, duty = sample (at most 50 %), fed by DMA.
#pragma once

void audio_init(void);    // starts silent; pulls samples from sound_pop()
void audio_silence(void); // stops the timer and DMA, PA0 low (also from the error screen)
