#include "JpegDecoder.hpp"

#include <fstream>
#include <iomanip>  // 用於 hex 輸出
#include <sstream>

std::ofstream logfile("output.log");
const int ZIGZAG[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
                        41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
                        30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

JpegDecoder::JpegDecoder() : m_width(0), m_height(0) {}

static std::string bitsToString(int code, int len) {
    std::string s;
    for (int b = len - 1; b >= 0; --b) s.push_back(((code >> b) & 1) ? '1' : '0');
    return s;
}

bool JpegDecoder::load(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        logfile << "無法開啟檔案: " << filename << "\n";
        return false;
    }

    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    m_data.resize(size);
    if (!file.read((char*)m_data.data(), size)) {
        return false;
    }

    logfile << "已載入 JPEG 檔案，大小: " << size << " bytes." << "\n";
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

        logfile << "[Marker] 0x" << std::hex << std::uppercase << marker_full << std::dec;

        // 無長度欄位的 Marker
        if (marker == 0xD8) {
            logfile << " (SOI)" << "\n";
            continue;
        }
        if (marker == 0xD9) {
            logfile << " (EOI)" << "\n";
            break;
        }

        // 有長度欄位的 Marker
        uint16_t length = readWord(i);
        logfile << " Length: " << length;

        // 根據 Marker 呼叫對應處理函式
        // length 包含它自己的 2 bytes，所以實際數據長度是 length - 2
        // 因為 readWord 已經把 i 推進了 2，所以現在 i 指向 payload 開頭

        switch (marker) {
            case 0xDB:
                logfile << " (DQT)" << "\n";
                parseDQT(i, length);
                break;
            case 0xC0:
                logfile << " (SOF0)" << "\n";
                parseSOF0(i, length);
                break;
            case 0xC4:
                logfile << " (DHT)" << "\n";
                parseDHT(i, length);
                break;
            case 0xDA:
                logfile << " (SOS)" << "\n";
                parseSOS(i, length);
                return;  // SOS 後面是數據，解析完通常就進入解碼迴圈
            default:
                logfile << " (Skip)" << "\n";
                i += (length - 2);
                break;
        }
    }
}

