from PIL import Image
import numpy as np


def create_test_jpeg(filename="test.jpg"):
    # 1. 設定圖片大小 (16x16 像素)
    # 這剛好是 2x2 個 8x8 的區塊，非常適合除錯
    width, height = 16, 16

    # 2. 建立圖片 (RGB 模式)
    img = Image.new("RGB", (width, height), "white")
    pixels = img.load()

    # 3. 填入簡單的圖案
    # 左上 (0,0) -> (7,7): 純紅色
    for y in range(8):
        for x in range(8):
            pixels[x, y] = (255, 0, 0)

    # 右上 (8,0) -> (15,7): 純綠色
    for y in range(8):
        for x in range(8, 16):
            pixels[x, y] = (0, 255, 0)

    # 左下 (0,8) -> (7,15): 純藍色
    for y in range(8, 16):
        for x in range(8):
            pixels[x, y] = (0, 0, 255)

    # 右下 (8,8) -> (15,15): 黑白漸層 (測試亮度變化)
    for y in range(8, 16):
        for x in range(8, 16):
            val = (x - 8) * 30  # 產生 0~210 的灰階
            pixels[x, y] = (val, val, val)

    # 4. 儲存圖片
    # quality=75: 標準品質 (會產生標準量化表)
    # subsampling=0: 關鍵！這代表 4:4:4 (不進行色度抽樣)
    # 這樣你的 C++ Decoder 讀到的 Y, Cb, Cr 矩陣大小都會是一樣的 (16x16)
    img.save(filename, "JPEG", quality=75, subsampling=0)

    print(f"已建立測試圖片: {filename}")
    print("圖片特性: 16x16 pixels, Quality 75, Subsampling 4:4:4 (No subsampling)")


if __name__ == "__main__":
    create_test_jpeg()
