#ifndef SKULL_MIXER_H
#define SKULL_MIXER_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include <stdint.h>

#define OUTPUT_RATE 48000

void mixer_init(void);
void mixer_mix(float *out, size_t frames);

#endif
