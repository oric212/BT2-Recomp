#pragma once
#include "ee/native_functions.h"

// The film library's picture decode (CRI Sofdec, 0x318FC8, one MPEG picture per call) as host code
// (docs/plans/video/NATIVE_PICTURE_DECODE_PLAN.md). It drives the port's IPU with the same commands in the same order,
// does the motion compensation and the output packing itself, and writes the same memory as the generated functions.
// Installed by registerNativeFunctions when the guest code hashes as expected.

// The code the replacement stands for (the picture subtree, its prediction kernel tables, the clamp constant):
// whether the loaded image holds it.
bool sofdecPictureCodeMatches(EeRuntime& runtime);
// Replaces 0x318FC8; returns the generated function it replaces (the fallback).
NativeFunction installNativeSofdecPicture(EeRuntime& runtime);
// The caller-saved GPRs it leaves differently (the kernels' temporaries), dead to the caller; HI and LO too (the
// subtree's multiplies are not mirrored).
extern const std::uint32_t sofdec_picture_dead_registers;
// The replacement itself.
void nativeSofdecPicture(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
