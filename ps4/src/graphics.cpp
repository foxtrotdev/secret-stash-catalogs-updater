#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>

#include "graphics.h"

#define PIXEL_MARK 0x80000000u

Scene2D::Scene2D(int w, int h, int pixelDepth)
{
    this->width = w;
    this->height = h;
    this->depth = pixelDepth;
    this->video = -1;
    this->videoMem = NULL;
    this->frameBuffers = NULL;
    this->activeFrameBufferIdx = 0;
    this->frameBufferCount = 0;
    this->frameBufferSize = this->width * this->height * this->depth;
    this->directMemOff = 0;
    this->directMemAllocationSize = 0;
    this->videoMemSP = 0;
    this->glyphCache = NULL;
}

Scene2D::~Scene2D()
{
}

bool Scene2D::Init(size_t memSize, int numFrameBuffers)
{
    int rc;

    this->video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, 0);
    if (this->video < 0) {
        printf("Failed to open video out: %s\n", strerror(errno));
        return false;
    }

#ifdef GRAPHICS_USES_FONT
    rc = sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL);
    if (rc < 0) {
        printf("Failed to load freetype: 0x%08X\n", (unsigned)rc);
        return false;
    }
    rc = FT_Init_FreeType(&this->ftLib);
    if (rc != 0) {
        printf("Failed to initialize freetype: %d\n", rc);
        return false;
    }
#endif

    if (!initFlipQueue()) {
        printf("Failed to initialize flip queue\n");
        return false;
    }
    if (!allocateVideoMem(memSize, 0x200000)) {
        printf("Failed to allocate video memory\n");
        return false;
    }
    if (!allocateFrameBuffers(numFrameBuffers)) {
        printf("Failed to allocate frame buffers\n");
        return false;
    }

    sceVideoOutSetFlipRate(this->video, 0);
    return true;
}

bool Scene2D::initFlipQueue()
{
    int rc = sceKernelCreateEqueue(&flipQueue, "sscu flip queue");
    if (rc < 0) return false;
    sceVideoOutAddFlipEvent(flipQueue, this->video, 0);
    return true;
}

bool Scene2D::allocateFrameBuffers(int num)
{
    if (num <= 0) return false;
    this->frameBufferCount = num;
    this->frameBuffers = new char *[num];
    for (int i = 0; i < num; i++)
        this->frameBuffers[i] = this->allocateDisplayMem(frameBufferSize);

    sceVideoOutSetBufferAttribute(&this->attr, 0x80000000, 1, 0,
                                  this->width, this->height, this->width);
    return (sceVideoOutRegisterBuffers(this->video, 0,
                                      (void **)this->frameBuffers, num,
                                      &this->attr) == 0);
}

char *Scene2D::allocateDisplayMem(size_t size)
{
    char *allocatedPtr = (char *)videoMemSP;
    videoMemSP += size;
    return allocatedPtr;
}

bool Scene2D::allocateVideoMem(size_t size, int alignment)
{
    int rc;
    this->directMemAllocationSize = (size + alignment - 1) / alignment * alignment;

    rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(),
                                       this->directMemAllocationSize,
                                       alignment, 3, &this->directMemOff);
    if (rc < 0) {
        this->directMemAllocationSize = 0;
        return false;
    }

    rc = sceKernelMapDirectMemory(&this->videoMem,
                                  this->directMemAllocationSize,
                                  0x33, 0, this->directMemOff, alignment);
    if (rc < 0) {
        sceKernelReleaseDirectMemory(this->directMemOff,
                                     this->directMemAllocationSize);
        this->directMemOff = 0;
        this->directMemAllocationSize = 0;
        return false;
    }

    this->videoMemSP = (uintptr_t)this->videoMem;
    return true;
}

void Scene2D::SetActiveFrameBuffer(int index)
{
    if (index >= 0 && index < frameBufferCount)
        this->activeFrameBufferIdx = index;
}

void Scene2D::SubmitFlip(int frameID)
{
    sceVideoOutSubmitFlip(this->video, this->activeFrameBufferIdx,
                          ORBIS_VIDEO_OUT_FLIP_VSYNC, frameID);
}

void Scene2D::FrameWait(int frameID)
{
    OrbisKernelEvent evt;
    int count;

    if (this->video < 0) return;

    for (int loops = 0; loops < 1000; ++loops) {
        OrbisVideoOutFlipStatus flipStatus;
        sceVideoOutGetFlipStatus(this->video, &flipStatus);
        if (flipStatus.flipArg == frameID) break;
        if (sceKernelWaitEqueue(this->flipQueue, &evt, 1, &count, 0) != 0)
            break;
    }
}

