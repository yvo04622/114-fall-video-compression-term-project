#!/usr/bin/env python3
from PIL import Image
import sys

if len(sys.argv) < 2:
    print("Usage: python matrix.py <image_file>")
    sys.exit(1)

im = Image.open(sys.argv[1])
qtables = im.quantization
for k, v in qtables.items():
    print(f"Table {k}:")
    for i in range(8):
        print(v[i * 8 : (i + 1) * 8])
