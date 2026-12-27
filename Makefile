CC      := gcc
CFLAGS  := -std=c11 -O2 -Wall -Wextra -Wshadow -Wno-unused-parameter -Isrc
STBI_FLAGS := -std=c11 -O2 -w -Isrc
LDFLAGS := -lm

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
    GL_LIBS := -lglfw -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo -lm
else
    GL_LIBS := -lglfw -lGL -ldl -lm
endif

BUILD_DIR := build
STBI_OBJ  := $(BUILD_DIR)/stb_image_impl.o

CORE_SRCS := \
	src/math3d.c \
	src/base64.c \
	src/json.c \
	src/gltf.c \
	src/camera.c

GL_SRCS := \
	src/gl_loader.c \
	src/hud_gl.c \
	src/renderer_gl.c \
	src/main.c

PREVIEW_SRCS := \
	src/software_renderer.c \
	src/preview_server.c

SAMPLE_SRCS := \
	src/gen_samples.c

TEST_SRCS := \
	src/test_gltf.c

.PHONY: all native preview samples test check clean run

all: native

native: $(BUILD_DIR)/gltf_viewer

preview: $(BUILD_DIR)/preview_server samples

samples: $(BUILD_DIR)/gen_samples
	@mkdir -p assets
	./$(BUILD_DIR)/gen_samples assets

$(STBI_OBJ): src/stb_image_impl.c src/stb_image.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(STBI_FLAGS) -c src/stb_image_impl.c -o $@

$(BUILD_DIR)/gltf_viewer: $(CORE_SRCS) $(GL_SRCS) $(STBI_OBJ)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -D_POSIX_C_SOURCE=200809L $^ -o $@ $(GL_LIBS)

$(BUILD_DIR)/preview_server: $(CORE_SRCS) $(PREVIEW_SRCS) $(STBI_OBJ)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -D_POSIX_C_SOURCE=200809L $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/gen_samples: src/math3d.c src/base64.c $(SAMPLE_SRCS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -D_POSIX_C_SOURCE=200809L $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/test_gltf: $(CORE_SRCS) src/software_renderer.c $(TEST_SRCS) $(STBI_OBJ)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -D_POSIX_C_SOURCE=200809L $^ -o $@ $(LDFLAGS)

test: samples $(BUILD_DIR)/test_gltf
	./$(BUILD_DIR)/test_gltf

check: $(CORE_SRCS) src/gl_loader.c src/hud_gl.c src/renderer_gl.c src/software_renderer.c src/preview_server.c src/gen_samples.c src/test_gltf.c
	$(CC) $(CFLAGS) -D_POSIX_C_SOURCE=200809L -fsyntax-only $^

run: native samples
	./$(BUILD_DIR)/gltf_viewer assets/textured_crate.glb

clean:
	rm -rf $(BUILD_DIR)
