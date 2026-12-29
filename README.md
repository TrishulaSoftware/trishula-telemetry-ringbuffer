# trishula-telemetry-ringbuffer

**Architect:** Cliff Finneyfrock  
**Language:** C++20 (`include/`, `src/`, `tests/`, CMake)  
**Domain:** Low-latency systems & RF/test-measurement telemetry (Rohde & Schwarz / defense)

## Overview

A minimal, zero-allocation C++20 library providing:

1. **`trishula::SpscRingBuffer<T, Capacity>`** — Lock-free, wait-free Single-Producer / Single-Consumer bounded ring buffer with:
   - Power-of-two compile-time capacity (`Capacity >= 2`, usable capacity `Capacity - 1`).
   - 64-byte cache-line alignment (`alignas(64)`) between producer `head_`, consumer `tail_`, `dropped_`, and `storage_` to eliminate false sharing.
   - Cached remote indices (`cached_head_`, `cached_tail_`) with `acquire`/`release` ordering.
2. **`trishula::ClockFloorLogger`** — Deterministic clock-floor telemetry logger storing fixed-size 64-byte `TelemetryFrame` records. Clamps any backward clock jitter to the running monotonic floor and tracks `published`, `drained`, `dropped`, and `clock_floor_clamps`.

## Build & Verify

```powershell
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build
ctest --test-dir build --output-on-failure
```
