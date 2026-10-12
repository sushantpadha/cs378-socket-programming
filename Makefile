CXX      := g++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -g
BIN      := bin

VN_SRC   := $(wildcard vn/*.cpp)
VN_HDR   := $(wildcard vn/*.hpp)

all: vn

vn: $(BIN)/vn

$(BIN)/vn: $(VN_SRC) $(VN_HDR) | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $(VN_SRC)

$(BIN):
	mkdir -p $@

clean:
	rm -rf $(BIN)

.PHONY: all vn clean