// Synology monitor page icons — 1-bit bitmap C arrays
// Generated from SVG sources via resvg + Pillow
#pragma once

#include <stdint.h>

static constexpr int SYN_NAS_SERVER_WIDTH = 24;
static constexpr int SYN_NAS_SERVER_HEIGHT = 24;
static constexpr int SYN_NAS_SERVER_BYTES_PER_ROW = 3;
static_assert(SYN_NAS_SERVER_WIDTH > 0, "syn_nas_server width must be positive");
static_assert(SYN_NAS_SERVER_HEIGHT > 0, "syn_nas_server height must be positive");
static_assert(SYN_NAS_SERVER_BYTES_PER_ROW == (SYN_NAS_SERVER_WIDTH + 7) / 8, "syn_nas_server row byte count mismatch");
inline constexpr uint8_t syn_nas_server_bits[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0xFF, 0xF0,
    0x0F, 0xFF, 0xF0, 0x30, 0x00, 0x0C, 0x30, 0x00, 0x0C, 0x33, 0xC0, 0x0C,
    0x33, 0xC0, 0x0C, 0x30, 0x00, 0x0C, 0x30, 0x00, 0x0C, 0x3F, 0xFF, 0xFC,
    0x3F, 0xFF, 0xFC, 0x30, 0x00, 0x0C, 0x30, 0x00, 0x0C, 0x33, 0xC0, 0x0C,
    0x33, 0xC0, 0x0C, 0x30, 0x00, 0x0C, 0x30, 0x00, 0x0C, 0x0F, 0xFF, 0xF0,
    0x0F, 0xFF, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static_assert(sizeof(syn_nas_server_bits) == SYN_NAS_SERVER_BYTES_PER_ROW * SYN_NAS_SERVER_HEIGHT, "syn_nas_server payload size mismatch");

static constexpr int SYN_NAS_BRAND_WIDTH = 24;
static constexpr int SYN_NAS_BRAND_HEIGHT = 24;
static constexpr int SYN_NAS_BRAND_BYTES_PER_ROW = 3;
static_assert(SYN_NAS_BRAND_WIDTH > 0, "syn_nas_brand width must be positive");
static_assert(SYN_NAS_BRAND_HEIGHT > 0, "syn_nas_brand height must be positive");
static_assert(SYN_NAS_BRAND_BYTES_PER_ROW == (SYN_NAS_BRAND_WIDTH + 7) / 8, "syn_nas_brand row byte count mismatch");
inline constexpr uint8_t syn_nas_brand_bits[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x60, 0x04, 0x00, 0x80, 0x00, 0x00, 0x7F, 0xD8, 0xC0,
    0xBE, 0x4A, 0xC4, 0x68, 0x30, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static_assert(sizeof(syn_nas_brand_bits) == SYN_NAS_BRAND_BYTES_PER_ROW * SYN_NAS_BRAND_HEIGHT, "syn_nas_brand payload size mismatch");

static constexpr int SYN_CPU_WIDTH = 16;
static constexpr int SYN_CPU_HEIGHT = 16;
static constexpr int SYN_CPU_BYTES_PER_ROW = 2;
static_assert(SYN_CPU_WIDTH > 0, "syn_cpu width must be positive");
static_assert(SYN_CPU_HEIGHT > 0, "syn_cpu height must be positive");
static_assert(SYN_CPU_BYTES_PER_ROW == (SYN_CPU_WIDTH + 7) / 8, "syn_cpu row byte count mismatch");
inline constexpr uint8_t syn_cpu_bits[] = {
    0x00, 0x00, 0x05, 0xA0, 0x1F, 0xF8, 0x20, 0x04, 0x20, 0x04, 0x63, 0xC6,
    0x24, 0x24, 0x64, 0x26, 0x64, 0x26, 0x24, 0x24, 0x63, 0xC6, 0x20, 0x04,
    0x20, 0x04, 0x1F, 0xF8, 0x05, 0xA0, 0x00, 0x00,
};
static_assert(sizeof(syn_cpu_bits) == SYN_CPU_BYTES_PER_ROW * SYN_CPU_HEIGHT, "syn_cpu payload size mismatch");

static constexpr int SYN_MEMORY_WIDTH = 16;
static constexpr int SYN_MEMORY_HEIGHT = 16;
static constexpr int SYN_MEMORY_BYTES_PER_ROW = 2;
static_assert(SYN_MEMORY_WIDTH > 0, "syn_memory width must be positive");
static_assert(SYN_MEMORY_HEIGHT > 0, "syn_memory height must be positive");
static_assert(SYN_MEMORY_BYTES_PER_ROW == (SYN_MEMORY_WIDTH + 7) / 8, "syn_memory row byte count mismatch");
inline constexpr uint8_t syn_memory_bits[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3F, 0xFC, 0x40, 0x02, 0x44, 0x22,
    0x25, 0xA4, 0x45, 0xA2, 0x40, 0x02, 0x7F, 0xFE, 0x7F, 0xFE, 0x5A, 0x5A,
    0x3F, 0xFC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static_assert(sizeof(syn_memory_bits) == SYN_MEMORY_BYTES_PER_ROW * SYN_MEMORY_HEIGHT, "syn_memory payload size mismatch");

static constexpr int SYN_TEMP_WIDTH = 16;
static constexpr int SYN_TEMP_HEIGHT = 16;
static constexpr int SYN_TEMP_BYTES_PER_ROW = 2;
static_assert(SYN_TEMP_WIDTH > 0, "syn_temp width must be positive");
static_assert(SYN_TEMP_HEIGHT > 0, "syn_temp height must be positive");
static_assert(SYN_TEMP_BYTES_PER_ROW == (SYN_TEMP_WIDTH + 7) / 8, "syn_temp row byte count mismatch");
inline constexpr uint8_t syn_temp_bits[] = {
    0x00, 0x00, 0x03, 0xC0, 0x03, 0xC0, 0x04, 0x20, 0x1C, 0x20, 0x0C, 0x20,
    0x04, 0x20, 0x0C, 0x20, 0x0C, 0x20, 0x04, 0x20, 0x0C, 0x20, 0x1D, 0xA0,
    0x04, 0x20, 0x03, 0xC0, 0x03, 0xC0, 0x00, 0x00,
};
static_assert(sizeof(syn_temp_bits) == SYN_TEMP_BYTES_PER_ROW * SYN_TEMP_HEIGHT, "syn_temp payload size mismatch");

static constexpr int SYN_NETWORK_WIDTH = 16;
static constexpr int SYN_NETWORK_HEIGHT = 16;
static constexpr int SYN_NETWORK_BYTES_PER_ROW = 2;
static_assert(SYN_NETWORK_WIDTH > 0, "syn_network width must be positive");
static_assert(SYN_NETWORK_HEIGHT > 0, "syn_network height must be positive");
static_assert(SYN_NETWORK_BYTES_PER_ROW == (SYN_NETWORK_WIDTH + 7) / 8, "syn_network row byte count mismatch");
inline constexpr uint8_t syn_network_bits[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0xE0, 0x18, 0x18, 0x30, 0x0C,
    0x27, 0xE4, 0x4C, 0x32, 0x08, 0x10, 0x13, 0xC8, 0x03, 0xC0, 0x04, 0x20,
    0x00, 0x00, 0x01, 0x80, 0x00, 0x00, 0x00, 0x00,
};
static_assert(sizeof(syn_network_bits) == SYN_NETWORK_BYTES_PER_ROW * SYN_NETWORK_HEIGHT, "syn_network payload size mismatch");

static constexpr int SYN_STORAGE_WIDTH = 16;
static constexpr int SYN_STORAGE_HEIGHT = 16;
static constexpr int SYN_STORAGE_BYTES_PER_ROW = 2;
static_assert(SYN_STORAGE_WIDTH > 0, "syn_storage width must be positive");
static_assert(SYN_STORAGE_HEIGHT > 0, "syn_storage height must be positive");
static_assert(SYN_STORAGE_BYTES_PER_ROW == (SYN_STORAGE_WIDTH + 7) / 8, "syn_storage row byte count mismatch");
inline constexpr uint8_t syn_storage_bits[] = {
    0x00, 0x00, 0x03, 0xC0, 0x07, 0xE0, 0x18, 0x18, 0x60, 0x06, 0x60, 0x06,
    0x60, 0x06, 0x78, 0x1E, 0x67, 0xE6, 0x78, 0x1E, 0x78, 0x1E, 0x67, 0xE6,
    0x18, 0x18, 0x07, 0xE0, 0x03, 0xC0, 0x00, 0x00,
};
static_assert(sizeof(syn_storage_bits) == SYN_STORAGE_BYTES_PER_ROW * SYN_STORAGE_HEIGHT, "syn_storage payload size mismatch");

static constexpr int SYN_DOCKER_WIDTH = 20;
static constexpr int SYN_DOCKER_HEIGHT = 20;
static constexpr int SYN_DOCKER_BYTES_PER_ROW = 3;
static_assert(SYN_DOCKER_WIDTH > 0, "syn_docker width must be positive");
static_assert(SYN_DOCKER_HEIGHT > 0, "syn_docker height must be positive");
static_assert(SYN_DOCKER_BYTES_PER_ROW == (SYN_DOCKER_WIDTH + 7) / 8, "syn_docker row byte count mismatch");
inline constexpr uint8_t syn_docker_bits[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x3F, 0xBC, 0xF0, 0x7F, 0xBF, 0xF0, 0xFF, 0xBF, 0xF0, 0xFF, 0x9F, 0xE0,
    0xFF, 0xC3, 0x00, 0xFF, 0xF7, 0x00, 0xFF, 0xFF, 0x00, 0xFF, 0xFF, 0x00,
    0xFF, 0xFF, 0x00, 0xFF, 0xFF, 0x00, 0x7F, 0xFE, 0x00, 0x3F, 0xFC, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static_assert(sizeof(syn_docker_bits) == SYN_DOCKER_BYTES_PER_ROW * SYN_DOCKER_HEIGHT, "syn_docker payload size mismatch");

static constexpr int SYN_DOWNLOAD_WIDTH = 10;
static constexpr int SYN_DOWNLOAD_HEIGHT = 10;
static constexpr int SYN_DOWNLOAD_BYTES_PER_ROW = 2;
static_assert(SYN_DOWNLOAD_WIDTH > 0, "syn_download width must be positive");
static_assert(SYN_DOWNLOAD_HEIGHT > 0, "syn_download height must be positive");
static_assert(SYN_DOWNLOAD_BYTES_PER_ROW == (SYN_DOWNLOAD_WIDTH + 7) / 8, "syn_download row byte count mismatch");
inline constexpr uint8_t syn_download_bits[] = {
    0x00, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x3F, 0x00,
    0x1E, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static_assert(sizeof(syn_download_bits) == SYN_DOWNLOAD_BYTES_PER_ROW * SYN_DOWNLOAD_HEIGHT, "syn_download payload size mismatch");

static constexpr int SYN_UPLOAD_WIDTH = 10;
static constexpr int SYN_UPLOAD_HEIGHT = 10;
static constexpr int SYN_UPLOAD_BYTES_PER_ROW = 2;
static_assert(SYN_UPLOAD_WIDTH > 0, "syn_upload width must be positive");
static_assert(SYN_UPLOAD_HEIGHT > 0, "syn_upload height must be positive");
static_assert(SYN_UPLOAD_BYTES_PER_ROW == (SYN_UPLOAD_WIDTH + 7) / 8, "syn_upload row byte count mismatch");
inline constexpr uint8_t syn_upload_bits[] = {
    0x00, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x1E, 0x00, 0x3F, 0x00, 0x0C, 0x00,
    0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static_assert(sizeof(syn_upload_bits) == SYN_UPLOAD_BYTES_PER_ROW * SYN_UPLOAD_HEIGHT, "syn_upload payload size mismatch");
