import os
import numpy as np
import matplotlib.pyplot as plt
from PIL import Image

# ================= 設定區 =================
INPUT_DIR = "raw_images"  # 放您的原始 TIFF 檔的資料夾
JPEG_DIR = "test_jpegs"  # 腳本會把轉好的 JPEG 存在這
OUTPUT_DIR = "cpp_output"  # 請把 C++ 產出的 PPM 丟進這
REPORT_DIR = "report_assets"  # 最終生成的差異圖會在這
# =========================================


def setup_dirs():
    for d in [JPEG_DIR, REPORT_DIR]:
        if not os.path.exists(d):
            os.makedirs(d)
            print(f"[系統] 已建立資料夾: {d}")


def convert_tiff_to_jpeg():
    """將 TIFF 轉為不同採樣率的 JPEG 供測試用"""
    print("\n=== 階段 1: 準備測試 JPEG ===")
    if not os.path.exists(INPUT_DIR):
        print(f"錯誤: 找不到 '{INPUT_DIR}' 資料夾，請建立並放入 TIFF 檔。")
        return

    for filename in os.listdir(INPUT_DIR):
        if filename.lower().endswith((".tiff", ".tif", ".png")):
            name = os.path.splitext(filename)[0]
            img_path = os.path.join(INPUT_DIR, filename)

            try:
                img = Image.open(img_path).convert("RGB")

                # 1. 產生 4:4:4 (無採樣，畫質最好，最容易解碼)
                out_444 = os.path.join(JPEG_DIR, f"{name}_444.jpg")
                img.save(out_444, "JPEG", subsampling=0, quality=95)
                print(f" -> 已生成 4:4:4 測試檔: {out_444}")

                # 2. 產生 4:2:0 (標準採樣，考驗 Cb/Cr 處理與座標計算)
                out_420 = os.path.join(JPEG_DIR, f"{name}_420.jpg")
                img.save(out_420, "JPEG", subsampling=2, quality=95)
                print(f" -> 已生成 4:2:0 測試檔: {out_420}")

            except Exception as e:
                print(f"無法處理 {filename}: {e}")


def compare_results():
    """比對 C++ 產出的 PPM 與原始 JPEG"""
    print("\n=== 階段 2: 生成差異分析報告 ===")
    if not os.path.exists(OUTPUT_DIR):
        print(f"提示: 找不到 '{OUTPUT_DIR}'。請先執行您的 C++ Decoder，並將產出的 .ppm 檔放入此資料夾。")
        return

    # 搜尋所有 C++ 產出的 PPM 檔
    ppm_files = [f for f in os.listdir(OUTPUT_DIR) if f.endswith(".ppm")]

    if not ppm_files:
        print(f"在 '{OUTPUT_DIR}' 中找不到任何 .ppm 檔案。")
        return

    for ppm_file in ppm_files:
        # 嘗試尋找對應的 JPEG 來源檔案 (假設檔名類似: house_444.ppm -> house_444.jpg)
        base_name = os.path.splitext(ppm_file)[0]
        jpg_source = os.path.join(JPEG_DIR, base_name + ".jpg")
        ppm_path = os.path.join(OUTPUT_DIR, ppm_file)

        if not os.path.exists(jpg_source):
            print(f"警告: 找不到對應的來源圖 '{jpg_source}' 來比對 '{ppm_file}'，跳過。")
            continue

        try:
            # 讀取兩張圖
            img_cpp = Image.open(ppm_path).convert("RGB")
            img_ref = Image.open(jpg_source).convert("RGB")

            # 檢查尺寸
            if img_cpp.size != img_ref.size:
                print(f"尺寸不符! C++: {img_cpp.size}, Ref: {img_ref.size}。可能邊緣裁切處理不同。")
                img_ref = img_ref.resize(img_cpp.size)  # 強制縮放以進行比對 (僅供參考)

            # 轉為 Numpy Array 計算差異
            arr_cpp = np.array(img_cpp).astype(np.int16)
            arr_ref = np.array(img_ref).astype(np.int16)

            # 計算絕對差異圖 (Difference Map)
            diff = np.abs(arr_cpp - arr_ref)
            diff_avg = np.mean(diff, axis=2)  # 將 RGB 差異平均成灰階

            # 計算 MSE 與 PSNR
            mse = np.mean((arr_cpp - arr_ref) ** 2)
            if mse == 0:
                psnr = 100  # 完美
            else:
                max_pixel = 255.0
                psnr = 20 * np.log10(max_pixel / np.sqrt(mse))

            print(f"[{base_name}] 分析完成:")
            print(f"   - MSE (均方誤差): {mse:.4f} (越低越好)")
            print(f"   - PSNR (峰值訊噪比): {psnr:.2f} dB (通常 > 30 dB 為優質，> 50 dB 為極佳)")

            # 繪製並儲存報告圖
            fig, ax = plt.subplots(1, 3, figsize=(15, 5))

            ax[0].imshow(img_ref)
            ax[0].set_title("Standard JPEG (Reference)")
            ax[0].axis("off")

            ax[1].imshow(img_cpp)
            ax[1].set_title("Your Decoder Output")
            ax[1].axis("off")

            # 差異熱圖 (使用 'inferno' 配色，黑色代表無差異，亮色代表差異大)
            im = ax[2].imshow(diff_avg, cmap="inferno", vmin=0, vmax=50)
            ax[2].set_title(f"Difference Map (PSNR: {psnr:.1f} dB)")
            ax[2].axis("off")

            plt.colorbar(im, ax=ax[2], fraction=0.046, pad=0.04)

            save_path = os.path.join(REPORT_DIR, f"report_{base_name}.png")
            plt.savefig(save_path, bbox_inches="tight", dpi=150)
            plt.close()
            print(f"   - 報告圖已存至: {save_path}")

        except Exception as e:
            print(f"分析失敗: {e}")


if __name__ == "__main__":
    setup_dirs()

    # 步驟 1: 轉換格式
    # convert_tiff_to_jpeg()

    # 步驟 2:
    compare_results()
