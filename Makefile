CXX            := g++
CXXFLAGS       := -std=c++20 -O2 -Wall -Wextra -MMD -MP -Iinclude -Ithird_party/imgui
IMGUI_CXXFLAGS := -std=c++20 -O2 -Ithird_party/imgui
LDFLAGS        := -ld3d11 -ldxgi -ld3dcompiler -lgdi32 -ldwmapi

TARGET := lab2.exe

APP_SRCS := \
	src/main.cpp \
	src/MenuUI.cpp \
	src/GuiApp.cpp \
	src/Tests.cpp \
	src/Benchmarks.cpp

IMGUI_SRCS := \
	third_party/imgui/imgui.cpp \
	third_party/imgui/imgui_draw.cpp \
	third_party/imgui/imgui_tables.cpp \
	third_party/imgui/imgui_widgets.cpp \
	third_party/imgui/imgui_impl_win32.cpp \
	third_party/imgui/imgui_impl_dx11.cpp

APP_OBJS   := $(APP_SRCS:.cpp=.o)
IMGUI_OBJS := $(IMGUI_SRCS:.cpp=.o)
OBJS       := $(APP_OBJS) $(IMGUI_OBJS)
DEPS       := $(APP_OBJS:.o=.d)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $(TARGET) $(LDFLAGS)

src/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

third_party/imgui/%.o: third_party/imgui/%.cpp
	$(CXX) $(IMGUI_CXXFLAGS) -c $< -o $@

-include $(DEPS)

run: $(TARGET)
	"./$(TARGET)"

cli: $(TARGET)
	"./$(TARGET)" --cli

test: $(TARGET)
	"./$(TARGET)" --test

bench: $(TARGET)
	"./$(TARGET)" --bench

plot:
	py scripts/plot_benchmarks.py

clean:
	powershell -NoProfile -Command "Remove-Item -Force -ErrorAction SilentlyContinue src/*.o, src/*.d, third_party/imgui/*.o, $(TARGET)"

.PHONY: all run cli test bench plot clean
