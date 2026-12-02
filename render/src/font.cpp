#include "font.hpp"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstring>

namespace nyan::render {

uint32_t nextCodepoint(const std::string& s, size_t& i) {
    auto c = static_cast<uint8_t>(s[i++]);
    if (c < 0x80) return c;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t cp = c & (0x3F >> extra);
    for (int k = 0; k < extra && i < s.size(); ++k) cp = (cp << 6) | (static_cast<uint8_t>(s[i++]) & 0x3F);
    return cp;
}

FontAtlas::FontAtlas(Bytes ttf, int face, bool fakeBold)
    : data_(std::move(ttf)), face_(face), fakeBold_(fakeBold) {
    GLint maxTextureSize = 2048;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
    size_ = maxTextureSize >= 4096 ? 4096 : 2048;
    pixels_.assign(static_cast<size_t>(size_) * size_, 0);
    if (!data_.empty() && stbtt_InitFont(&info_, data_.data(), stbtt_GetFontOffsetForIndex(data_.data(), face))) {
        valid_ = true;
        stbtt_GetFontVMetrics(&info_, &ascent_, &descent_, &lineGap_);
    }
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, size_, size_, 0, GL_RED, GL_UNSIGNED_BYTE, pixels_.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

FontAtlas::~FontAtlas() {
    glDeleteTextures(1, &texture_);
}

float FontAtlas::kern(uint32_t a, uint32_t b, int pixelSize) const {
    if (!valid_) return 0;
    return stbtt_GetCodepointKernAdvance(&info_, static_cast<int>(a), static_cast<int>(b)) * scale(pixelSize);
}

bool FontAtlas::rasterize(uint32_t cp, int px, std::vector<uint8_t>& out, int& x0, int& y0, int& w, int& h) const {
    const float s = scale(px);
    const int c = static_cast<int>(cp);
    if (!fakeBold_) {
        int x1, y1;
        stbtt_GetCodepointBitmapBox(&info_, c, s, s, &x0, &y0, &x1, &y1);
        w = x1 - x0, h = y1 - y0;
        if (w <= 0 || h <= 0) return false;
        out.assign(static_cast<size_t>(w) * h, 0);
        stbtt_MakeCodepointBitmap(&info_, out.data(), w, h, w, s, s, c);
        return true;
    }
    // Windows' own bold for a face that has none (GDI, as Wine reproduces it: FT_Outline_Embolden by
    // ppem / 24, which grows the outline that much rightwards and upwards, its left and bottom edges
    // staying): the outline swept over that square, here the coverage's maximum over renders
    // shifted across it (0, half and all of it each way). Fitted: not compared with PC.
    const float k = static_cast<float>(px) / 24.0f;
    struct Pass {
        std::vector<uint8_t> a;
        int x0, y0, w, h;
    };
    std::vector<Pass> passes;
    int bx0 = INT32_MAX, by0 = INT32_MAX, bx1 = INT32_MIN, by1 = INT32_MIN;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            // Right by dx, up by dy: stb shifts right and down by a fraction, the whole pixels after.
            const float dx = k * static_cast<float>(i) / 2.0f, dy = -k * static_cast<float>(j) / 2.0f;
            const float ix = std::floor(dx), iy = std::floor(dy);
            const float fx = dx - ix, fy = dy - iy;
            int px0, py0, px1, py1;
            stbtt_GetCodepointBitmapBoxSubpixel(&info_, c, s, s, fx, fy, &px0, &py0, &px1, &py1);
            Pass p{{}, px0 + static_cast<int>(ix), py0 + static_cast<int>(iy), px1 - px0, py1 - py0};
            if (p.w <= 0 || p.h <= 0) continue;
            p.a.assign(static_cast<size_t>(p.w) * p.h, 0);
            stbtt_MakeCodepointBitmapSubpixel(&info_, p.a.data(), p.w, p.h, p.w, s, s, fx, fy, c);
            bx0 = std::min(bx0, p.x0), by0 = std::min(by0, p.y0);
            bx1 = std::max(bx1, p.x0 + p.w), by1 = std::max(by1, p.y0 + p.h);
            passes.push_back(std::move(p));
        }
    }
    if (passes.empty()) return false;
    x0 = bx0, y0 = by0, w = bx1 - bx0, h = by1 - by0;
    out.assign(static_cast<size_t>(w) * h, 0);
    for (const auto& p : passes) {
        for (int y = 0; y < p.h; ++y) {
            uint8_t* row = &out[static_cast<size_t>(p.y0 - y0 + y) * w + (p.x0 - x0)];
            const uint8_t* src = &p.a[static_cast<size_t>(y) * p.w];
            for (int x = 0; x < p.w; ++x) row[x] = std::max(row[x], src[x]);
        }
    }
    return true;
}

