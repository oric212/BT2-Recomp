"""Logs an AMD graphics card's clocks and activity as a CSV, through the driver's ADL library (atiadlxx.dll).

Usage: python tools/perf/gpu_clock_log.py <seconds> <interval in ms> [<csv file>]

Columns: qpc (the processor's performance counter in microseconds, the unit of the latency log's flip times),
gfxclk and memclk (MHz), gfx_activity and mem_activity (percent), power (W, when the card reports it).
Activity is the card's own measure over its sampling window: any engine busy counts, so it is not the share of the
card's capacity in use (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, "The GPU's load measured").
"""
import ctypes
import sys
import time

SENSORS = {1: "gfxclk", 2: "memclk", 19: "gfx_activity", 20: "mem_activity", 17: "power"}


class _Sensor(ctypes.Structure):
    _fields_ = [("supported", ctypes.c_int), ("value", ctypes.c_int)]


class _PMLog(ctypes.Structure):
    _fields_ = [("size", ctypes.c_int), ("sensors", _Sensor * 256)]


def open_adl():
    adl = ctypes.WinDLL("atiadlxx.dll")
    buffers = []

    @ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_int)
    def alloc(size):
        buffers.append(ctypes.create_string_buffer(size))
        return ctypes.addressof(buffers[-1])

    context = ctypes.c_void_p()
    if adl.ADL2_Main_Control_Create(alloc, 1, ctypes.byref(context)) != 0:
        raise SystemExit("ADL: the driver library did not start")
    count = ctypes.c_int()
    adl.ADL2_Adapter_NumberOfAdapters_Get(context, ctypes.byref(count))
    for adapter in range(count.value):
        out = _PMLog()
        if adl.ADL2_New_QueryPMLogData_Get(context, adapter, ctypes.byref(out)) == 0 and out.sensors[1].supported:
            return adl, context, adapter, (alloc, buffers)
    raise SystemExit("ADL: no adapter reports its clocks")


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    seconds, interval = float(sys.argv[1]), float(sys.argv[2]) / 1000
    adl, context, adapter, _keep = open_adl()
    out = open(sys.argv[3], "w") if len(sys.argv) > 3 else sys.stdout
    out.write("qpc," + ",".join(SENSORS.values()) + "\n")
    start = time.perf_counter()
    while time.perf_counter() - start < seconds:
        log = _PMLog()
        adl.ADL2_New_QueryPMLogData_Get(context, adapter, ctypes.byref(log))
        values = [str(log.sensors[k].value) if log.sensors[k].supported else "" for k in SENSORS]
        out.write(f"{time.perf_counter_ns() // 1000}," + ",".join(values) + "\n")
        out.flush()
        time.sleep(interval)


if __name__ == "__main__":
    main()
