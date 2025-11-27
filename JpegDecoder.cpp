#include "JpegDecoder.hpp"

#include <fstream>
#include <iomanip>  // 用於 hex 輸出
const int ZIGZAG[64] = {0,  1,  5,  6,  14, 15, 27, 28, 2,  4,  7,  13, 16, 26, 29, 42, 3,  8,  12, 17, 25, 30,
                        41, 43, 9,  11, 18, 24, 31, 40, 44, 53, 10, 19, 23, 32, 39, 45, 52, 54, 20, 22, 33, 38,
                        46, 51, 55, 60, 21, 34, 37, 47, 50, 56, 59, 61, 35, 36, 48, 49, 57, 58, 62, 63};

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

JpegDecoder::JpegDecoder() : m_width(0), m_height(0) {}

bool JpegDecoder::load(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "無法開啟檔案: " << filename << "\n";
        return false;
    }

    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    m_data.resize(size);
    if (!file.read((char*)m_data.data(), size)) {
        return false;
    }

    cout << "已載入 JPEG 檔案，大小: " << size << " bytes." << "\n";
    return true;
}

void JpegDecoder::decode() {
    size_t i = 0;
    while (i < m_data.size()) {
        if (m_data[i] != 0xFF) {
            i++;
            continue;  // 尋找 Marker
        }

        uint8_t marker = m_data[i + 1];
        uint16_t marker_full = (0xFF << 8) | marker;
        i += 2;

        cout << "[Marker] 0x" << std::hex << std::uppercase << marker_full << std::dec;

        // 無長度欄位的 Marker
        if (marker == 0xD8) {
            cout << " (SOI)" << "\n";
            continue;
        }
        if (marker == 0xD9) {
            cout << " (EOI)" << "\n";
            break;
        }

        // 有長度欄位的 Marker
        uint16_t length = readWord(i);
        cout << " Length: " << length;

        // 根據 Marker 呼叫對應處理函式
        // length 包含它自己的 2 bytes，所以實際數據長度是 length - 2
        // 因為 readWord 已經把 i 推進了 2，所以現在 i 指向 payload 開頭

        switch (marker) {
            case 0xDB:
                cout << " (DQT)" << "\n";
                parseDQT(i, length);
                break;
            case 0xC0:
                cout << " (SOF0)" << "\n";
                parseSOF0(i, length);
                break;
            case 0xC4:
                cout << " (DHT)" << "\n";
                parseDHT(i, length);
                break;
            case 0xDA:
                cout << " (SOS)" << "\n";
                parseSOS(i, length);
                return;  // SOS 後面是數據，解析完通常就進入解碼迴圈
            default:
                cout << " (Skip)" << "\n";
                i += (length - 2);
                break;
        }
    }
}

void JpegDecoder::parseDQT(size_t& offset, uint16_t length) {
    // 讀取量化表 (64 bytes each) — 不要在一開始就修改 offset
    size_t end_offset = offset + (length - 2);
    cout << "  [DQT 解析開始] 預計讀取到 offset: " << end_offset << "\n";
    while (offset < end_offset) {
        if (offset >= m_data.size()) {
            cerr << "錯誤：檔案過早結束，無法讀取量化表 header!\n";
            return;
        }

        // 先讀table的id
        uint8_t info = m_data[offset++];

        // 高 4 bits: 精度 (0 = 8-bit, 1 = 16-bit)
        // 低 4 bits: 量化表 ID (0 ~ 3)
        int precision = (info >> 4);
        int table_id = (info & 0x0F);

        cout << "    -> 發現量化表 ID: " << table_id << " (精度: " << (precision == 0 ? "8-bit" : "16-bit") << ")\n";

        // 逐項讀取 64 個值；如果 table_id 超出範圍，仍需消耗資料但不要寫入陣列
        for (int i = 0; i < 64; ++i) {
            if (offset >= m_data.size()) {
                cerr << "錯誤：檔案過早結束，無法讀取量化表資料！\n";
                return;
            }

            if (precision == 0) {
                uint8_t val = m_data[offset++];
                if (table_id >= 0 && table_id < 4) {
                    m_QTables[table_id][i] = val;
                }
            } else {
                // 16-bit: 讀兩個 bytes（簡單處理：取高/低其中一個作示範）
                if (offset + 1 >= m_data.size()) {
                    cerr << "錯誤：檔案過早結束，無法讀取 16-bit 量化表資料！\n";
                    return;
                }
                uint8_t high = m_data[offset++];
                uint8_t low = m_data[offset++];
                (void)low;           // 避免未使用變數的編譯警告（簡化處理：只保留 high）
                uint8_t val = high;  // 簡化處理：只保留一個 byte
                if (table_id >= 0 && table_id < 4) {
                    m_QTables[table_id][i] = val;
                }
            }
        }

        if (table_id >= 0 && table_id < 4) {
            m_QTableSet[table_id] = true;

            // 印出來檢查 (只印前 8 個數字)
            cout << "       前8個數值: ";
            for (int k = 0; k < 8; k++) {
                cout << (int)m_QTables[table_id][k] << " ";
            }
            cout << "...\n";
        } else {
            cout << "       (已略過不合法的 table_id 資料)\n";
        }
    }

    // 確保把 offset 推到 payload 結束位置
    offset = end_offset;
}

