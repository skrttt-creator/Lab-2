CXX      := g++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Iinclude

SRCS     := src/main.cpp src/MenuUI.cpp src/Tests.cpp src/Benchmarks.cpp
OBJS     := $(SRCS:.cpp=.o)

ifeq ($(OS),Windows_NT)
    TARGET := lab2.exe
    RUN_CMD := .\$(TARGET)
    RM_CMD := del /Q /F
else
    TARGET := lab2
    RUN_CMD := ./$(TARGET)
    RM_CMD := rm -f
endif

.PHONY: all run test bench plot clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

run: $(TARGET)
	$(RUN_CMD)

test: $(TARGET)
	$(RUN_CMD) --test

bench: $(TARGET)
	$(RUN_CMD) --bench

plot:
	python scripts/plot_benchmarks.py

clean:
ifeq ($(OS),Windows_NT)
	-if exist $(TARGET) del /Q /F $(TARGET)
	-if exist src\*.o del /Q /F src\*.o
else
	rm -f $(TARGET) src/*.o
endif
