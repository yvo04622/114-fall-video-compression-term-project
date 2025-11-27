#pragma once
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <vector>

using namespace std;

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

struct HuffmanTable {
    uint8_t counts[16];            // 紀錄每個位元長度 (1~16) 有幾個 Code
    std::vector<uint8_t> symbols;  // 依序存放對應的數值 (Symbol)

    // 新增：查找表 (Lookup Table)
    // Key: pair<int, int> -> {長度 (length), 編碼數值 (code)}
    // Value: uint8_t -> 對應的符號 (symbol)
    map<pair<int, int>, uint8_t> codeMap;

    bool set = false;  // 標記是否已讀取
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

    struct Component {
        int id;            // 1=Y, 2=Cb, 3=Cr
        int hSampling;     // 水平採樣因子 (Horizontal Sampling Factor)
        int vSampling;     // 垂直採樣因子 (Vertical Sampling Factor)
        int quantTableID;  // 對應哪張量化表 (0~3)

        int dcTableID;  // DC 表 ID (通常 Y=0, CbCr=1)
        int acTableID;  // AC 表 ID (通常 Y=0, CbCr=1)

        int prevDC = 0;
    };

    std::vector<Component> m_components;
    HuffmanTable m_huffmanTables[2][2];
    void buildHuffmanCodes(HuffmanTable& table);
    uint8_t decodeHuffman(HuffmanTable& table, BitReader& br);
    int extend(int val, int category);
    void processBlock(Component& comp, BitReader& br, int* block);
    void processScan(BitReader& br);
    vector<uint8_t> m_rgbBuffer;
    uint8_t clamp(int val) {
        if (val < 0)
            return 0;
        if (val > 255)
            return 255;
        return (uint8_t)val;
    }
    void performIDCT(int* inputCoeffs, float* outputBlock);

   public:
    JpegDecoder();
    bool load(const std::string& filename);
    void decode();

    // 各階段解析函式
    void parseDQT(size_t& offset, uint16_t length);
    void parseSOF0(size_t& offset, uint16_t length);
    void parseDHT(size_t& offset, uint16_t length);
    void parseSOS(size_t& offset, uint16_t length);
    void savePPM(const std::string& filename);
};