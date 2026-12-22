// BT2_GPU_WHEN_LOG=<file> (a diagnostic): when the graphics card reached given points of its work, on the steady clock:
// lines "<point>,<microseconds submitted>,<microseconds reached>". Points: a renderer's state kept or taken (a frame's
// work begins), a scanout's work before it done, the scanout begun and done, a picture's copy to the window begun and
// done. For late pictures: which part of the card's work was late.
#pragma once
#include "device.hpp"

namespace gpu_when_log {
bool on();
void mark(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,const char* point);   // In `cmd`, after the work in it so far.
void mark(Vulkan::Device& device,Vulkan::CommandBuffer::Type queue,const char* point); // After all work on `queue`.
}
