#define GL_SILENCE_DEPRECATION

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <inttypes.h>
#include <math.h>

#include <type_traits>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <GLFW/glfw3.h>

#include "stb_image.h"

using u8  = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i8  = int8_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;

static
auto glfw_error_callback(int error, const char* description) -> void
{
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

static
auto texture_create(int width, int height) -> GLuint
{
    GLuint tex = 0;
    glGenTextures(1, &tex); // ask the GPU for a texture id
    glBindTexture(GL_TEXTURE_2D, tex); // "the next calls are about this texture"

    // How to sample when scaled. Without MIN_FILTER the image shows up BLACK.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Allocate width x height RGBA pixels on the GPU (no data yet)
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    return tex;
}

static
auto texture_update(GLuint tex, const uint8_t* rgba, int width, int height) -> void
{
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // rows are tightly packed
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

static
auto clamp8(int v) -> u8
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (u8)v;
}

// Packs a colour so its bytes in memory are R, G, B, A (what GL_RGBA expects)
auto rgba_pack(u8 r, u8 g, u8 b, u8 a = 255u) -> u32
{
    const u8 bytes[4] = {r, g, b, a};
    u32 color;
    memcpy(&color, bytes, 4);
    return color;
}

// example for radius=2, 'x' marks the center (cx, cy):
//
// #####
// #####
// ##x##
// #####
// #####
//
auto draw_square(u32* buf, int w, int h, int cx, int cy, int radius, u32 color) -> void
{
    const int x0 = cx - radius < 0 ? 0 : cx - radius;
    const int x1 = cx + radius >= w ? w - 1 : cx + radius;
    const int y0 = cy - radius < 0 ? 0 : cy - radius;
    const int y1 = cy + radius >= h ? h - 1 : cy + radius;

    for (int y = y0; y <= y1; y++) {
        u32* row = buf + y * w;
        for (int x = x0; x <= x1; x++) {
            row[x] = color;
        }
    }
};

// example for radius=2, 'x' marks the center (cx, cy):
//
// __#__
// _###_
// ##x##
// _###_
// __#__
//
auto draw_circle(u32* buf, int w, int h, int cx, int cy, int radius, u32 color) -> void
{
    const int x0 = cx - radius < 0 ? 0 : cx - radius;
    const int x1 = cx + radius >= w ? w - 1 : cx + radius;
    const int y0 = cy - radius < 0 ? 0 : cy - radius;
    const int y1 = cy + radius >= h ? h - 1 : cy + radius;

    for (int y = y0; y <= y1; y++) {
        u32* row = buf + y * w;
        for (int x = x0; x <= x1; x++) {
            const int dx = x - cx;
            const int dy = y - cy;
            if (dx*dx + dy*dy <= radius*radius) {
                row[x] = color;
            }
        }
    }
};

struct StackInt {
    size_t cap{};
    size_t len{};
    int* ptr{};
};

static
auto stack_int_init(size_t capacity) -> StackInt
{
    return {
        .cap = capacity,
        .len = 0,
        .ptr = (int*)malloc(sizeof(int) * capacity),
    };
}

static
auto stack_int_push(StackInt* self, int v) -> void {
    assert(self->cap > 0);
    if (self->len >= self->cap) {
        self->cap *= 2;
        self->ptr = (int*)realloc(self->ptr, sizeof(int) * self->cap);
    }
    self->ptr[self->len] = v;
    self->len += 1;
}

static
auto stack_int_pop(StackInt* self, int* v) -> bool {
    if (self->len == 0) return false;
    *v = self->ptr[self->len-1];
    self->len -= 1;
    return true;
}

static
auto flood_fill_4(StackInt* stack, u32* buf, int w, int h, int x, int y, u32 color_new, u32 color_old) -> void
{
    if (color_new == color_old) return; // avoid infinite loop

    static const int dx[4] = {0, 1, 0, -1};
    static const int dy[4] = {-1, 0, 1, 0};

    buf[y * w + x] = color_new; // the first pixel
    stack_int_push(stack, x);
    stack_int_push(stack, y);

    while (stack_int_pop(stack, &y) and stack_int_pop(stack, &x)) {
        for (int i = 0; i < 4; i++) {
            const int nx = x + dx[i];
            const int ny = y + dy[i];
            if (nx < 0 or nx >= w or ny < 0 or ny >= h) continue;
            if (buf[ny * w + nx] != color_old) continue;

            buf[ny * w + nx] = color_new;
            stack_int_push(stack, nx);
            stack_int_push(stack, ny);
        }
    }
}

static
auto flood_fill_scanline(StackInt* stack, u32* buf, int w, int h, int x, int y, u32 color_new, u32 color_old) -> void
{
    if (color_new == color_old) return;

    stack_int_push(stack, x);
    stack_int_push(stack, y);

    while (stack_int_pop(stack, &y) and stack_int_pop(stack, &x)) {
        u32* row = buf + y * w;
        if (row[x] != color_old) continue; // already filled by another run

        while (x > 0 and row[x - 1] == color_old) x--; // go to the start of the run

        bool in_above = false;
        bool in_below = false;

        for (; x < w and row[x] == color_old; x++) {
            row[x] = color_new;

            const bool above = y > 0 and row[x - w] == color_old;
            if (above and not in_above) { // a new stretch begins here
                stack_int_push(stack, x);
                stack_int_push(stack, y - 1);
            }
            in_above = above;

            const bool below = y < h - 1 and row[x + w] == color_old;
            if (below and not in_below) {
                stack_int_push(stack, x);
                stack_int_push(stack, y + 1);
            }
            in_below = below;
        }
    }
}

auto main(int argc, char** argv) -> int
{
    const char* img_file = nullptr;
    if (argc > 1) {
        img_file = argv[1];
    }

    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) return 1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE); // Required on Mac

    // Create window with graphics context
    float main_scale = ImGui_ImplGlfw_GetContentScaleForMonitor(glfwGetPrimaryMonitor()); // Valid on GLFW 3.3+ only
    GLFWwindow* window = glfwCreateWindow((int)(1200 * main_scale), (int)(1080 * main_scale), "guiug", nullptr, nullptr);
    if (window == nullptr) return 1;
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // Enable vsync

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls

    // Setup Dear ImGui style
    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    style.FontSizeBase = 13.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;

    // Setup scaling
    style.ScaleAllSizes(main_scale);
    style.FontScaleDpi = main_scale;

    // Select GL version + let the backend select a GLSL version
    const char* glsl_version = nullptr;

    // Setup Platform/Renderer backends
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    // Our state
    bool show_demo = true;

    ImVec4 color_pick = { 0.0f, 0.0f, 0.0f, 1.0f };

    int radius = 5;

    enum { BRUSH_SQUARE, BRUSH_CIRCLE };
    int brush_shape = BRUSH_SQUARE;

    bool fast_fill = true;

    ImVec2 last_mouse = {};

    bool dirty = true;

    constexpr int w = 1000;
    constexpr int h = 700;
    constexpr int stride = w * 4;
    constexpr int buf_len = stride * h;
    u32* buf = (u32*)malloc(buf_len);
    memset(buf, 255, buf_len);
    GLuint texture = texture_create(w, h);

    StackInt fill_stack = stack_int_init(w*h);

    int img_w = 0;
    int img_h = 0;
    int img_stride = 0;
    u8* img_src = nullptr;
    u8* img_dst = nullptr;
    GLuint img_tex = 0;
    if (img_file) {
        int img_n = 0;
        img_src = stbi_load(img_file, &img_w, &img_h, &img_n, 4);
        printf("img_src %p img_w %d img_h %d img_n %d\n", img_src, img_w, img_h, img_n);
        assert(img_src);
        img_stride = img_w * 4;
        img_dst = (u8*)malloc(img_stride * img_h);
        img_tex = texture_create(img_w, img_h);
    }
    int img_brightness = 0;
    bool img_negate = false;
    bool img_greyscale = false;
    bool img_enable_r = true;
    bool img_enable_g = true;
    bool img_enable_b = true;

    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();
        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0)
        {
            ImGui_ImplGlfw_Sleep(10);
            continue;
        }

        // Start the Dear ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::ShowDemoWindow(&show_demo);

        if (img_src)
        {
            {
                ImGui::Begin("control");
                ImGui::Text("%.3f ms/frame %.2f FPS", (double)(1000.0f / io.Framerate), (double)io.Framerate);
                ImGui::Checkbox("R", &img_enable_r);
                ImGui::Checkbox("G", &img_enable_g);
                ImGui::Checkbox("B", &img_enable_b);
                ImGui::Checkbox("Negate", &img_negate);
                ImGui::Checkbox("Greyscale", &img_greyscale);
                ImGui::InputInt("Brightness", &img_brightness);
                ImGui::End();
            }

            ImGui::Begin("image");

            memcpy(img_dst, img_src, img_stride * img_h);

            if (img_negate) {
                for (int y = 0; y < img_h; y++) {
                    u8* dst = img_dst + y * img_stride;
                    for (int x = 0; x < img_w; x++) {
                        dst[0] = clamp8(255 - dst[0]);
                        dst[1] = clamp8(255 - dst[1]);
                        dst[2] = clamp8(255 - dst[2]);
                        dst += 4;
                    }
                }
            }

            if (img_greyscale) {
                for (int y = 0; y < img_h; y++) {
                    u8* dst = img_dst + y * img_stride;
                    for (int x = 0; x < img_w; x++) {
                        u8 v = clamp8(0.2126*dst[0] + 0.7152*dst[1] + 0.0722*dst[2]);
                        dst[0] = v;
                        dst[1] = v;
                        dst[2] = v;
                        dst += 4;
                    }
                }
            }

            // brightness
            {
                for (int y = 0; y < img_h; y++) {
                    u8* dst = img_dst + y * img_stride;
                    for (int x = 0; x < img_w; x++) {
                        dst[0] = clamp8(dst[0] + img_brightness);
                        dst[1] = clamp8(dst[1] + img_brightness);
                        dst[2] = clamp8(dst[2] + img_brightness);
                        dst += 4;
                    }
                }
            }

            if (not img_enable_r or not img_enable_g or not img_enable_b)
            {
                for (int y = 0; y < img_h; y++) {
                    u8* dst = img_dst + y * img_stride;
                    for (int x = 0; x < img_w; x++) {
                        if (not img_enable_r) dst[0] = 0;
                        if (not img_enable_g) dst[1] = 0;
                        if (not img_enable_b) dst[2] = 0;
                        dst += 4;
                    }
                }
            }

            texture_update(img_tex, img_dst, img_w, img_h);

            ImGui::Image((ImTextureID)(intptr_t)img_tex, ImVec2(img_w, img_h));

            ImGui::End();
        } else {
            ImGui::Begin("draw");

            ImGui::ColorEdit3("Color", (float*)&color_pick);

            ImGui::SliderInt("Size", &radius, 0, 100, "%d", ImGuiSliderFlags_AlwaysClamp);

            ImGui::RadioButton("Square", &brush_shape, BRUSH_SQUARE);
            ImGui::SameLine();
            ImGui::RadioButton("Circle", &brush_shape, BRUSH_CIRCLE);
            ImGui::SameLine();
            ImGui::Checkbox("Fast fill", &fast_fill);

            if (ImGui::Button("Clear")) {
                memset(buf, 255, buf_len);
                dirty = true;
            }

            const ImVec2 origin = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("canvas", ImVec2(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);

            if (ImGui::IsItemActive()) {
                const u32 color = ImGui::ColorConvertFloat4ToU32(color_pick);

                const ImVec2 mouse = {io.MousePos.x - origin.x, io.MousePos.y - origin.y};
                if (ImGui::IsItemActivated()) last_mouse = mouse; // for first frame

                if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    const float dx = mouse.x - last_mouse.x;
                    const float dy = mouse.y - last_mouse.y;

                    const int steps = (int)fmaxf(fabsf(dx), fabsf(dy)) + 1;

                    for (int i = 0; i <= steps; i++) {
                        const float t = (float)i / (float)steps;

                        const int cx = (int)(last_mouse.x + dx*t);
                        const int cy = (int)(last_mouse.y + dy*t);

                        switch (brush_shape) {

                        case BRUSH_SQUARE: {
                            draw_square(buf, w, h, cx, cy, radius, color);
                        } break;

                        case BRUSH_CIRCLE: {
                            draw_circle(buf, w, h, cx, cy, radius, color);
                        } break;

                        default: assert(false);
                        }
                    }

                    dirty = true;
                }

                if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                    fill_stack.len = 0;

                    const int mx = (int)mouse.x;
                    const int my = (int)mouse.y;

                    if (mx >= 0 and mx < w and my >= 0 and my < h) {
                        const u32 color_old = buf[my * w + mx];

                        double t0 = glfwGetTime();
                        if (fast_fill) {
                            flood_fill_scanline(&fill_stack, buf, w, h, mx, my, color, color_old);
                        } else {
                            flood_fill_4(&fill_stack, buf, w, h, mx, my, color, color_old);
                        }
                        printf("perf fill %f s\n", glfwGetTime() - t0);

                        dirty = true;

                        // TODO: try fill_scanline
                    }
                }

                last_mouse = mouse;
            }

            if (dirty) {
                texture_update(texture, (const u8*)buf, w, h);
                dirty = false;
            }

            ImGui::GetWindowDrawList()->AddImage((ImTextureID)(intptr_t)texture, origin, ImVec2(origin.x + w, origin.y + h));

            ImGui::End();
        }

        // Rendering
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}
