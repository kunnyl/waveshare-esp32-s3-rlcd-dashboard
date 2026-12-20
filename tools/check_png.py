from PIL import Image
import os

png_dir = r'D:\Code\project\waveshareESP32-S3-RLCD-4.2\workspace\dashboard-pre\reference\synology-monochrome\png'

for fname in ['cpu_16.png', 'memory_16.png', 'docker_20.png']:
    path = os.path.join(png_dir, fname)
    img = Image.open(path)
    print(f'=== {fname}: mode={img.mode}, size={img.size} ===')
    print(f'Pixel values (0=black, 255=white in 1-bit):')
    vals = set(img.getdata())
    print(f'  unique values: {sorted(vals)}')
    
    # Print grid
    w, h = img.size
    pixels = list(img.getdata())
    for y in range(h):
        row = ''
        for x in range(w):
            row += '#' if pixels[y*w + x] == 0 else '.'
        print(f'  {y:2d}: {row}')
    print()