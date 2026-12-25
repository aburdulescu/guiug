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

struct RGBA {
    u8 r{0}, g{0}, b{0}, a{255u};

    static
    auto pack(RGBA self) -> u32 {
        return self.a << 24 | self.b << 16 | self.g << 8 | self.r;
    }

    static
    auto unpack(u32 v) -> RGBA {
        RGBA self{};
        self.r = (u8)(v);
        self.g = (u8)(v>>8);
        self.b = (u8)(v>>16);
        self.a = (u8)(v>>24);
        return self;
    }
};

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
    int brightness = 0;
    bool negate = false;
    bool greyscale = false;
    bool enable_r = true;
    bool enable_g = true;
    bool enable_b = true;

    bool show_demo = true;

    ImVec4 color_pick = { 0.0f, 0.0f, 0.0f, 1.0f };

    int radius = 5;

    enum { BRUSH_SQUARE, BRUSH_CIRCLE };
    int brush_shape = BRUSH_SQUARE;

    bool fast_fill = true;

    ImVec2 last_mouse = {};

    bool dirty = true;


    int w = 1000;
    int h = 700;
    int stride = w * 4;

    int buf_len = stride * h;

    u32* buf_src = nullptr;
    u32* buf_dst = nullptr;

    GLuint tex = 0;
    StackInt fill_stack{};

    if (img_file) {
        int img_w = 0;
        int img_h = 0;
        int img_n = 0;
        buf_src = (u32*)stbi_load(img_file, &img_w, &img_h, &img_n, 4);
        assert(buf_src);

        printf("img_w %d img_h %d img_n %d\n", img_w, img_h, img_n);

        w = img_w;
        h = img_h;
        stride = w * 4;
        buf_len = stride * h;

        buf_dst = (u32*)malloc(buf_len);
    } else {
        buf_src = (u32*)malloc(buf_len);
        memset(buf_src, 255, buf_len);

        buf_dst = (u32*)malloc(buf_len);
    }

    memcpy(buf_dst, buf_src, buf_len);

    tex = texture_create(w, h);
    fill_stack = stack_int_init(w * h);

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

        {
            ImGui::Begin("draw");

            ImGui::Text("%.3f ms/frame %.2f FPS", (double)(1000.0f / io.Framerate), (double)io.Framerate);

            ImGui::Checkbox("R", &enable_r);
            ImGui::SameLine();
            ImGui::Checkbox("G", &enable_g);
            ImGui::SameLine();
            ImGui::Checkbox("B", &enable_b);
            ImGui::SameLine();
            ImGui::Checkbox("Negate", &negate);
            ImGui::SameLine();
            ImGui::Checkbox("Greyscale", &greyscale);
            ImGui::InputInt("Brightness", &brightness);

            ImGui::ColorEdit3("Color", (float*)&color_pick);
            ImGui::SliderInt("Size", &radius, 0, 100, "%d", ImGuiSliderFlags_AlwaysClamp);

            ImGui::RadioButton("Square", &brush_shape, BRUSH_SQUARE);
            ImGui::SameLine();
            ImGui::RadioButton("Circle", &brush_shape, BRUSH_CIRCLE);
            ImGui::SameLine();
            ImGui::Checkbox("Fast fill", &fast_fill);
            ImGui::SameLine();

            if (ImGui::Button("Clear")) {
                memcpy(buf_dst, buf_src, buf_len);
                dirty = true;
            }

            const ImVec2 origin = ImGui::GetCursorScreenPos();

            {

                if (negate) {
                    for (int y = 0; y < h; y++) {
                        for (int x = 0; x < w; x++) {
                            u32* px = buf_dst + y * w + x;
                            RGBA rgba = RGBA::unpack(*px);
                            rgba.r = clamp8(255 - rgba.r);
                            rgba.g = clamp8(255 - rgba.g);
                            rgba.b = clamp8(255 - rgba.b);
                            *px = RGBA::pack(rgba);
                        }
                    }

                    dirty = true;
                }

                if (greyscale) {
                    for (int y = 0; y < h; y++) {
                        for (int x = 0; x < w; x++) {
                            u32* px = buf_dst + y * w + x;
                            RGBA rgba = RGBA::unpack(*px);
                            const u8 v = clamp8(0.2126*rgba.r + 0.7152*rgba.g + 0.0722*rgba.b);
                            rgba.r = v;
                            rgba.g = v;
                            rgba.b = v;
                            *px = RGBA::pack(rgba);
                        }
                    }

                    dirty = true;
                }

                // brightness
                {
                    for (int y = 0; y < h; y++) {
                        for (int x = 0; x < w; x++) {
                            u32* px = buf_dst + y * w + x;
                            RGBA rgba = RGBA::unpack(*px);
                            rgba.r = clamp8(rgba.r + brightness);
                            rgba.g = clamp8(rgba.g + brightness);
                            rgba.b = clamp8(rgba.b + brightness);
                            *px = RGBA::pack(rgba);
                        }
                    }

                    dirty = true;
                }

                if (not enable_r or not enable_g or not enable_b)
                {
                    for (int y = 0; y < h; y++) {
                        for (int x = 0; x < w; x++) {
                            u32* px = buf_dst + y * w + x;
                            RGBA rgba = RGBA::unpack(*px);
                            if (not enable_r) rgba.r = 0;
                            if (not enable_g) rgba.g = 0;
                            if (not enable_b) rgba.b = 0;
                            *px = RGBA::pack(rgba);
                        }
                    }

                    dirty = true;
                }
            }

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
                            draw_square(buf_dst, w, h, cx, cy, radius, color);
                        } break;

                        case BRUSH_CIRCLE: {
                            draw_circle(buf_dst, w, h, cx, cy, radius, color);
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
                        const u32 color_old = buf_dst[my * w + mx];

                        if (fast_fill) {
                            flood_fill_scanline(&fill_stack, buf_dst, w, h, mx, my, color, color_old);
                        } else {
                            flood_fill_4(&fill_stack, buf_dst, w, h, mx, my, color, color_old);
                        }

                        dirty = true;
                    }
                }

                last_mouse = mouse;
            }

            if (dirty) {
                texture_update(tex, (const u8*)buf_dst, w, h);
                dirty = false;
            }

            ImGui::GetWindowDrawList()->AddImage((ImTextureID)(intptr_t)tex, origin, ImVec2(origin.x + w, origin.y + h));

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
