EGLANTINE_DIR ?= ../third_party/Eglantine
CXX      := g++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -Icompat -I$(EGLANTINE_DIR)/src
LDFLAGS  := -lvulkan -lX11 -lpthread

TARGET   := nx2_gpu_host
SRCS     := src/main.cpp
HDRS     := src/spirv_shaders.hpp src/maxwell_to_spirv.hpp \
            src/vulkan_renderer.hpp src/gpu_memory.hpp \
            src/shader_disk_cache.hpp \
            compat/common/common_types.h compat/fmt/format.h

all: $(TARGET)

$(TARGET): $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS) $(LDFLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
