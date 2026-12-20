import subprocess, os
from PIL import Image

resvg = r'C:\Users\liuku\tools\resvg.exe'
svg_dir = r'D:\Code\project\waveshareESP32-S3-RLCD-4.2\workspace\dashboard-pre\reference\synology-monochrome\svg'
out_dir = r'D:\Code\project\waveshareESP32-S3-RLCD-4.2\workspace\dashboard-pre\reference\synology-monochrome\png'
os.makedirs(out_dir, exist_ok=True)

plan = [
    ('01-nas-server.svg',           24, 'nas_server_24'),
    ('01-nas-brand-synology.svg',   24, 'nas_brand_24'),
    ('02-cpu.svg',                  16, 'cpu_16'),
    ('03-memory.svg',               16, 'memory_16'),
    ('04-temperature.svg',         16, 'temp_16'),
    ('05-network.svg',              16, 'network_16'),
    ('06-storage.svg',              16, 'storage_16'),
    ('07-docker.svg',               20, 'docker_20'),
    ('08-download.svg',             10, 'download_10'),
    ('09-upload.svg',               10, 'upload_10'),
]

# Render at 8x target size, then high-quality downscale + threshold
SCALE = 8

for svg_name, target_size, out_name in plan:
    svg_path = os.path.join(svg_dir, svg_name)
    big_size = target_size * SCALE
    big_path = os.path.join(out_dir, f'{out_name}_big.png')
    final_path = os.path.join(out_dir, f'{out_name}.png')

    # Step 1: render big
    subprocess.run([resvg, '-w', str(big_size), '-h', str(big_size), svg_path, big_path], check=True)

    # Step 2: load RGBA, composite on white background
    img = Image.open(big_path).convert('RGBA')
    bg = Image.new('RGBA', img.size, (255, 255, 255, 255))
    bg.paste(img, mask=img.split()[3])  # composite on white
    img = bg.convert('L')  # grayscale

    # Step 3: high-quality downscale
    img = img.resize((target_size, target_size), Image.LANCZOS)

    # Step 4: binary threshold
    img = img.point(lambda v: 0 if v < 128 else 255, '1')
    img.save(final_path)

    # Check
    vals = set(img.getdata())
    black_pct = list(img.getdata()).count(0) / (target_size * target_size) * 100
    print(f'{out_name}.png  {target_size}x{target_size}  black={black_pct:.1f}%  vals={sorted(vals)}')
    os.remove(big_path)