#pragma once
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

// 用來讀取 Bit 的輔助類別 (Inline 實作方便參考)
class BitReader {
   public:
    const uint8_t* data;
    size_t size;
    size_t pos;
    uint32_t buffer;
    int bits_count;

    BitReader(const std::vector<uint8_t>& raw_data) : data(raw_data.data()), size(raw_data.size()), pos(0), buffer(0), bits_count(0) {}

    // 讀取下一個 byte (自動處理 0xFF00 stuffing)
    void fillBuffer() {
        if (pos >= size) {
            buffer = (buffer << 8) | 0xFF;
            bits_count += 8;
            return;
        }
        uint8_t b = data[pos++];
        if (b == 0xFF) {
            if (pos < size && data[pos] == 0x00) {
                pos++;  // 跳過 stuffing byte
            }
        }
        buffer = (buffer << 8) | b;
        bits_count += 8;
    }

    // 讀取 n 個 bits
    uint32_t getBits(int n) {
        uint32_t res = 0;
        while (n > 0) {
            if (bits_count == 0)
                fillBuffer();
            int take = (n < bits_count) ? n : bits_count;
            int shift = bits_count - take;
            uint32_t mask = (1 << take) - 1;
            res = (res << take) | ((buffer >> shift) & mask);
            bits_count -= take;
            n -= take;
        }
        return res;
    }
};

class JpegDecoder {
   private:
    std::vector<uint8_t> m_data;  // 儲存整個檔案內容
    int m_width;
    int m_height;
    uint8_t m_QTables[4][64];
    bool m_QTableSet[4] = {false, false, false, false};

    // 輔助函式：讀取 Big-Endian 的 2 bytes (Word)
    uint16_t readWord(size_t& offset) {
        uint16_t val = (m_data[offset] << 8) | m_data[offset + 1];
        offset += 2;
        return val;
    }

   public:
    JpegDecoder();
    bool load(const std::string& filename);
    void decode();

    // 各階段解析函式
    void parseDQT(size_t& offset, uint16_t length);
    void parseSOF0(size_t& offset, uint16_t length);
    void parseDHT(size_t& offset, uint16_t length);
    void parseSOS(size_t& offset, uint16_t length);
};