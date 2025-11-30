# --- Variables ---
CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -g -O2

# 1. 定義建置目錄名稱
BUILD_DIR = build

# 2. 定義執行檔的完整路徑 (例如: build/jpeg_decoder)
TARGET   = $(BUILD_DIR)/jpeg_decoder

SRCS     = main.cpp JpegDecoder.cpp

# 3. 將 OBJS 的路徑改到 build 目錄下
# 語法解釋：把 SRCS 裡的 .cpp 換成 .o，並在前面加上 build/
# 結果會變成: build/main.o build/JpegDecoder.o
OBJS     = $(SRCS:%.cpp=$(BUILD_DIR)/%.o)

# --- Rules ---
.PHONY: all clean run

all: $(TARGET)

# 連結 (Linking)
# $@ 代表目標 (build/jpeg_decoder)
# $^ 代表所有依賴 (build/main.o build/JpegDecoder.o)
$(TARGET): $(OBJS)
	@echo "Linking..."
	$(CXX) $(CXXFLAGS) -o $@ $^
	@echo "Build successful! Output: $(TARGET)"

# 編譯 (Compiling)
# 規則：當需要 build/xxx.o 時，去尋找對應的 xxx.cpp
$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(BUILD_DIR)  # 4. 編譯前確保 build 資料夾存在 (-p 避免重複建立報錯)
	@echo "Compiling $<..."
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Header 依賴設定 (路徑也要加上 BUILD_DIR)
$(BUILD_DIR)/JpegDecoder.o: JpegDecoder.hpp
$(BUILD_DIR)/main.o: JpegDecoder.hpp

# 清理
# 現在只需要刪除 build 資料夾即可，非常乾淨
clean:
	rm -rf $(BUILD_DIR)

# 執行
run: all
	./$(TARGET) $(ARGS)