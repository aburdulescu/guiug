#!/bin/sh

set -e

IMGUI_DIR=../imgui-1.93.1

FLAGS="\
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
    -Wfloat-equal \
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

if [ ! -e libimgui.a ]
then
   /usr/bin/time c++ -c $IMGUI_DIR/imgui.cpp $IMGUI_DIR/imgui_widgets.cpp $IMGUI_DIR/imgui_draw.cpp $IMGUI_DIR/imgui_tables.cpp $IMGUI_DIR/imgui_demo.cpp $IMGUI_DIR/backends/imgui_impl_glfw.cpp $IMGUI_DIR/backends/imgui_impl_opengl3.cpp $FLAGS $INCS
   /usr/bin/time ar rcs libimgui.a imgui*.o
fi

if [ ! -e stb.o ]
then
   /usr/bin/time cc -c ../stb.c $FLAGS $INCS
fi

/usr/bin/time c++ -c ../guiug.cpp -std=c++20 $FLAGS $INCS
/usr/bin/time c++ -o guiug guiug.o stb.o libimgui.a -L /opt/homebrew/lib -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo -lglfw
