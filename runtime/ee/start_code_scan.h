#pragma once
#include "ee/native_functions.h"

// The film library's start-code scan (0x2DCFE8: start, length, mask; the first MPEG start code in the range whose kind,
// classified by 0x2DCE50, is in the mask, or 0) as host code, with the same registers, stack stores and checkpoints.
// Installed by registerNativeFunctions when the guest code hashes as expected.

// Whether the loaded image holds the code it stands for (the scan and its classifier).
bool startCodeScanCodeMatches(EeRuntime& runtime);
// Replaces 0x2DCFE8; returns the generated function it replaces (the fallback).
NativeFunction installNativeStartCodeScan(EeRuntime& runtime);
// The replacement itself.
void nativeStartCodeScan(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
