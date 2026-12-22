// Dear ImGui: standalone example application for GLFW + OpenGL 3, using programmable pipeline
// (GLFW is a cross-platform general purpose library for handling windows, inputs, OpenGL/Vulkan/Metal graphics context creation, etc.)

// Learn about Dear ImGui:
// - FAQ                  https://dearimgui.com/faq
// - Getting Started      https://dearimgui.com/getting-started
// - Documentation        https://dearimgui.com/docs (same as your local docs/ folder).
// - Introduction, links and more at the top of imgui.cpp

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <inttypes.h>

#include <type_traits>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#define GL_SILENCE_DEPRECATION
#if defined(IMGUI_IMPL_OPENGL_ES2)
#include <GLES2/gl2.h>
#endif

#include <GLFW/glfw3.h> // Will drag system OpenGL headers

#define STB_IMAGE_IMPLEMENTATION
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
void glfw_error_callback(int error, const char* description)
{
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

// Growable array of plain data. T must be trivially copyable: realloc moves the bytes.
template <typename T>
struct Array {
    static_assert(std::is_trivially_copyable_v<T>, "Array holds plain data only");

    T* ptr{};
    size_t len{};
    size_t cap{};

    auto init(size_t capacity) -> void {
        ptr = (T*)realloc(ptr, capacity * sizeof(T));
        len = 0;
        cap = capacity;
    }

    auto deinit() -> void {
        free(ptr);
        ptr = nullptr;
        len = 0;
        cap = 0;
    }

    auto append(T v) -> void {
        if (len >= cap) {
            cap = (cap == 0) ? 1 : cap * 2;
            ptr = (T*)realloc(ptr, cap * sizeof(T));
        }
        ptr[len] = v;
        len += 1;
    }

    auto at(size_t i) -> T& {
        assert(i < len);
        return ptr[i];
    }

    auto front() -> T& { assert(len > 0); return at(0); }
    auto back() -> T& { assert(len > 0); return at(len-1); }

    auto begin() -> T* { return ptr; }
    auto end() -> T* { return ptr + len; }
};

static
GLuint texture_create(int width, int height)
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
void texture_update(GLuint tex, const uint8_t* rgba, int width, int height)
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

// Main code
int main(int argc, char** argv)
{
    const char* img_file = nullptr;
    if (argc > 1) {
        img_file = argv[1];
    }

    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) return 1;

    // Select GL version + let the backend select a GLSL version
    const char* glsl_version = nullptr;
#if defined(IMGUI_IMPL_OPENGL_ES2)
    // GL ES 2.0 + GLSL 100 (WebGL 1.0)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
#elif defined(IMGUI_IMPL_OPENGL_ES3)
    // GL ES 3.0 + GLSL 300 es (WebGL 2.0)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
#elif defined(__APPLE__)
    // GL 3.2 + generally GLSL 150
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);  // 3.2+ only
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);            // Required on Mac
#else
    // GL 3.0 + generally GLSL 130
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    //glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);  // 3.2+ only
    //glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);            // 3.0+ only
#endif

    // Create window with graphics context
    float main_scale = ImGui_ImplGlfw_GetContentScaleForMonitor(glfwGetPrimaryMonitor()); // Valid on GLFW 3.3+ only
    GLFWwindow* window = glfwCreateWindow((int)(1280 * main_scale), (int)(1080 * main_scale), "guiug", nullptr, nullptr);
    if (window == nullptr) return 1;
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // Enable vsync

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls

    // Setup Dear ImGui style
    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    //ImGui::StyleColorsLight();
    //style.FontSizeBase = 16.0f;           // Default to 13.0f when unspecified, which allows crisp legacy font for non-4K screens.
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;

    // Setup scaling
    style.ScaleAllSizes(main_scale);
    style.FontScaleDpi = main_scale;

    // Setup Platform/Renderer backends
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);


    // Our state
    constexpr int w = 1000;
    constexpr int h = 700;
    constexpr int stride = w * 4;
    bool show_demo = true;
    int input_r = 128;
    int input_g = 0;
    int input_b = 0;
    u8* buf = (u8*)malloc(stride * h);
    GLuint texture = texture_create(w, h);

    int img_w = 0;
    int img_h = 0;
    int img_n = 0;
    int img_stride = 0;
    u8* img_src = nullptr;
    u8* img_dst = nullptr;
    GLuint img_tex = 0;
    if (img_file) {
        img_src = stbi_load(img_file, &img_w, &img_h, &img_n, 0);

        printf("img_src=%p, img_w=%d, img_h=%d, img_n=%d\n", img_src, img_w, img_h, img_n);

        assert(img_src);
        assert(img_n >= 3); // must be RGB or RGBA

        img_stride = img_w * img_n;

        // convert to RGBA
        if (img_n == 3) {
            img_n = 4;
            img_stride = img_w * img_n;

            u8* old = img_src;

            img_src = (u8*)malloc(img_stride * img_h);

            u8* rgb = old;
            u8* row = img_src;
            for (int y = 0; y < img_h; y++) {
                u32* px = (u32*)row;
                for (int x = 0; x < img_w; x++) {
                    *px++ = (255u << 24) | ((u32)rgb[2] << 16) | ((u32)rgb[1] << 8) | (u32)rgb[0];
                    rgb += 3;
                }
                row += img_stride;
            }

            stbi_image_free(old);
        }

        img_dst = (u8*)malloc(img_stride * img_h);

        img_tex = texture_create(img_w, img_h);
    }
    bool img_negate = false;
    bool img_greyscale = false;
    int img_brightness = 0;
    bool img_enable_r = true;
    bool img_enable_g = true;
    bool img_enable_b = true;

    // Main loop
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
            ImGui::Begin("sample");

            ImGui::SliderInt("R", &input_r, 0, 255);
            ImGui::SliderInt("G", &input_g, 0, 255);
            ImGui::SliderInt("B", &input_b, 0, 255);

            u8* row = buf;
            for (int y = 0; y < h; y++) {
                u32* px = (u32*)row;
                for (int x = 0; x < w; x++) {
                    *px++ = (255u << 24) | ((u32)input_b << 16) | ((u32)input_g << 8) | (u32)input_r;
                }
                row += stride;
            }

            texture_update(texture, buf, w, h);

            ImGui::Image((ImTextureID)(intptr_t)texture, ImVec2(w, h));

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