void JpegDecoder::parseSOF0(size_t& offset, uint16_t length) {
    // 1. 讀取基本資訊
    uint8_t precision = m_data[offset++];
    uint16_t height = readWord(offset);
    uint16_t width = readWord(offset);
    uint8_t numComponents = m_data[offset++];

    // 存入成員變數
    m_height = height;
    m_width = width;

    cout << "  [SOF0 解析]\n";
    cout << "    -> 尺寸: " << width << " x " << height << "\n";
    cout << "    -> 精度: " << (int)precision << " bits\n";
    cout << "    -> 通道數: " << (int)numComponents << "\n";

    if (precision != 8) {
        std::cerr << "錯誤: 只支援 8-bit 精度 JPEG!\n";
        return;
    }

    // 2. 讀取每個通道的詳細資訊
    // 先清空，避免重複呼叫時累積
    m_components.clear();

    for (int i = 0; i < numComponents; ++i) {
        uint8_t id = m_data[offset++];
        uint8_t samplingByte = m_data[offset++];
        uint8_t quantTableId = m_data[offset++];

        Component comp;
        comp.id = id;
        // 高 4 位是水平因子，低 4 位是垂直因子
        comp.hSampling = (samplingByte >> 4) & 0x0F;
        comp.vSampling = (samplingByte & 0x0F);
        comp.quantTableID = quantTableId;

        m_components.push_back(comp);

        // 印出詳細資訊方便除錯
        string name = (id == 1) ? "Y (亮度)" : (id == 2 ? "Cb (藍色差)" : "Cr (紅色差)");
        cout << "    -> Component " << (int)id << " [" << name << "]:\n";
        cout << "       - Sampling: H=" << comp.hSampling << ", V=" << comp.vSampling << "\n";
        cout << "       - Quant Table ID: " << (int)quantTableId << "\n";
    }
}

void JpegDecoder::parseDHT(size_t& offset, uint16_t length) {
    size_t end_offset = offset + (length - 2);

    cout << "  [DHT 解析]\n";

    while (offset < end_offset) {
        // 1. 讀取 Table 資訊 (1 byte)
        uint8_t info = m_data[offset++];

        // 高 4 位: Class (0=DC, 1=AC)
        // 低 4 位: ID (0~3, 通常是 0 或 1)
        int tableClass = (info >> 4);
        int tableId = (info & 0x0F);

        // 檢查一下範圍，避免陣列越界
        if (tableId > 1) {
            std::cerr << "    警告: 發現 ID > 1 的 Huffman 表，暫不支援，跳過。\n";
            // 這裡其實應該要根據 counts 計算長度跳過，但為了簡化先只做警告
        }

        cout << "    -> 發現表: " << (tableClass == 0 ? "DC" : "AC") << " (ID: " << tableId << ")\n";

        // 取得對應的表結構參考
        HuffmanTable& huff = m_huffmanTables[tableClass][tableId];
        huff.symbols.clear();  // 清空舊資料
        huff.set = true;

        // 2. 讀取 16 bytes 的數量表 (Counts)
        // counts[i] 代表長度為 (i+1) bits 的 Huffman Code 共有幾個
        int totalSymbols = 0;
        for (int i = 0; i < 16; ++i) {
            huff.counts[i] = m_data[offset++];
            totalSymbols += huff.counts[i];
        }

        cout << "       包含符號總數: " << totalSymbols << "\n";

        // 3. 讀取對應數量的符號 (Symbols)
        for (int i = 0; i < totalSymbols; ++i) {
            if (offset >= m_data.size()) {
                std::cerr << "錯誤: DHT 讀取越界！\n";
                return;
            }
            huff.symbols.push_back(m_data[offset++]);
        }
        buildHuffmanCodes(huff);
    }
}

