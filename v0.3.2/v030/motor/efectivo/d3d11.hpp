#pragma once
// Native Direct3D 11 device layer for the GS compute renderer (Silicio F5). It knows nothing about the GS: gpu.cpp keeps
// building the exact same command stream (pipelines, workgroups, parameter records, arena) for WebGPU and Direct3D 11,
// and this layer only owns the device, buffers, compute shaders (cs_5_0), readbacks, timestamps and the swap chain.
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#define PS2_HAS_D3D11 1
#include <cstddef>
#include <cstdint>
#include "salida.hpp"

namespace ps2::gs::gpu::dx {

enum Buf { kVram, kTables, kClut, kScratch, kCache, kDecoded, kBufs };
// Pipelines in gpu.cpp order (kUpload..kDecode) plus decode_batch.
constexpr std::uint32_t kPipelineCount = 10;

struct Cmd {
    std::uint32_t pipeline, x, y, z, param;
};

// True when PS2_BACKEND=d3d11.
bool requested();
bool init(std::uint32_t scale_x, std::uint32_t scale_y, const std::uint64_t (&bytes)[kBufs], const std::uint32_t *tables, std::size_t table_words);
void write(Buf b, std::uint64_t offset, const void *data, std::uint64_t bytes);
// One submit: upload params + arena (discard-renamed, never stalls on the previous submit), then dispatch in order.
// param_stride bytes per record; measure = bracket the submit with timestamp queries when none is pending.
void run(const Cmd *cmds, std::size_t count, const void *params, std::size_t param_records, std::uint32_t param_stride, const void *arena,
         std::size_t arena_bytes, bool measure);
void read(Buf b, std::uint64_t offset, std::uint64_t bytes, void *out);
void wait_idle();

// Asynchronous readback slots (display_async / download_async).
struct Staging;
Staging *staging_create();
void staging_copy(Staging *s, Buf src, std::uint64_t offset, std::uint64_t bytes);
// Returns true and copies when the copy finished; wait = block until it does.
bool staging_take(Staging *s, void *out, std::uint64_t bytes, bool wait);

// GPU time of the last completed measured submit, ns; false if none completed since the previous call.
bool poll_timestamp(std::uint64_t &ns);
bool timestamps();

bool attach(void *hwnd, std::uint32_t width, std::uint32_t height, bool fxaa);
void resize(std::uint32_t width, std::uint32_t height);
bool has_surface();
// Blit scratch through the presentation shader into the letterboxed viewport and present.
// plan: optional output filter passes (salida.hpp); empty = the original single pass.
bool present(const std::uint32_t (&blit)[8], float x, float y, float w, float h, const salida::Plan &plan, bool volcar);

}  // namespace ps2::gs::gpu::dx
#endif