void Scene2D::FrameBufferSwap()
{
    if (frameBufferCount > 1)
        this->activeFrameBufferIdx = (this->activeFrameBufferIdx + 1) % 2;
}

void Scene2D::FrameBufferFill(Color color)
{
    DrawRectangle(0, 0, this->width, this->height, color);
}

void Scene2D::DrawPixel(int x, int y, Color color)
{
    if (x < 0 || y < 0 || x >= this->width || y >= this->height) return;
    if (!this->frameBuffers) return;
    uint32_t *fb = (uint32_t *)this->frameBuffers[this->activeFrameBufferIdx];
    fb[(y * this->width) + x] = PIXEL_MARK |
                                ((uint32_t)color.r << 16) |
                                ((uint32_t)color.g << 8) |
                                (uint32_t)color.b;
}

void Scene2D::DrawRectangle(int x, int y, int w, int h, Color color)
{
    if (!this->frameBuffers || w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w; if (x1 > this->width) x1 = this->width;
    int y1 = y + h; if (y1 > this->height) y1 = this->height;
    if (x0 >= x1 || y0 >= y1) return;

    uint32_t encoded = PIXEL_MARK |
                       ((uint32_t)color.r << 16) |
                       ((uint32_t)color.g << 8) |
                       (uint32_t)color.b;
    uint64_t pair = ((uint64_t)encoded << 32) | (uint64_t)encoded;
    uint32_t *fb = (uint32_t *)this->frameBuffers[this->activeFrameBufferIdx];
    int span = x1 - x0;
    for (int yy = y0; yy < y1; ++yy) {
        uint32_t *row = fb + (yy * this->width) + x0;
        int remaining = span;
        if (((uintptr_t)row & 7u) != 0 && remaining > 0) {
            *row++ = encoded;
            remaining--;
        }
        uint64_t *row64 = (uint64_t *)row;
        int pairs = remaining >> 1;
        for (int i = 0; i < pairs; ++i) row64[i] = pair;
        if (remaining & 1) row[remaining - 1] = encoded;
    }
}

void Scene2D::DrawLine(int x0, int y0, int x1, int y1, Color color,
                        int thickness)
{
    if (thickness < 1) thickness = 1;
    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int lo = -(thickness - 1) / 2;
    int hi = thickness / 2;
    for (int guard = 0; guard < 8192; ++guard) {
        for (int oy = lo; oy <= hi; ++oy)
            for (int ox = lo; ox <= hi; ++ox)
                DrawPixel(x0 + ox, y0 + oy, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void Scene2D::DrawCircle(int cx, int cy, int radius, Color color)
{
    if (radius < 0) return;
    int r2 = radius * radius;
    for (int dy = -radius; dy <= radius; ++dy) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r2) dx++;
        DrawRectangle(cx - dx, cy + dy, 2 * dx + 1, 1, color);
    }
}

void Scene2D::DrawCircleOutline(int cx, int cy, int radius, Color color,
                                int thickness)
{
    if (radius < 0) return;
    if (thickness < 1) thickness = 1;
    if (thickness > radius) thickness = radius;
    int outer = radius * radius;
    int ir = radius - thickness;
    int inner = ir * ir;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= outer && d2 >= inner)
                DrawPixel(cx + dx, cy + dy, color);
        }
    }
}

void Scene2D::DrawRoundedRect(int x, int y, int w, int h, int radius,
                              Color color)
{
    if (w <= 0 || h <= 0) return;
    if (radius <= 0) {
        DrawRectangle(x, y, w, h, color);
        return;
    }
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    DrawRectangle(x + radius, y, w - 2 * radius, h, color);
    if (h > 2 * radius) {
        DrawRectangle(x, y + radius, radius, h - 2 * radius, color);
        DrawRectangle(x + w - radius, y + radius, radius, h - 2 * radius, color);
    }
    DrawCircle(x + radius, y + radius, radius, color);
    DrawCircle(x + w - 1 - radius, y + radius, radius, color);
    DrawCircle(x + radius, y + h - 1 - radius, radius, color);
    DrawCircle(x + w - 1 - radius, y + h - 1 - radius, radius, color);
}