void JpegDecoder::parseSOS(size_t& offset, uint16_t length) {
    std::cout << "  [SOS 解析]" << std::endl;

    // 1. 讀取 Scan 裡包含幾個 Component (通常是 3)
    uint8_t numComponents = m_data[offset++];
    std::cout << "    -> 掃描通道數: " << (int)numComponents << std::endl;

    // 2. 迴圈讀取每個 Component 的 Huffman 表設定
    for (int i = 0; i < numComponents; ++i) {
        uint8_t compID = m_data[offset++];     // Component ID (1=Y, 2=Cb, 3=Cr)
        uint8_t tableInfo = m_data[offset++];  // 高4位=DC表ID, 低4位=AC表ID

        int dcTableID = (tableInfo >> 4);
        int acTableID = (tableInfo & 0x0F);

        // 找到對應的 Component 並更新設定
        // 注意：m_components 的順序通常是 Y, Cb, Cr，但為了保險還是比對一下 ID
        for (auto& comp : m_components) {
            if (comp.id == compID) {
                comp.dcTableID = dcTableID;
                comp.acTableID = acTableID;
                std::cout << "    -> Component " << (int)compID << " 使用 DC表[" << dcTableID << "] AC表[" << acTableID << "]" << std::endl;
            }
        }
    }

    // 3. 跳過 3 bytes 的 Spectral Selection (基本型 JPEG 用不到，通常是 00 3F 00)
    offset += 3;

    // --- SOS Header 解析結束，後面就是壓縮數據流 ---
    size_t startOffset = offset;
    std::cout << "    -> 壓縮數據流開始於 Offset: " << startOffset << std::endl;

    // 4. 準備 BitReader
    // 建立一個從 startOffset 開始到檔案結尾的 vector
    // (效能優化提示：這裡用 vector copy 會慢，未來可用指標優化，但專題先求有)
    std::vector<uint8_t> compressedData(m_data.begin() + startOffset, m_data.end());
    BitReader bitReader(compressedData);
    processScan(bitReader);

    // 5. 開始解碼 MCU (這是下一階段的重點)
    // processMCUs(bitReader);

    // 目前先暫停在這裡，讓你測試編譯與執行
}

void JpegDecoder::buildHuffmanCodes(HuffmanTable& table) {
    int code = 0;    // 目前生成的編碼數值
    int symIdx = 0;  // 目前讀到第幾個符號

    table.codeMap.clear();  // 清空舊資料

    cout << "       [生成 Huffman Codes]\n";

    // 遍歷長度 1 ~ 16
    for (int len = 1; len <= 16; len++) {
        int count = table.counts[len - 1];  // 取得該長度有幾個 codes

        // 分配編碼給這些符號
        for (int i = 0; i < count; i++) {
            // 取得對應的符號
            uint8_t symbol = table.symbols[symIdx++];

            // 存入 Map: {長度, 數值} -> 符號
            table.codeMap[{len, code}] = symbol;

            // 印出來除錯 (只印前幾個就好，不然太多)
            if (len <= 4 || (len == 16 && i < 2)) {
                cout << "         長度=" << len << " Code=" << std::setw(4) << std::hex << code << std::dec << " (bin: ";
                // 簡單印出二進位樣子
                for (int b = len - 1; b >= 0; b--) cout << ((code >> b) & 1);
                cout << ") -> Symbol=0x" << std::hex << (int)symbol << std::dec << "\n";
            }

            // 同一長度，下一個 Code 加 1
            code++;
        }

        // 準備進入下一個長度，編碼左移一位 (相當於乘 2)
        code <<= 1;
    }
}

uint8_t JpegDecoder::decodeHuffman(HuffmanTable& table, BitReader& br) {
    int code = 0;
    int length = 0;

    // 最多讀 16 bits (Huffman 限制)
    for (int i = 0; i < 16; ++i) {
        int bit = br.getBits(1);  // 讀 1 bit
        code = (code << 1) | bit;
        length++;

        // 查表：是否存在 {length, code}
        if (table.codeMap.count({length, code})) {
            return table.codeMap[{length, code}];
        }
    }

    std::cerr << "錯誤: Huffman 解碼失敗 (找不到對應符號)!" << std::endl;
    return 0;
}

