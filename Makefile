.PHONY: all clean run
# Try to use pkg-config to find Vulkan
VULKAN_CFLAGS := $(shell pkg-config --cflags vulkan)
VULKAN_LDFLAGS := $(shell pkg-config --libs vulkan)

# Fallback if pkg-config fails or Vulkan is not found
ifeq ($(VULKAN_CFLAGS),)
    # Common include paths
    VULKAN_INCLUDE_PATHS := /usr/include /usr/local/include $(HOME)/VulkanSDK/*/x86_64/include

    # Find vulkan.h
    VULKAN_INCLUDE := $(shell find $(VULKAN_INCLUDE_PATHS) -name "vulkan.h" -print -quit | xargs dirname | xargs dirname)
    ifeq ($(VULKAN_INCLUDE),)
        $(error "Vulkan SDK not found. Please install it or set VULKAN_SDK environment variable.")
    endif
    VULKAN_CFLAGS := -I$(VULKAN_INCLUDE)
endif

ifeq ($(VULKAN_LDFLAGS),)
    # Common library paths
    VULKAN_LIB_PATHS := /usr/lib /usr/local/lib $(HOME)/VulkanSDK/*/x86_64/lib

    # Find libvulkan.so
    VULKAN_LIB := $(shell find $(VULKAN_LIB_PATHS) -name "libvulkan.so" -print -quit | xargs dirname)
    ifeq ($(VULKAN_LIB),)
        $(error "Vulkan SDK not found. Please install it or set VULKAN_SDK environment variable.")
    endif
    VULKAN_LDFLAGS := -L$(VULKAN_LIB) -lvulkan
endif

# Find glslc
GLSLC := $(shell find $(VULKAN_INCLUDE)/../bin $(VULKAN_LIB)/../bin /usr/bin /usr/local/bin -name "glslc" -print -quit)
ifeq ($(GLSLC),)
    $(error "glslc not found. Please ensure Vulkan SDK is installed correctly.")
endif

CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra $(VULKAN_CFLAGS)
LDFLAGS = $(VULKAN_LDFLAGS)

TARGET = vulkan_matrix_multiply

all: $(TARGET) libprofiler.so

shader.comp.spv: shader.comp
	$(GLSLC) shader.comp -o shader.comp.spv

$(TARGET): vulkan.cpp shader.comp.spv
	$(CXX) $(CXXFLAGS) vulkan.cpp -o $(TARGET) $(LDFLAGS)

libprofiler.so: profiler.cpp
	$(CXX) $(CXXFLAGS) -fPIC -shared profiler.cpp -o libprofiler.so $(LDFLAGS) -ldl

run:
	LD_PRELOAD=$(PWD)/libprofiler.so ./$(TARGET)

clean:
	rm -f $(TARGET) shader.comp.spv libprofiler.so