void JpegDecoder::parseDQT(size_t& offset, uint16_t length) {
    // 讀取量化表 (64 bytes each) — 不要在一開始就修改 offset
    size_t end_offset = offset + (length - 2);
    logfile << "  [DQT 解析開始] 預計讀取到 offset: " << end_offset << "\n";
    while (offset < end_offset) {
        if (offset >= m_data.size()) {
            logfile << "錯誤：檔案過早結束，無法讀取量化表 header!\n";
            return;
        }

        // 先讀table的id
        uint8_t info = m_data[offset++];

        // 高 4 bits: 精度 (0 = 8-bit, 1 = 16-bit)
        // 低 4 bits: 量化表 ID (0 ~ 3)
        int precision = (info >> 4);
        int table_id = (info & 0x0F);

        logfile << "    -> 發現量化表 ID: " << table_id << " (精度: " << (precision == 0 ? "8-bit" : "16-bit") << ")\n";

        // 逐項讀取 64 個值；如果 table_id 超出範圍，仍需消耗資料但不要寫入陣列
        for (int i = 0; i < 64; ++i) {
            if (offset >= m_data.size()) {
                logfile << "錯誤：檔案過早結束，無法讀取量化表資料！\n";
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
                    logfile << "錯誤：檔案過早結束，無法讀取 16-bit 量化表資料！\n";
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
            logfile << "       前8個數值: ";
            for (int k = 0; k < 8; k++) {
                logfile << (int)m_QTables[table_id][k] << " ";
            }
            logfile << "...\n";
        } else {
            logfile << "       (已略過不合法的 table_id 資料)\n";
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

    logfile << "  [SOF0 解析]\n";
    logfile << "    -> 尺寸: " << width << " x " << height << "\n";
    logfile << "    -> 精度: " << (int)precision << " bits\n";
    logfile << "    -> 通道數: " << (int)numComponents << "\n";

    if (precision != 8) {
        logfile << "錯誤: 只支援 8-bit 精度 JPEG!\n";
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
        logfile << "    -> Component " << (int)id << " [" << name << "]:\n";
        logfile << "       - Sampling: H=" << comp.hSampling << ", V=" << comp.vSampling << "\n";
        logfile << "       - Quant Table ID: " << (int)quantTableId << "\n";
    }
}

void JpegDecoder::parseDHT(size_t& offset, uint16_t length) {
    size_t end_offset = offset + (length - 2);

    logfile << "  [DHT 解析]\n";

    while (offset < end_offset) {
        // 1. 讀取 Table 資訊 (1 byte)
        uint8_t info = m_data[offset++];

        // 高 4 位: Class (0=DC, 1=AC)
        // 低 4 位: ID (0~3, 通常是 0 或 1)
        int tableClass = (info >> 4);
        int tableId = (info & 0x0F);

        // 檢查一下範圍，避免陣列越界
        if (tableId > 1) {
            logfile << "    警告: 發現 ID > 1 的 Huffman 表，暫不支援，跳過。\n";
            // 這裡其實應該要根據 counts 計算長度跳過，但為了簡化先只做警告
        }

        logfile << "    -> 發現表: " << (tableClass == 0 ? "DC" : "AC") << " (ID: " << tableId << ")\n";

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

        logfile << "       包含符號總數: " << totalSymbols << "\n";

        // 3. 讀取對應數量的符號 (Symbols)
        for (int i = 0; i < totalSymbols; ++i) {
            if (offset >= m_data.size()) {
                logfile << "錯誤: DHT 讀取越界！\n";
                return;
            }
            huff.symbols.push_back(m_data[offset++]);
        }
        buildHuffmanCodes(huff);
    }
}

void JpegDecoder::parseSOS(size_t& offset, uint16_t length) {
    logfile << "  [SOS 解析]" << std::endl;

    // 1. 讀取 Scan 裡包含幾個 Component (通常是 3)
    uint8_t numComponents = m_data[offset++];
    logfile << "    -> 掃描通道數: " << (int)numComponents << std::endl;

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
                logfile << "    -> Component " << (int)compID << " 使用 DC表[" << dcTableID << "] AC表[" << acTableID << "]" << std::endl;
            }
        }
    }

    // 3. 跳過 3 bytes 的 Spectral Selection (基本型 JPEG 用不到，通常是 00 3F 00)
    offset += 3;

    // --- SOS Header 解析結束，後面就是壓縮數據流 ---
    size_t startOffset = offset;
    logfile << "    -> 壓縮數據流開始於 Offset: " << startOffset << std::endl;

    // 4. 找到壓縮資料的結尾（遇到下一個 marker: 0xFF followed by non-0x00）
    size_t scanEnd = startOffset;
    while (scanEnd + 1 < m_data.size()) {
        if (m_data[scanEnd] == 0xFF) {
            if (m_data[scanEnd + 1] != 0x00) {
                // 下一個 marker 出現，stop before this 0xFF
                break;
            } else {
                // stuffing, skip both
                scanEnd += 2;
                continue;
            }
        }
        scanEnd++;
    }

    logfile << "    -> 壓縮數據流結束於 Offset: " << scanEnd << std::endl;

    // 4. 準備 BitReader (只包含 entropy-coded 範圍)
    std::vector<uint8_t> compressedData(m_data.begin() + startOffset, m_data.begin() + scanEnd);
    // Debug: dump first bytes of compressedData
    logfile << "    -> compressedData size=" << compressedData.size() << " bytes. Start bytes: ";
    for (size_t i = 0; i < compressedData.size() && i < 32; ++i) {
        logfile << std::hex << std::setw(2) << std::setfill('0') << (int)compressedData[i] << " ";
    }
    logfile << std::dec << "\n";
    BitReader bitReader(compressedData);
    processScan(bitReader);

    // 5. 開始解碼 MCU (這是下一階段的重點)
    // processMCUs(bitReader);
}