int JpegDecoder::extend(int val, int category) {
    // category 代表讀取了幾個 bits (也就是幅度)
    // 如果 val < (2^(category-1))，代表它是負數，需要做修正
    // 修正公式: val + (-1 << category) + 1

    if (category > 0 && val < (1 << (category - 1))) {
        val += ((-1) << category) + 1;
    }
    return val;
}

void JpegDecoder::processBlock(Component& comp, BitReader& br, int* block) {
    // 初始化 block 為全 0
    // block 存放的是 Zig-Zag 順序的係數
    std::fill(block, block + 64, 0);

    // -------------------------
    // 1. 解碼 DC 係數
    // -------------------------
    // 取得該 Component 的 Huffman 表
    HuffmanTable& dcTable = m_huffmanTables[0][comp.dcTableID];

    // 讀取 DC 係數的長度 (Category)
    uint8_t dcLen = decodeHuffman(dcTable, br);

    // 讀取實際數值 (Diff)
    int dcDiff = 0;
    if (dcLen > 0) {
        int bits = br.getBits(dcLen);
        dcDiff = extend(bits, dcLen);
    }

    // DC 值 = 上一個 DC + Diff
    comp.prevDC += dcDiff;
    block[0] = comp.prevDC;  // DC 係數放在 index 0

    // -------------------------
    // 2. 解碼 AC 係數 (1 ~ 63)
    // -------------------------
    HuffmanTable& acTable = m_huffmanTables[1][comp.acTableID];

    for (int k = 1; k < 64; ++k) {
        // 讀取 Symbol
        uint8_t symbol = decodeHuffman(acTable, br);

        // 特殊情況 1: EOB (End of Block, 0x00)
        // 代表後面全都是 0，不用解了
        if (symbol == 0x00) {
            break;
        }

        // 特殊情況 2: ZRL (Zero Run Length, 0xF0)
        // 代表連續 16 個 0
        if (symbol == 0xF0) {
            k += 15;  // 迴圈本身會 +1，所以這裡加 15
            continue;
        }

        // 一般情況: 高 4 位是 Run (前面有幾個 0), 低 4 位是 Size (數值長度)
        int run = (symbol >> 4);
        int size = (symbol & 0x0F);

        // 讀取數值
        int val = 0;
        if (size > 0) {
            int bits = br.getBits(size);
            val = extend(bits, size);
        }

        // 填入 Block
        k += run;  // 跳過前面的 0

        if (k < 64) {
            block[k] = val;
        } else {
            // 如果超過 63，通常是 JPEG 檔案有損壞或惡意構造
            // 這裡簡單忽略
        }
    }
}