void Scene2D::DrawRoundedRectOutline(int x, int y, int w, int h, int radius,
                                     Color color, int thickness)
{
    if (w <= 0 || h <= 0) return;
    if (thickness < 1) thickness = 1;
    if (radius <= 0) {
        DrawRectangle(x, y, w, thickness, color);
        DrawRectangle(x, y + h - thickness, w, thickness, color);
        DrawRectangle(x, y, thickness, h, color);
        DrawRectangle(x + w - thickness, y, thickness, h, color);
        return;
    }
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    DrawRectangle(x + radius, y, w - 2 * radius, thickness, color);
    DrawRectangle(x + radius, y + h - thickness, w - 2 * radius, thickness, color);
    DrawRectangle(x, y + radius, thickness, h - 2 * radius, color);
    DrawRectangle(x + w - thickness, y + radius, thickness, h - 2 * radius, color);

    int outer = radius * radius;
    int ir = radius - thickness;
    if (ir < 0) ir = 0;
    int inner = ir * ir;
    const int corners[4][2] = {
        { x + radius, y + radius },
        { x + w - 1 - radius, y + radius },
        { x + radius, y + h - 1 - radius },
        { x + w - 1 - radius, y + h - 1 - radius },
    };
    const int qx[4] = { -1, 1, -1, 1 };
    const int qy[4] = { -1, -1, 1, 1 };
    for (int c = 0; c < 4; ++c) {
        int cx = corners[c][0], cy = corners[c][1];
        for (int dy = -radius; dy <= radius; ++dy) {
            if (dy * qy[c] < 0) continue;
            for (int dx = -radius; dx <= radius; ++dx) {
                if (dx * qx[c] < 0) continue;
                int d2 = dx * dx + dy * dy;
                if (d2 <= outer && d2 >= inner)
                    DrawPixel(cx + dx, cy + dy, color);
            }
        }
    }
}

void Scene2D::DrawTriangleOutline(int cx, int cy, int radius, Color color,
                                  int thickness)
{
    int topX = cx, topY = cy - radius;
    int leftX = cx - radius, leftY = cy + radius;
    int rightX = cx + radius, rightY = cy + radius;
    DrawLine(topX, topY, rightX, rightY, color, thickness);
    DrawLine(rightX, rightY, leftX, leftY, color, thickness);
    DrawLine(leftX, leftY, topX, topY, color, thickness);
}

#ifdef GRAPHICS_USES_FONT

#define GLYPH_MAX_FACES 12
#define GLYPH_MAX_PER_FACE 512

struct GlyphSlotEntry {
    uint32_t cp;
    int advance;
    int left;
    int top;
    int bw;
    int bh;
    unsigned char *pixels;
};

struct FaceGlyphCache {
    FT_Face face;
    int count;
    GlyphSlotEntry entries[GLYPH_MAX_PER_FACE];
};

struct GlyphCacheSet {
    int count;
    FaceGlyphCache faces[GLYPH_MAX_FACES];
};

static uint32_t utf8_next(const char **pp)
{
    const unsigned char *s = (const unsigned char *)(*pp);
    uint32_t cp;
    int extra;
    if (s[0] < 0x80) { cp = s[0]; extra = 0; }
    else if ((s[0] & 0xE0) == 0xC0) { cp = s[0] & 0x1F; extra = 1; }
    else if ((s[0] & 0xF0) == 0xE0) { cp = s[0] & 0x0F; extra = 2; }
    else if ((s[0] & 0xF8) == 0xF0) { cp = s[0] & 0x07; extra = 3; }
    else { *pp += 1; return '?'; }

    s++;
    for (int i = 0; i < extra; ++i) {
        if ((s[0] & 0xC0) != 0x80) {
            *pp = (const char *)s;
            return '?';
        }
        cp = (cp << 6) | (s[0] & 0x3F);
        s++;
    }
    *pp = (const char *)s;
    return cp;
}

static FaceGlyphCache *glyph_face_cache(Scene2D *scene, GlyphCacheSet *set, FT_Face face)
{
    for (int i = 0; i < set->count; ++i) {
        if (set->faces[i].face == face) return &set->faces[i];
    }
    if (set->count >= GLYPH_MAX_FACES) return NULL;
    FaceGlyphCache *fc = &set->faces[set->count++];
    memset(fc, 0, sizeof(*fc));
    fc->face = face;
    (void)scene;
    return fc;
}

/* Renders/caches a single glyph once per (face, codepoint). */
static const GlyphSlotEntry *glyph_get(FaceGlyphCache *fc, FT_Face face, uint32_t cp)
{
    if (!fc) return NULL;
    for (int i = 0; i < fc->count; ++i) {
        if (fc->entries[i].cp == cp) return &fc->entries[i];
    }
    if (fc->count >= GLYPH_MAX_PER_FACE) return NULL;

    GlyphSlotEntry *e = &fc->entries[fc->count];
    memset(e, 0, sizeof(*e));
    e->cp = cp;

    FT_UInt gi = FT_Get_Char_Index(face, cp);
    if (gi == 0 && cp != '?' && cp != ' ') gi = FT_Get_Char_Index(face, '?');
    if (gi != 0 && FT_Load_Glyph(face, gi, FT_LOAD_DEFAULT) == 0) {
        FT_GlyphSlot slot = face->glyph;
        e->advance = (int)(slot->advance.x >> 6);
        if (cp == ' ') {
            /* Space has no bitmap; advance is enough. */
        } else if (FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL) == 0) {
            const FT_Bitmap *bm = &slot->bitmap;
            e->left = slot->bitmap_left;
            e->top = slot->bitmap_top;
            e->bw = (int)bm->width;
            e->bh = (int)bm->rows;
            if (e->bw > 0 && e->bh > 0) {
                size_t bytes = (size_t)e->bw * (size_t)e->bh;
                e->pixels = (unsigned char *)malloc(bytes);
                if (e->pixels) {
                    for (int row = 0; row < e->bh; ++row) {
                        const unsigned char *src = bm->buffer + row * bm->pitch;
                        memcpy(e->pixels + (size_t)row * e->bw, src, (size_t)e->bw);
                    }
                }
            }
        }
    }
    fc->count++;
    return e;
}

