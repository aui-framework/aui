// Replay host of a gntrace: draws the frame of trace.h into a framebuffer object standing for the window, and compares
// it with the frame of the application (debugee-reference.png) and with the snapshots of draws (draws/NNNN.png).
//
//   replay [trace folder]
//
// Writes replay.png (the frame), diff.png (differing pixels in red) and replay-draws/NNNN.png for draws that differ.
// The exit code is 0 when the frame matches.

#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include "functions.h"

namespace {

std::filesystem::path gDirectory = GNTRACE_DIR;
int gFirstDifferentDraw = -1;
int gCheckedDraws = 0;

/// a pixel differs when a channel differs by more than this
constexpr int TOLERANCE = 1;

const std::vector<char>& file(const std::string& path) {
    static std::map<std::string, std::vector<char>> files;
    if (auto it = files.find(path); it != files.end()) {
        return it->second;
    }
    std::ifstream stream(gDirectory / path, std::ios::binary);
    if (!stream) {
        std::fprintf(stderr, "can't open %s\n", path.c_str());
        std::exit(2);
    }
    std::vector<char> data((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return files.emplace(path, std::move(data)).first->second;
}

struct Image {
    int width = 0, height = 0;
    std::vector<unsigned char> pixels;   // RGBA, top row first
};

Image loadImage(const std::filesystem::path& path) {
    Image image;
    int channels = 0;
    auto data = stbi_load(path.string().c_str(), &image.width, &image.height, &channels, 4);
    if (data) {
        image.pixels.assign(data, data + std::size_t(image.width) * image.height * 4);
        stbi_image_free(data);
    }
    return image;
}

void savePng(const std::filesystem::path& path, const Image& image) {
    std::filesystem::create_directories(path.parent_path());
    stbi_write_png(path.string().c_str(), image.width, image.height, 4, image.pixels.data(), image.width * 4);
}

/// the color attachment of the bound draw framebuffer, top row first
Image readDrawTarget(int width, int height) {
    GLint draw = 0, read = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    GLint packAlignment = 4, packRowLength = 0, packBuffer = 0, readBuffer = 0;
    glGetIntegerv(GL_PACK_ALIGNMENT, &packAlignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &packRowLength);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(draw));
    glGetIntegerv(GL_READ_BUFFER, &readBuffer);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    Image image { width, height, std::vector<unsigned char>(std::size_t(width) * height * 4) };
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, image.pixels.data());

    glReadBuffer(GLenum(readBuffer));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read));
    glPixelStorei(GL_PACK_ALIGNMENT, packAlignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, packRowLength);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(packBuffer));

    const auto row = std::size_t(width) * 4;
    for (int y = 0; y < height / 2; ++y) {
        std::swap_ranges(image.pixels.begin() + y * row, image.pixels.begin() + (y + 1) * row,
                         image.pixels.begin() + (height - 1 - y) * row);
    }
    return image;
}

struct Difference {
    std::size_t pixels = 0;
    int max = 0;
    Image mask;
};

Difference compare(const Image& actual, const Image& expected) {
    Difference result;
    if (actual.width != expected.width || actual.height != expected.height) {
        result.pixels = std::size_t(-1);
        return result;
    }
    result.mask = { actual.width, actual.height, std::vector<unsigned char>(actual.pixels.size()) };
    for (std::size_t i = 0; i < actual.pixels.size(); i += 4) {
        int pixelMax = 0;
        for (std::size_t c = 0; c < 4; ++c) {
            pixelMax = std::max(pixelMax, std::abs(int(actual.pixels[i + c]) - int(expected.pixels[i + c])));
        }
        result.max = std::max(result.max, pixelMax);
        auto* m = &result.mask.pixels[i];
        if (pixelMax > TOLERANCE) {
            result.pixels++;
            m[0] = 255, m[1] = 0, m[2] = 0, m[3] = 255;
        } else {
            // the frame, dimmed
            m[0] = expected.pixels[i] / 4, m[1] = expected.pixels[i + 1] / 4, m[2] = expected.pixels[i + 2] / 4;
            m[3] = 255;
        }
    }
    return result;
}

}   // namespace

// helpers the trace calls ----------------------------------------------------------------------------------------------

GLuint gDefaultFb = 0;

const void* blob(const char* path) {
    return file(path).data();
}

const void* image(const char* path, int channels) {
    static std::map<std::string, std::vector<unsigned char>> images;
    auto& pixels = images[path];
    if (pixels.empty()) {
        int width = 0, height = 0, actualChannels = 0;
        auto data = stbi_load((gDirectory / path).string().c_str(), &width, &height, &actualChannels, channels);
        if (!data) {
            std::fprintf(stderr, "can't load %s\n", path);
            std::exit(2);
        }
        pixels.assign(data, data + std::size_t(width) * height * channels);
        stbi_image_free(data);
    }
    return pixels.data();
}