void JpegDecoder::processScan(BitReader& br) {
    // 初始化 RGB Buffer (大小: 寬 * 高 * 3 byte)
    m_rgbBuffer.resize(m_width * m_height * 3);

    int mcuWidth = 8;
    int mcuHeight = 8;
    int mcuCols = (m_width + mcuWidth - 1) / mcuWidth;
    int mcuRows = (m_height + mcuHeight - 1) / mcuHeight;

    // 暫存每個 MCU 的 Y, Cb, Cr 數據 (8x8 float block)
    // 假設 4:4:4，每個 component 只有一個 block
    int coeffs[64];     // 存放解碼出的係數 (ZigZag order)
    float yBlock[64];   // 存放 IDCT 後的 Y
    float cbBlock[64];  // 存放 IDCT 後的 Cb
    float crBlock[64];  // 存放 IDCT 後的 Cr

    std::cout << "  [開始解碼與轉換...]" << std::endl;

    for (int mcuY = 0; mcuY < mcuRows; ++mcuY) {
        for (int mcuX = 0; mcuX < mcuCols; ++mcuX) {
            // --- 1. 依序解碼 Y, Cb, Cr Block ---
            // 注意：這裡假設順序固定是 Y -> Cb -> Cr (標準 JPEG)
            // 且假設 4:4:4 (每個通道各 1 個 block)

            // 處理 Y
            processBlock(m_components[0], br, coeffs);
            // 反量化
            for (int k = 0; k < 64; k++) coeffs[k] *= m_QTables[m_components[0].quantTableID][k];
            // IDCT
            performIDCT(coeffs, yBlock);

            // 處理 Cb
            processBlock(m_components[1], br, coeffs);
            for (int k = 0; k < 64; k++) coeffs[k] *= m_QTables[m_components[1].quantTableID][k];
            performIDCT(coeffs, cbBlock);

            // 處理 Cr
            processBlock(m_components[2], br, coeffs);
            for (int k = 0; k < 64; k++) coeffs[k] *= m_QTables[m_components[2].quantTableID][k];
            performIDCT(coeffs, crBlock);

            // --- 2. 色彩空間轉換 (YCbCr -> RGB) 並填入 Buffer ---
            // 遍歷這個 8x8 Block 的每一個像素
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    // 計算在整張圖的絕對座標
                    int pixelX = mcuX * 8 + x;
                    int pixelY = mcuY * 8 + y;

                    // 邊界檢查 (如果是邊緣的 MCU，可能會超出圖片實際大小)
                    if (pixelX >= m_width || pixelY >= m_height)
                        continue;

                    // Y 需要 +128 嗎？JPEG spec 說 IDCT 輸出要 +128 回復到 0-255
                    // Cb, Cr 也是。

                    float Y = yBlock[y * 8 + x] + 128.0f;
                    float Cb = cbBlock[y * 8 + x];  // Cb, Cr 是色差，不需要+128，因為公式裡會處理
                    float Cr = crBlock[y * 8 + x];

                    // 這裡採用最通用的 JPEG 轉換公式：
                    int R = (int)(Y + 1.402f * Cr);
                    int G = (int)(Y - 0.344136f * Cb - 0.714136f * Cr);
                    int B = (int)(Y + 1.772f * Cb);

                    // 填入 Buffer
                    int bufferIdx = (pixelY * m_width + pixelX) * 3;
                    m_rgbBuffer[bufferIdx] = clamp(R);
                    m_rgbBuffer[bufferIdx + 1] = clamp(G);
                    m_rgbBuffer[bufferIdx + 2] = clamp(B);
                }
            }
        }
    }
    std::cout << "  [解碼完成] 圖片已存入記憶體。" << std::endl;
}

void JpegDecoder::performIDCT(int* inputCoeffs, float* outputBlock) {
    // 1. 先做 Zig-Zag 還原：把 1D 係數放回 2D 矩陣 (8x8)
    int grid[8][8];
    for (int i = 0; i < 64; ++i) {
        int pos = ZIGZAG[i];
        int row = pos / 8;
        int col = pos % 8;
        grid[row][col] = inputCoeffs[i];
    }

    // 2. 執行 IDCT 公式
    // f(x,y) = 1/4 * sum_u sum_v C(u)C(v) F(u,v) cos(...) cos(...)
    for (int x = 0; x < 8; ++x) {
        for (int y = 0; y < 8; ++y) {
            float sum = 0.0f;

            for (int u = 0; u < 8; ++u) {
                for (int v = 0; v < 8; ++v) {
                    float Cu = (u == 0) ? (1.0f / sqrt(2.0f)) : 1.0f;
                    float Cv = (v == 0) ? (1.0f / sqrt(2.0f)) : 1.0f;

                    sum += Cu * Cv * grid[u][v] * cos((2 * x + 1) * u * M_PI / 16.0) * cos((2 * y + 1) * v * M_PI / 16.0);
                }
            }
            // 存入 outputBlock (線性儲存 8x8)
            outputBlock[x * 8 + y] = 0.25f * sum;
        }
    }
}

void JpegDecoder::savePPM(const std::string& filename) {
    if (m_rgbBuffer.empty()) {
        std::cerr << "沒有影像數據可以儲存！" << std::endl;
        return;
    }

    std::ofstream outFile(filename, std::ios::binary);
    if (!outFile.is_open()) {
        std::cerr << "無法開啟輸出檔案: " << filename << std::endl;
        return;
    }

    // 寫入 Header
    // P6: Binary PPM
    // width height
    // 255: Max color value
    outFile << "P6\n" << m_width << " " << m_height << "\n255\n";

    // 寫入像素數據
    outFile.write(reinterpret_cast<const char*>(m_rgbBuffer.data()), m_rgbBuffer.size());

    outFile.close();
    std::cout << "圖片已儲存至: " << filename << std::endl;
}