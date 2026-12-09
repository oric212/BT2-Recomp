#pragma once
#include <cstdint>

class EeRuntime;
struct R5900Context;
class PS2Runtime;

// The film library's picture decode (CRI Sofdec, 0x318FC8, one MPEG picture per call) as host code
// (docs/plans/video/NATIVE_PICTURE_DECODE_PLAN.md). It drives the port's IPU with the same commands in the same order,
// does the motion compensation and the output packing itself, and writes the same memory as the generated functions.
// Installed by registerNativeFunctions when the guest code hashes as expected.

// The code the replacement stands for (the picture subtree, its prediction kernel tables, the clamp constant):
// whether the loaded image holds it.
bool sofdecPictureCodeMatches(EeRuntime& runtime);
// Replaces 0x318FC8; returns the generated function it replaces (the fallback).
void (*installNativeSofdecPicture(EeRuntime& runtime))(std::uint8_t*, R5900Context*, PS2Runtime*);
// The generated function it replaced (null before installNativeSofdecPicture).
void (*generatedSofdecPicture())(std::uint8_t*, R5900Context*, PS2Runtime*);
// The replacement itself, for a tool that runs it beside the generated function (the probe's BT2_SOFDEC_CHECK).
void nativeSofdecPicture(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