bool Scene2D::InitFont(FT_Face *face, const char *fontPath, int fontSize)
{
    if (!face || !fontPath) return false;
    int rc = FT_New_Face(this->ftLib, fontPath, 0, face);
    if (rc < 0) return false;
    rc = FT_Set_Pixel_Sizes(*face, 0, fontSize);
    if (rc < 0) return false;
    if (!this->glyphCache) this->glyphCache = calloc(1, sizeof(GlyphCacheSet));
    return true;
}

int Scene2D::LineHeight(FT_Face face)
{
    if (!face) return 0;
    int h = (int)(face->size->metrics.height >> 6);
    if (h <= 0)
        h = (int)((face->size->metrics.ascender -
                   face->size->metrics.descender) >> 6);
    if (h <= 0) h = 24;
    return h;
}

int Scene2D::MeasureText(const char *txt, FT_Face face)
{
    if (!txt || !face) return 0;
    GlyphCacheSet *set = (GlyphCacheSet *)this->glyphCache;
    FaceGlyphCache *fc = set ? glyph_face_cache(this, set, face) : NULL;
    int x = 0, maxW = 0;
    const char *p = txt;
    while (*p) {
        uint32_t cp = utf8_next(&p);
        if (cp == '\n') {
            if (x > maxW) maxW = x;
            x = 0;
            continue;
        }
        if (cp == '\r') continue;
        const GlyphSlotEntry *e = glyph_get(fc, face, cp);
        if (e) x += e->advance;
    }
    if (x > maxW) maxW = x;
    return maxW;
}

void Scene2D::DrawText(const char *txt, FT_Face face, int startX, int startY,
                       Color fgColor)
{
    if (!txt || !face || !this->frameBuffers) return;
    GlyphCacheSet *set = (GlyphCacheSet *)this->glyphCache;
    FaceGlyphCache *fc = set ? glyph_face_cache(this, set, face) : NULL;
    int lineH = LineHeight(face);
    int x = startX;
    int y = startY;
    const char *p = txt;
    uint32_t *fb = (uint32_t *)this->frameBuffers[this->activeFrameBufferIdx];

    while (*p) {
        uint32_t cp = utf8_next(&p);
        if (cp == '\r') continue;
        if (cp == '\n') {
            x = startX;
            y += lineH;
            continue;
        }
        const GlyphSlotEntry *e = glyph_get(fc, face, cp);
        if (!e) continue;
        if (e->bw > 0 && e->bh > 0 && e->pixels) {
            int bx = x + e->left;
            int by = y - e->top;
            unsigned int fg_r = fgColor.r, fg_g = fgColor.g, fg_b = fgColor.b;
            for (int row = 0; row < e->bh; ++row) {
                int py = by + row;
                if (py < 0 || py >= this->height) continue;
                const unsigned char *src = e->pixels + (size_t)row * e->bw;
                uint32_t *dstRow = fb + (size_t)py * this->width;
                int colStart = 0;
                if (bx < 0) colStart = -bx;
                int colEnd = e->bw;
                if (bx + colEnd > this->width) colEnd = this->width - bx;
                if (bx + e->bw <= 0) continue;
                for (int col = colStart; col < colEnd; ++col) {
                    unsigned int a = src[col];
                    if (a == 0) continue;
                    uint32_t d = dstRow[bx + col];
                    unsigned int dr = (d >> 16) & 0xFF;
                    unsigned int dg = (d >> 8) & 0xFF;
                    unsigned int db = d & 0xFF;
                    unsigned int ia = 255 - a;
                    unsigned int r = (fg_r * a + dr * ia) / 255;
                    unsigned int g = (fg_g * a + dg * ia) / 255;
                    unsigned int b = (fg_b * a + db * ia) / 255;
                    dstRow[bx + col] = PIXEL_MARK | (r << 16) | (g << 8) | b;
                }
            }
        }
        x += e->advance;
    }
}

#endif
