from PIL import Image
import os

png_dir = r'D:\Code\project\waveshareESP32-S3-RLCD-4.2\workspace\dashboard-pre\reference\synology-monochrome\png'
out_dir = r'D:\Code\project\waveshareESP32-S3-RLCD-4.2\workspace\dashboard-pre\src\assets'

icons = [
    ('nas_server_24',    'syn_nas_server',   24, 24),
    ('nas_brand_24',     'syn_nas_brand',    24, 24),
    ('cpu_16',           'syn_cpu',          16, 16),
    ('memory_16',        'syn_memory',       16, 16),
    ('temp_16',          'syn_temp',         16, 16),
    ('network_16',       'syn_network',      16, 16),
    ('storage_16',       'syn_storage',      16, 16),
    ('docker_20',        'syn_docker',       20, 20),
    ('download_10',      'syn_download',     10, 10),
    ('upload_10',        'syn_upload',       10, 10),
]

lines = []
lines.append('// Synology monitor page icons — 1-bit bitmap C arrays')
lines.append('// Generated from SVG sources via resvg + Pillow')
lines.append('#pragma once')
lines.append('')
lines.append('#include <stdint.h>')
lines.append('')

for png_name, var_name, w, h in icons:
    png_path = os.path.join(png_dir, f'{png_name}.png')
    img = Image.open(png_path).convert('1')
    assert img.size == (w, h), f'{png_name}: size mismatch {img.size} != ({w},{h})'

    stride = (w + 7) // 8

    bits = []
    for y in range(h):
        for byte_x in range(stride):
            byte = 0
            for bit in range(8):
                px = byte_x * 8 + bit
                if px < w:
                    px_val = img.getpixel((px, y))
                    if px_val == 0:
                        byte |= (1 << (7 - bit))
            bits.append(byte)

    var_upper = var_name.upper()
    lines.append(f'static constexpr int {var_upper}_WIDTH = {w};')
    lines.append(f'static constexpr int {var_upper}_HEIGHT = {h};')
    lines.append(f'static constexpr int {var_upper}_BYTES_PER_ROW = {stride};')
    lines.append(f'static_assert({var_upper}_WIDTH > 0, "{var_name} width must be positive");')
    lines.append(f'static_assert({var_upper}_HEIGHT > 0, "{var_name} height must be positive");')
    lines.append(f'static_assert({var_upper}_BYTES_PER_ROW == ({var_upper}_WIDTH + 7) / 8, "{var_name} row byte count mismatch");')

    byte_strs = [f'0x{b:02X}' for b in bits]
    rows = []
    for i in range(0, len(byte_strs), 12):
        rows.append('    ' + ', '.join(byte_strs[i:i+12]) + ',')
    lines.append(f'inline constexpr uint8_t {var_name}_bits[] = {{')
    lines.extend(rows)
    lines.append('};')
    lines.append(f'static_assert(sizeof({var_name}_bits) == {var_upper}_BYTES_PER_ROW * {var_upper}_HEIGHT, "{var_name} payload size mismatch");')
    lines.append('')

os.makedirs(out_dir, exist_ok=True)
out_path = os.path.join(out_dir, 'synology_icons.h')
with open(out_path, 'w', encoding='utf-8') as f:
    f.write('\n'.join(lines))

print(f'Written {out_path}')
print(f'Total icons: {len(icons)}')