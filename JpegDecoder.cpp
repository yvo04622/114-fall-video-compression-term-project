#include "JpegDecoder.hpp"

#include <fstream>
#include <iomanip>  // 用於 hex 輸出

using namespace std;

JpegDecoder::JpegDecoder() : m_width(0), m_height(0) {}

bool JpegDecoder::load(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "無法開啟檔案: " << filename << std::endl;
        return false;
    }

    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    m_data.resize(size);
    if (!file.read((char*)m_data.data(), size)) {
        return false;
    }

    std::cout << "已載入 JPEG 檔案，大小: " << size << " bytes." << std::endl;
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

        std::cout << "[Marker] 0x" << std::hex << std::uppercase << marker_full << std::dec;

        // 無長度欄位的 Marker
        if (marker == 0xD8) {
            std::cout << " (SOI)" << std::endl;
            continue;
        }
        if (marker == 0xD9) {
            std::cout << " (EOI)" << std::endl;
            break;
        }

        // 有長度欄位的 Marker
        uint16_t length = readWord(i);
        std::cout << " Length: " << length;

        // 根據 Marker 呼叫對應處理函式
        // length 包含它自己的 2 bytes，所以實際數據長度是 length - 2
        // 因為 readWord 已經把 i 推進了 2，所以現在 i 指向 payload 開頭

        switch (marker) {
            case 0xDB:
                std::cout << " (DQT)" << std::endl;
                parseDQT(i, length);
                break;
            case 0xC0:
                std::cout << " (SOF0)" << std::endl;
                parseSOF0(i, length);
                break;
            case 0xC4:
                std::cout << " (DHT)" << std::endl;
                parseDHT(i, length);
                break;
            case 0xDA:
                std::cout << " (SOS)" << std::endl;
                parseSOS(i, length);
                return;  // SOS 後面是數據，解析完通常就進入解碼迴圈
            default:
                std::cout << " (Skip)" << std::endl;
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
            cerr << "錯誤：檔案過早結束，無法讀取量化表 header！\n";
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
    // SOF0 結構: Precision(1), Height(2), Width(2)...
    uint8_t precision = m_data[offset];
    m_height = (m_data[offset + 1] << 8) | m_data[offset + 2];
    m_width = (m_data[offset + 3] << 8) | m_data[offset + 4];
    std::cout << "    -> Image Size: " << m_width << " x " << m_height << " (Precision: " << (int)precision << ")" << std::endl;
    offset += (length - 2);
}

void JpegDecoder::parseDHT(size_t& offset, uint16_t length) {
    // TODO：讀取 Huffman 表
    offset += (length - 2);
}

void JpegDecoder::parseSOS(size_t& offset, uint16_t length) {
    // SOS Header 結束後，後面緊接的就是壓縮數據
    size_t header_end = offset + (length - 2);
    std::cout << "    -> SOS Header processed. Bitstream starts at offset: " << header_end << std::endl;

    // 這裡我們初始化 BitReader 來示範如何讀取壓縮數據
    // 我們創建一個從數據區開始的 sub-vector (為了教學簡單，實際上用指標更好)
    std::vector<uint8_t> compressed_data(m_data.begin() + header_end, m_data.end());
    BitReader bitStream(compressed_data);

    std::cout << "    -> First 16 bits of compressed data: 0x" << std::hex << bitStream.getBits(16) << std::dec << std::endl;

    // 這裡不需要再更新 offset，因為 decode() 主迴圈在 SOS 後通常就終止或轉交給 MCU 解碼迴圈
}