void shaderSource(GLuint shader, const char* path) {
    const auto& source = file(path);
    const GLchar* text = source.data();
    const GLint length = GLint(source.size());
    glShaderSource(shader, 1, &text, &length);
}

GLint uniform(GLuint program, const char* name) {
    return glGetUniformLocation(program, name);
}

const void* offset(std::uintptr_t value) {
    return reinterpret_cast<const void*>(value);
}

void checkpoint(int draw, int width, int height) {
    char name[32];
    std::snprintf(name, sizeof(name), "%04d.png", draw);
    const auto reference = gDirectory / "draws" / name;
    if (gFirstDifferentDraw >= 0 || width <= 0 || height <= 0 || !std::filesystem::exists(reference)) {
        return;
    }
    gCheckedDraws++;
    auto actual = readDrawTarget(width, height);
    auto difference = compare(actual, loadImage(reference));
    if (difference.pixels == 0) {
        return;
    }
    gFirstDifferentDraw = draw;
    savePng(gDirectory / "replay-draws" / name, actual);
    std::printf("draw #%d differs: %zu pixels, max difference %d (replay-draws/%s vs draws/%s)\n", draw,
                difference.pixels, difference.max, name, name);
}

#include "trace.h"

GLuint gVertexArray0 = 0;
decltype(glBindVertexArray) gBindVertexArray = nullptr;

void APIENTRY bindVertexArray(GLuint array) {
    gBindVertexArray(array == 0 ? gVertexArray0 : array);
}

int main(int argc, char** argv) {
    if (argc > 1) {
        gDirectory = argv[1];
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 2;
    }
    // the version of the application: the trace may call its functions. Core profile (macOS has no other one from
    // 3.2 on), at least 3.2 / ES 3.0, as the replay host needs
    const bool olderThan32 = GNTRACE_GL_MAJOR < 3 || (GNTRACE_GL_MAJOR == 3 && GNTRACE_GL_MINOR < 2);
    if (GNTRACE_GLES) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, GNTRACE_GL_MAJOR >= 3 ? GNTRACE_GL_MAJOR : 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, GNTRACE_GL_MAJOR >= 3 ? GNTRACE_GL_MINOR : 0);
    } else {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, olderThan32 ? 3 : GNTRACE_GL_MAJOR);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, olderThan32 ? 2 : GNTRACE_GL_MINOR);
    }
    auto window = SDL_CreateWindow("gntrace", GNTRACE_WIDTH, GNTRACE_HEIGHT, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return 2;
    }
    auto context = SDL_GL_CreateContext(window);
    if (!context) {
        std::fprintf(stderr, "SDL_GL_CreateContext: %s\n", SDL_GetError());
        return 2;
    }
    loadFunctions([](const char* name) { return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name)); });
    std::printf("replaying on %s (%s)\n", reinterpret_cast<const char*>(glGetString(GL_RENDERER)),
                reinterpret_cast<const char*>(glGetString(GL_VERSION)));

    if (GNTRACE_COMPATIBILITY) {
        // the application draws with vertex array 0 of its compatibility context; the core context here can't
        gBindVertexArray = glBindVertexArray;
        glGenVertexArrays(1, &gVertexArray0);
        glBindVertexArray = bindVertexArray;
        glBindVertexArray(0);
    }

    // the window of the application
    GLuint color = 0, depthStencil = 0;
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GNTRACE_WIDTH, GNTRACE_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenRenderbuffers(1, &depthStencil);
    glBindRenderbuffer(GL_RENDERBUFFER, depthStencil);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, GNTRACE_WIDTH, GNTRACE_HEIGHT);
    glGenFramebuffers(1, &gDefaultFb);
    glBindFramebuffer(GL_FRAMEBUFFER, gDefaultFb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthStencil);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "the framebuffer standing for the window is incomplete\n");
        return 2;
    }
    glViewport(0, 0, GNTRACE_WIDTH, GNTRACE_HEIGHT);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);

    traceSetup();
    traceFrame();
    glFinish();
    if (auto error = glGetError(); error != GL_NO_ERROR) {
        std::printf("GL error 0x%X during the replay\n", error);
    }

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, gDefaultFb);
    auto frame = readDrawTarget(GNTRACE_WIDTH, GNTRACE_HEIGHT);
    savePng(gDirectory / "replay.png", frame);
    auto difference = compare(frame, loadImage(gDirectory / "debugee-reference.png"));
    if (gCheckedDraws > 0 && gFirstDifferentDraw < 0) {
        std::printf("all %d snapshotted draws match\n", gCheckedDraws);
    }
    if (difference.pixels == std::size_t(-1)) {
        std::printf("the frame differs from debugee-reference.png in size\n");
        return 1;
    }
    if (difference.pixels > 0) {
        savePng(gDirectory / "diff.png", difference.mask);
        std::printf("the frame differs from debugee-reference.png: %zu pixels, max difference %d (diff.png)\n",
                    difference.pixels, difference.max);
        return 1;
    }
    std::printf("the frame matches debugee-reference.png\n");
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