void JpegDecoder::buildHuffmanCodes(HuffmanTable& table) {
    int code = 0;    // 目前生成的編碼數值
    int symIdx = 0;  // 目前讀到第幾個符號

    table.codeMap.clear();  // 清空舊資料

    logfile << "       [生成 Huffman Codes]\n";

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
                logfile << "         長度=" << len << " Code=" << std::setw(4) << std::hex << code << std::dec << " (bin: ";
                // 簡單印出二進位樣子
                for (int b = len - 1; b >= 0; b--) logfile << ((code >> b) & 1);
                logfile << ") -> Symbol=0x" << std::hex << (int)symbol << std::dec << "\n";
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

    // Detailed diagnostics when decoding fails
    logfile << "錯誤: Huffman 解碼失敗 (找不到對應符號)!\n";
    logfile << "  -> last read length=" << length << " code=0x" << std::hex << code << std::dec << " (bits=" << bitsToString(code, length) << ")\n";

    // Print a small sample of the Huffman table (first 20 entries)
    logfile << "  -> Huffman table sample (len,code)->sym:\n";
    int cnt = 0;
    for (auto& it : table.codeMap) {
        if (cnt++ >= 20)
            break;
        int tlen = it.first.first;
        int tcode = it.first.second;
        int tsym = it.second;
        logfile << "       (" << tlen << ",0x" << std::hex << tcode << std::dec << ") -> 0x" << std::hex << tsym << std::dec << "\n";
    }

    // Peek next bits from stream for context
    uint32_t next32 = br.peekBits(32);
    logfile << "  -> Next 32 bits (peek): 0x" << std::hex << next32 << std::dec << " (bin: " << bitsToString(next32, 32) << ")\n";

    // Also show the exact sequence of bits that were read (non-destructively)
    BitReader tmp = br;
    std::string seq;
    for (int i = 0; i < 32; ++i) {
        if (tmp.bits_count == 0)
            tmp.fillBuffer();
        // if marker encountered while peeking, stop
        if (tmp.markerFound())
            break;
        int b = tmp.getBits(1);
        seq.push_back(b ? '1' : '0');
    }
    logfile << "  -> Next bits (first up to 32 read non-destructively): " << seq << "\n";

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

    // Determine maximum sampling factors (to compute MCU size)
    int maxHS = 1, maxVS = 1;
    for (auto& c : m_components) {
        if (c.hSampling > maxHS)
            maxHS = c.hSampling;
        if (c.vSampling > maxVS)
            maxVS = c.vSampling;
    }

    int mcuWidth = 8 * maxHS;
    int mcuHeight = 8 * maxVS;
    int mcuCols = (m_width + mcuWidth - 1) / mcuWidth;
    int mcuRows = (m_height + mcuHeight - 1) / mcuHeight;

    logfile << "  [開始解碼與轉換...] MCU size=" << mcuWidth << "x" << mcuHeight << std::endl;

    // Storage for blocks per component per MCU
    // compBlocks[compIndex][blockIndex][64]
    for (int mcuY = 0; mcuY < mcuRows; ++mcuY) {
        for (int mcuX = 0; mcuX < mcuCols; ++mcuX) {
            // decode blocks for each component according to sampling
            std::vector<std::vector<float>> compBlocks[m_components.size()];

            for (size_t ci = 0; ci < m_components.size(); ++ci) {
                Component& comp = m_components[ci];
                int nBlocks = comp.hSampling * comp.vSampling;
                compBlocks[ci].resize(nBlocks);

                for (int b = 0; b < nBlocks; ++b) {
                    int coeffs[64];
                    std::fill(coeffs, coeffs + 64, 0);
                    processBlock(comp, br, coeffs);
                    // dequantize
                    for (int k = 0; k < 64; ++k) coeffs[k] *= m_QTables[comp.quantTableID][k];
                    // idct
                    compBlocks[ci][b].resize(64);
                    performIDCT(coeffs, compBlocks[ci][b].data());
                }
            }

            // Now fill pixels for this MCU
            for (int by = 0; by < mcuHeight; ++by) {
                for (int bx = 0; bx < mcuWidth; ++bx) {
                    int pixelX = mcuX * mcuWidth + bx;
                    int pixelY = mcuY * mcuHeight + by;
                    if (pixelX >= m_width || pixelY >= m_height)
                        continue;

                    // For each component, find the block and sample within block
                    float compY = 0, compCb = 0, compCr = 0;

                    for (size_t ci = 0; ci < m_components.size(); ++ci) {
                        Component& comp = m_components[ci];

                        // 計算縮放比例 (例如 Y=1, Cb=2)
                        int scaleX = maxHS / comp.hSampling;
                        int scaleY = maxVS / comp.vSampling;

                        // 必須先除以 scale 才能知道它在該通道的真實座標
                        int blockCol = (bx / scaleX) / 8;
                        int blockRow = (by / scaleY) / 8;

                        // 安全限制，避免因為整除導致 index 超出範圍
                        if (blockCol >= comp.hSampling)
                            blockCol = comp.hSampling - 1;
                        if (blockRow >= comp.vSampling)
                            blockRow = comp.vSampling - 1;

                        int blockIndex = blockRow * comp.hSampling + blockCol;

                        // 關鍵：要先除以 scaleX，再取餘數 8。
                        int inX = (bx / scaleX) % 8;
                        int inY = (by / scaleY) % 8;

                        float val = compBlocks[ci][blockIndex][inY * 8 + inX];

                        // assign to Y/Cb/Cr according to component id
                        if (comp.id == 1)
                            compY = val + 128.0f;
                        else if (comp.id == 2)
                            compCb = val;
                        else if (comp.id == 3)
                            compCr = val;
                    }

                    int R = (int)(compY + 1.402f * compCr);
                    int G = (int)(compY - 0.344136f * compCb - 0.714136f * compCr);
                    int B = (int)(compY + 1.772f * compCb);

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
        logfile << "沒有影像數據可以儲存！" << std::endl;
        return;
    }

    std::ofstream outFile(filename, std::ios::binary);
    if (!outFile.is_open()) {
        logfile << "無法開啟輸出檔案: " << filename << std::endl;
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
    logfile << "圖片已儲存至: " << filename << std::endl;
}