const Glyph& FontAtlas::glyph(uint32_t cp, int px) {
    uint64_t key = (static_cast<uint64_t>(px) << 32) | cp;
    auto it = glyphs_.find(key);
    if (it != glyphs_.end()) return it->second;

    Glyph g{};
    if (valid_) {
        float s = scale(px);
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info_, static_cast<int>(cp), &adv, &lsb);
        g.advance = adv * s;
        // Windows' emboldened glyph steps one pixel further (Wine: the advance plus 1 << 6).
        if (fakeBold_) g.advance += 1.0f;
        int x0, y0, w, h;
        std::vector<uint8_t> a;
        int ax = 0, ay = 0;
        if (rasterize(cp, px, a, x0, y0, w, h) && reserve(w, h, ax, ay)) {
            for (int y = 0; y < h; ++y)
                std::memcpy(&pixels_[static_cast<size_t>(ay + y) * size_ + ax], &a[static_cast<size_t>(y) * w], static_cast<size_t>(w));
            g.u0 = static_cast<float>(ax) / size_;
            g.v0 = static_cast<float>(ay) / size_;
            g.u1 = static_cast<float>(ax + w) / size_;
            g.v1 = static_cast<float>(ay + h) / size_;
            g.x0 = static_cast<float>(x0);
            g.y0 = static_cast<float>(y0);
            g.x1 = static_cast<float>(x0 + w);
            g.y1 = static_cast<float>(y0 + h);
        }
    }
    return glyphs_.emplace(key, g).first->second;
}

bool FontAtlas::reserve(int w, int h, int& x, int& y) {
    if (w + 2 >= size_ || h + 2 >= size_) return false;
    if (penX_ + w + 1 >= size_) {
        penX_ = 1;
        penY_ += rowHeight_ + 1;
        rowHeight_ = 0;
    }
    if (penY_ + h + 1 >= size_) {
        // Atlas full: start over. Glyphs are re-rasterised as they are requested again.
        ++perf_.rollovers;
        std::fill(pixels_.begin(), pixels_.end(), 0);
        glyphs_.clear();
        edges_.clear();
        // The GPU atlas still contains the previous generation; clear it on the next flush.
        fullDirty_ = true;
        dirty_ = true;
        dirtyRects_.clear();
        ++generation_;
        penX_ = penY_ = 1;
        rowHeight_ = 0;
    }
    x = penX_;
    y = penY_;
    penX_ += w + 1;
    rowHeight_ = std::max(rowHeight_, h);
    dirty_ = true;
    if (!fullDirty_) {
        // Atlas allocation is row-packed. Coalesce glyphs on the current row
        // into one upload rectangle instead of issuing one GL call per glyph.
        if (!dirtyRects_.empty() && dirtyRects_.back().y == y) {
            DirtyRect& last = dirtyRects_.back();
            const int right = std::max(last.x + last.w, x + w);
            const int bottom = std::max(last.y + last.h, y + h);
            last.w = right - last.x;
            last.h = bottom - last.y;
        } else {
            dirtyRects_.push_back({x, y, w, h});
        }
    }
    return true;
}

