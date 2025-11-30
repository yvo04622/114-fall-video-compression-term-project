#include <iostream>

#include "JpegDecoder.hpp"

using namespace std;

int main(int argc, char** argv) {
    // 請確保你有一個 test.jpg 在同目錄，或是提供絕對路徑
    if (argc < 2) {
        cout << "No arguments provided.\n";
        return EXIT_FAILURE;
    }
    string filename = argv[1];

    JpegDecoder decoder;
    if (decoder.load(filename)) {
        decoder.decode();
    } else {
        cout << "請準備一張名為 test.jpg 的圖片進行測試。\n";
    }
    decoder.savePPM("output.ppm");

    return 0;
}