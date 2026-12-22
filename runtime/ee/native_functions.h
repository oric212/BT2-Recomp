// Game functions replaced by host code where it pays off (docs/plans/ee/RESPONSIVENESS_PLAN.md, "Loading"): the
// same memory, registers and logical time as the generated code, faster. Each replacement is installed only
// when the guest code it stands for hashes as expected (no game bytes are kept here), and runs the
// generated function whenever its fast path does not apply.
#pragma once
#include <cstdint>
#include <span>

class EeRuntime;
struct R5900Context;
class PS2Runtime;

using NativeFunction=void(*)(std::uint8_t*,R5900Context*,PS2Runtime*);

// An installed replacement: the guest address, the host function, the generated function it stands for, and the
// registers it leaves differently from the generated code (bit n: GPR n; dead_upper_halves: only bits 64 to 127 of GPR n;
// with hi_lo_dead also HI, LO, HI1 and LO1): caller-saved registers the MIPS calling convention makes dead to every
// caller, and the upper halves no 64-bit return value carries.
struct NativeReplacement {std::uint32_t address;NativeFunction native,generated;std::uint32_t dead_registers,dead_upper_halves;bool hi_lo_dead;};

// Installs the replacements whose guest code matches (call after the image is loaded and the generated
// functions are registered); returns how many were installed.
unsigned registerNativeFunctions(EeRuntime& runtime);
// The replacements registerNativeFunctions installed (the probe's BT2_NATIVE_CHECK runs them beside the generated code).
std::span<const NativeReplacement> nativeReplacements();

// FNV-1a over guest code bytes: what a replacement checks the code it stands for against.
std::uint64_t nativeCodeHash(std::span<const std::uint8_t> code);

// Tests (native_function_tests.cpp): the memcpy replacement over a registered stand-in for the generated
// function, without the code check; its address.
std::uint32_t installNativeMemcpyForTest(EeRuntime& runtime);