const Glyph& FontAtlas::edge(uint32_t cp, int px, bool around, bool rightdown) {
    const uint64_t key = (static_cast<uint64_t>(px) << 34) | (static_cast<uint64_t>(around) << 33) |
                         (static_cast<uint64_t>(rightdown) << 32) | cp;
    auto it = edges_.find(key);
    if (it != edges_.end()) { ++perf_.edgeHits; return it->second; }
    ++perf_.edgeMisses;
    const auto edgeStart = std::chrono::steady_clock::now();

    Glyph e{};
    if (valid_ && (around || rightdown)) {
        // Copy the small Glyph record before reserve(): reserve may roll over the atlas
        // and clear the glyph map, invalidating references into it.
        const Glyph base = glyph(cp, px);
        if (base.x1 > base.x0 && base.y1 > base.y0) {
            const int gx = static_cast<int>(std::lround(base.u0 * size_));
            const int gy = static_cast<int>(std::lround(base.v0 * size_));
            const int gx1 = static_cast<int>(std::lround(base.u1 * size_));
            const int gy1 = static_cast<int>(std::lround(base.v1 * size_));
            const int x0 = static_cast<int>(std::lround(base.x0));
            const int y0 = static_cast<int>(std::lround(base.y0));
            const int w = gx1 - gx;
            const int h = gy1 - gy;
            if (w > 0 && h > 0) {
                constexpr int kPad = 2;
                const int x1 = x0 + w, y1 = y0 + h;
                const int W = w + 2 * kPad, H = h + 2 * kPad;
                const size_t count = static_cast<size_t>(W) * H;

                // Read directly from the base atlas into the padded scratch mask.
                edgeScratchA_.assign(count, 0);
                for (int row = 0; row < h; ++row) {
                    std::memcpy(&edgeScratchA_[static_cast<size_t>(kPad + row) * W + kPad],
                                &pixels_[static_cast<size_t>(gy + row) * size_ + gx],
                                static_cast<size_t>(w));
                }
                edgeScratchRow_.assign(count, 0);
                edgeScratchResult_.assign(count, 0);
                auto at = [&](const std::vector<uint8_t>& v, int x, int y) -> int {
                    return x < 0 || y < 0 || x >= W || y >= H ? 0 : v[static_cast<size_t>(y) * W + x];
                };

                if (around) {
                    for (int y = 0; y < H; ++y) {
                        for (int x = 0; x < W; ++x) {
                            edgeScratchRow_[static_cast<size_t>(y) * W + x] =
                                static_cast<uint8_t>(std::min(255, at(edgeScratchA_, x - 1, y) +
                                                                     at(edgeScratchA_, x, y) +
                                                                     at(edgeScratchA_, x + 1, y)));
                        }
                    }
                    for (int y = 0; y < H; ++y) {
                        for (int x = 0; x < W; ++x) {
                            edgeScratchResult_[static_cast<size_t>(y) * W + x] =
                                static_cast<uint8_t>(std::min(255, at(edgeScratchRow_, x, y - 1) +
                                                                     at(edgeScratchRow_, x, y) +
                                                                     at(edgeScratchRow_, x, y + 1)));
                        }
                    }
                }

                if (rightdown) {
                    // Keep the completed around-mask as the input without copying the entire
                    // bitmap. Every interior output pixel is overwritten below; only the top
                    // row and left column need clearing to preserve the original zero padding.
                    edgeScratchBase_.swap(edgeScratchResult_);
                    edgeScratchResult_.resize(count);
                    std::fill_n(edgeScratchResult_.data(), W, 0);
                    for (int y = 1; y < H; ++y) {
                        uint8_t* outRow = edgeScratchResult_.data() + static_cast<size_t>(y) * W;
                        outRow[0] = 0;
                        for (int x = 1; x < W; ++x) {
                            outRow[x] =
                                static_cast<uint8_t>(std::min(255, at(edgeScratchA_, x - 1, y - 1) +
                                                                     at(edgeScratchBase_, x - 1, y - 1) +
                                                                     at(edgeScratchBase_, x, y)));
                        }
                    }
                }

                int ax = 0, ay = 0;
                if (reserve(W, H, ax, ay)) {
                    for (int row = 0; row < H; ++row) {
                        std::memcpy(&pixels_[static_cast<size_t>(ay + row) * size_ + ax],
                                    &edgeScratchResult_[static_cast<size_t>(row) * W],
                                    static_cast<size_t>(W));
                    }
                    e.u0 = static_cast<float>(ax) / size_;
                    e.v0 = static_cast<float>(ay) / size_;
                    e.u1 = static_cast<float>(ax + W) / size_;
                    e.v1 = static_cast<float>(ay + H) / size_;
                    e.x0 = static_cast<float>(x0 - kPad);
                    e.y0 = static_cast<float>(y0 - kPad);
                    e.x1 = static_cast<float>(x1 + kPad);
                    e.y1 = static_cast<float>(y1 + kPad);
                }
            }
        }
    }
    perf_.edgeNanoseconds += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - edgeStart).count());
    return edges_.emplace(key, e).first->second;
}

void FontAtlas::flush() {
    if (!dirty_) return;
    glBindTexture(GL_TEXTURE_2D, texture_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (fullDirty_) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size_, size_, GL_RED, GL_UNSIGNED_BYTE, pixels_.data());
        ++perf_.uploadCalls;
        perf_.uploadBytes += static_cast<uint64_t>(size_) * size_;
    } else {
        // GLES 3.0 row-length support lets each glyph upload directly from the full CPU atlas.
        // This avoids transferring the entire 4 MiB texture for every newly encountered glyph.
        glPixelStorei(GL_UNPACK_ROW_LENGTH, size_);
        for (const DirtyRect& r : dirtyRects_) {
            const uint8_t* region = pixels_.data() + static_cast<size_t>(r.y) * size_ + r.x;
            glTexSubImage2D(GL_TEXTURE_2D, 0, r.x, r.y, r.w, r.h, GL_RED, GL_UNSIGNED_BYTE, region);
            ++perf_.uploadCalls;
            perf_.uploadBytes += static_cast<uint64_t>(r.w) * r.h;
        }
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    }
    dirty_ = false;
    fullDirty_ = false;
    dirtyRects_.clear();
}

}  // namespace nyan::render
