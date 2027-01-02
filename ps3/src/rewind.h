#pragma once
#include "ps3_runtime.h"
// ---- rewind_sound.cpp: what a frame that is played again must not do twice
void rewind_sounds_reset();
void rewind_sounds_begin(uint32_t frame);
bool rewind_calls(CpuContext& c, unsigned* waits);
uint32_t rewind_sound(const CpuContext& c);
void rewind_sound_begins(const CpuContext& c);
bool rewind_sound_stays(const CpuContext& c);
// ---- rewind.cpp, for a match over the network
bool rewind_net(uint32_t sp);            // the session keeps its frames
void rewind_net_frame();
bool rewind_net_calls(CpuContext& c);
