#!/bin/sh

set -e

IMGUI_DIR=../imgui-1.93.1

FLAGS="\
    -std=c++20 \
    -g \
    -Werror \
    -Wall \
    -Wextra \
    -Wpedantic \
    -Wformat \
    -Wshadow \
    -Wnull-dereference \
    -Wundef \
    -Wwrite-strings \
    -Wpointer-arith \
    -Wswitch-enum \
    -Wimplicit-fallthrough \
    -Wdouble-promotion \
    -Wfloat-equal \
    -Wconversion \
    -Wformat-signedness \
    -fdiagnostics-absolute-paths \
"

INCS="\
    -I $IMGUI_DIR \
    -I $IMGUI_DIR/backends \
    -I /opt/homebrew/include \
"

mkdir -p build
cd build

set -x

/usr/bin/time c++ -c $IMGUI_DIR/imgui.cpp $IMGUI_DIR/imgui_widgets.cpp $IMGUI_DIR/imgui_draw.cpp $IMGUI_DIR/imgui_tables.cpp $IMGUI_DIR/imgui_demo.cpp $IMGUI_DIR/backends/imgui_impl_glfw.cpp $IMGUI_DIR/backends/imgui_impl_opengl3.cpp $FLAGS $INCS
/usr/bin/time c++ -c ../guiug.cpp $FLAGS $INCS
/usr/bin/time c++ -o guiug *.o $FLAGS $INCS -L /opt/homebrew/lib -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo -lglfw
