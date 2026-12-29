#ifndef SSCU_GRAPHICS_H
#define SSCU_GRAPHICS_H

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/Sysmodule.h>

#ifdef GRAPHICS_USES_FONT
#include <proto-include.h>
#endif

struct Color {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

class Scene2D {
#ifdef GRAPHICS_USES_FONT
    FT_Library ftLib;
#endif
    int width;
    int height;
    int depth;
    int video;

    off_t directMemOff;
    size_t directMemAllocationSize;

    uintptr_t videoMemSP;
    void *videoMem;

    char **frameBuffers;
    OrbisKernelEqueue flipQueue;
    OrbisVideoOutBufferAttribute attr;

    int frameBufferSize;
    int frameBufferCount;
    int activeFrameBufferIdx;
    void *glyphCache;

    bool initFlipQueue();
    bool allocateFrameBuffers(int num);
    char *allocateDisplayMem(size_t size);
    bool allocateVideoMem(size_t size, int alignment);

public:
    Scene2D(int w, int h, int pixelDepth);
    ~Scene2D();

    bool Init(size_t memSize, int numFrameBuffers);

    void SetActiveFrameBuffer(int index);
    void SubmitFlip(int frameID);
    void FrameWait(int frameID);
    void FrameBufferSwap();
    void FrameBufferFill(Color color);

    void DrawPixel(int x, int y, Color color);
    void DrawRectangle(int x, int y, int w, int h, Color color);
    void DrawLine(int x0, int y0, int x1, int y1, Color color, int thickness = 1);
    void DrawCircle(int cx, int cy, int radius, Color color);
    void DrawCircleOutline(int cx, int cy, int radius, Color color, int thickness = 2);
    void DrawRoundedRect(int x, int y, int w, int h, int radius, Color color);
    void DrawRoundedRectOutline(int x, int y, int w, int h, int radius,
                                Color color, int thickness = 1);
    void DrawTriangleOutline(int cx, int cy, int radius, Color color,
                             int thickness = 2);

#ifdef GRAPHICS_USES_FONT
    bool InitFont(FT_Face *face, const char *fontPath, int fontSize);
    void DrawText(const char *txt, FT_Face face, int startX, int startY, Color fgColor);
    int MeasureText(const char *txt, FT_Face face);
    int LineHeight(FT_Face face);
#endif
};

#endif
