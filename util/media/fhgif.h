#ifndef FHGIF_H
#define FHGIF_H

/*
 * An animated GIF writer (GIF89a), self-contained: frames of RGBA pixels in, a looping animation out.
 *
 *  - every frame gets its own palette of up to 256 colors (median cut over a sample of its pixels, by the axis of the
 *    largest range of each box), so a map with a smooth color ramp keeps its colors from frame to frame as well as a
 *    single palette would, and a frame that changes colors (a flood that grows) is not stuck with the colors of the first
 *  - error diffusion (Floyd-Steinberg, serpentine) hides the steps between the colors of the palette; off: nearest color
 *  - pixels that did not change since the previous frame (compared with the frame as it was given, to within a
 *    tolerance) are transparent and only the rectangle that changed is written, so a map where only the water moves
 *    stays small
 *  - LZW coding of the GIF (variable code size up to 12 bits, clear code when the table is full)
 *  - the delay of a frame in hundredths of a second, loop forever (NETSCAPE2.0) or once
 *
 * Usage: FHGifWriter g; g.Open(path,w,h,delay_cs,loop,err); g.AddFrame(rgba); ...; g.Close(err);
 */

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <array>
#include <cmath>

class FHGifWriter
{
public:
    bool dither = true;
    int max_colors = 256;
    int same_tolerance = 0;      // 0-255: a pixel within this of the last frame is left transparent (0: exactly equal)

    ~FHGifWriter() { std::string e; Close(e); }

    bool Open(const std::string & path, int w, int h, int delay_cs, bool loop, std::string & err)
    {
        if(w <= 0 || h <= 0 || w > 65535 || h > 65535) { err = "The size of the animation is out of range"; return false; }
        f_ = std::fopen(path.c_str(),"wb");
        if(f_ == nullptr) { err = "Could not write " + path; return false; }
        w_ = w; h_ = h; delay_ = std::max(2,delay_cs);
        //header and logical screen: no global palette (every frame has its own)
        Put("GIF89a",6);
        U16(w_); U16(h_);
        Byte(0x70); // no global color table, color resolution 8 bits
        Byte(0); Byte(0);
        if(loop)
        {
            const uint8_t app[] = {0x21,0xFF,0x0B,'N','E','T','S','C','A','P','E','2','.','0',0x03,0x01,0x00,0x00,0x00};
            Put(app,sizeof(app));
        }
        frames_ = 0;
        prev_.clear();
        return true;
    }

    int Frames() const { return frames_; }

    // a frame of w x h RGBA pixels (row-major, top row first); delay_cs: its own delay (-1: the delay of Open)
    bool AddFrame(const uint8_t * rgba, int delay_cs = -1)
    {
        if(f_ == nullptr) return false;
        size_t n = (size_t)(w_) * h_;
        //the palette of the frame
        std::vector<std::array<uint8_t,3>> pal = Palette(rgba,n);
        // the transparent index: the last one; the palette keeps room for it when there is a previous frame
        bool use_transp = !prev_.empty();
        int ncol = (int)(pal.size());
        int transp = use_transp? ncol : -1;
        int total = ncol + (use_transp? 1 : 0);
        int bits = 1;
        while((1 << bits) < total) bits++;
        int size = 1 << bits;
        //indices, with error diffusion
        std::vector<uint8_t> idx(n);
        Quantize(rgba,pal,idx,transp);
        //the rectangle that changed (the rest of the frame is not written)
        int x0 = 0, y0 = 0, x1 = w_ - 1, y1 = h_ - 1;
        if(use_transp)
        {
            x0 = w_; y0 = h_; x1 = -1; y1 = -1;
            for(int y = 0; y < h_; y++) for(int x = 0; x < w_; x++)
            {
                if(idx[(size_t)(y) * w_ + x] == (uint8_t)(transp)) continue;
                x0 = std::min(x0,x); x1 = std::max(x1,x); y0 = std::min(y0,y); y1 = std::max(y1,y);
            }
            if(x1 < 0) { x0 = 0; y0 = 0; x1 = 0; y1 = 0; }
        }
        int fw = x1 - x0 + 1, fh = y1 - y0 + 1;
        //graphic control: delay, transparency, disposal 1 (leave the frame: the next draws over it)
        Byte(0x21); Byte(0xF9); Byte(4);
        Byte((uint8_t)((1 << 2) | (use_transp? 1 : 0)));
        U16(delay_cs > 0? delay_cs : delay_);
        Byte((uint8_t)(use_transp? transp : 0));
        Byte(0);
        //image descriptor with its own palette
        Byte(0x2C);
        U16(x0); U16(y0); U16(fw); U16(fh);
        Byte((uint8_t)(0x80 | (bits - 1)));
        for(int i = 0; i < size; i++)
        {
            if(i < ncol) { Byte(pal[(size_t)(i)][0]); Byte(pal[(size_t)(i)][1]); Byte(pal[(size_t)(i)][2]); }
            else { Byte(0); Byte(0); Byte(0); }
        }
        //the pixels of the rectangle, LZW coded
        std::vector<uint8_t> sub((size_t)(fw) * fh);
        for(int y = 0; y < fh; y++) std::memcpy(&sub[(size_t)(y) * fw],&idx[(size_t)(y + y0) * w_ + x0],(size_t)(fw));
        Lzw(sub,std::max(2,bits));
        //the frame as it was given, for the next one (a pixel left transparent keeps the value it had)
        if(prev_.size() != n * 3) prev_.assign(n * 3,0);
        for(size_t i = 0; i < n; i++)
        {
            if(use_transp && idx[i] == (uint8_t)(transp)) continue;
            prev_[i * 3] = rgba[i * 4]; prev_[i * 3 + 1] = rgba[i * 4 + 1]; prev_[i * 3 + 2] = rgba[i * 4 + 2];
        }
        frames_++;
        return !std::ferror(f_);
    }

    bool Close(std::string & err)
    {
        if(f_ == nullptr) return true;
        Byte(0x3B);
        bool ok = !std::ferror(f_);
        std::fclose(f_);
        f_ = nullptr;
        if(!ok) err = "The animation could not be written completely";
        return ok;
    }

private:
    FILE * f_ = nullptr;
    int w_ = 0, h_ = 0, delay_ = 10, frames_ = 0;
    std::vector<uint8_t> prev_;      // the RGB of the last frame as it was given (not as quantized): a pixel equal to it is
                                     // the same on the screen, as the last frame showed it, so it stays transparent

    void Byte(uint8_t b) { std::fputc(b,f_); }
    void U16(int v) { Byte((uint8_t)(v & 0xFF)); Byte((uint8_t)((v >> 8) & 0xFF)); }
    void Put(const void * p, size_t n) { std::fwrite(p,1,n,f_); }

    // median cut over a sample of the pixels that differ from the previous frame (all of them for the first frame)
    std::vector<std::array<uint8_t,3>> Palette(const uint8_t * rgba, size_t n)
    {
        std::vector<std::array<uint8_t,3>> px;
        size_t step = std::max<size_t>(1,n / 60000);
        px.reserve(n / step + 1);
        for(size_t i = 0; i < n; i += step)
        {
            if(!prev_.empty() && Same(rgba + i * 4,&prev_[i * 3])) continue;
            px.push_back({rgba[i * 4],rgba[i * 4 + 1],rgba[i * 4 + 2]});
        }
        if(px.empty()) px.push_back({rgba[0],rgba[1],rgba[2]});
        int want = std::clamp(max_colors - (prev_.empty()? 0 : 1),2,256 - (prev_.empty()? 0 : 1));
        struct Box { size_t a, b; };
        std::vector<Box> boxes = {{0,px.size()}};
        while((int)(boxes.size()) < want)
        {
            //the box with the largest range, split at its median along that axis
            int best = -1, axis = 0, range = 0;
            for(size_t k = 0; k < boxes.size(); k++)
            {
                if(boxes[k].b - boxes[k].a < 2) continue;
                for(int ax = 0; ax < 3; ax++)
                {
                    int mn = 255, mx = 0;
                    for(size_t i = boxes[k].a; i < boxes[k].b; i++) { mn = std::min<int>(mn,px[i][ax]); mx = std::max<int>(mx,px[i][ax]); }
                    if(mx - mn > range) { range = mx - mn; best = (int)(k); axis = ax; }
                }
            }
            if(best < 0 || range == 0) break;
            Box bx = boxes[(size_t)(best)];
            size_t mid = bx.a + (bx.b - bx.a) / 2;
            std::nth_element(px.begin() + (long)(bx.a),px.begin() + (long)(mid),px.begin() + (long)(bx.b),
                             [axis](const std::array<uint8_t,3> & p, const std::array<uint8_t,3> & q){ return p[axis] < q[axis]; });
            boxes[(size_t)(best)] = {bx.a,mid};
            boxes.push_back({mid,bx.b});
        }
        std::vector<std::array<uint8_t,3>> pal;
        for(const Box & bx : boxes)
        {
            double s[3] = {0,0,0};
            for(size_t i = bx.a; i < bx.b; i++) for(int ax = 0; ax < 3; ax++) s[ax] += px[i][ax];
            double m = (double)(std::max<size_t>(1,bx.b - bx.a));
            pal.push_back({(uint8_t)(std::lround(s[0] / m)),(uint8_t)(std::lround(s[1] / m)),(uint8_t)(std::lround(s[2] / m))});
        }
        return pal;
    }

    bool Same(const uint8_t * c, const uint8_t * p) const
    {
        return std::abs((int)(c[0]) - p[0]) <= same_tolerance && std::abs((int)(c[1]) - p[1]) <= same_tolerance && std::abs((int)(c[2]) - p[2]) <= same_tolerance;
    }

    // the nearest color of the palette (a small cache of the last lookups by the color)
    struct Cache { uint32_t key = 0xFFFFFFFFu; uint8_t idx = 0; };
    std::vector<Cache> cache_;
    uint8_t Nearest(const std::vector<std::array<uint8_t,3>> & pal, int r, int g, int b)
    {
        uint32_t key = ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b);
        Cache & c = cache_[(key * 2654435761u) >> 18];
        if(c.key == key) return c.idx;
        int best = 0, bd = 1 << 30;
        for(size_t i = 0; i < pal.size(); i++)
        {
            int dr = r - pal[i][0], dg = g - pal[i][1], db = b - pal[i][2];
            // weighted as the eye sees: green most, blue least
            int d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
            if(d < bd) { bd = d; best = (int)(i); }
        }
        c.key = key; c.idx = (uint8_t)(best);
        return (uint8_t)(best);
    }

    void Quantize(const uint8_t * rgba, const std::vector<std::array<uint8_t,3>> & pal, std::vector<uint8_t> & idx, int transp)
    {
        cache_.assign(1 << 14,Cache());
        std::vector<float> err0((size_t)(w_ + 2) * 3,0.0f), err1((size_t)(w_ + 2) * 3,0.0f);
        for(int y = 0; y < h_; y++)
        {
            bool rev = (y & 1) != 0;
            std::fill(err1.begin(),err1.end(),0.0f);
            for(int k = 0; k < w_; k++)
            {
                int x = rev? w_ - 1 - k : k;
                size_t i = (size_t)(y) * w_ + x;
                const uint8_t * c = rgba + i * 4;
                // unchanged since the last frame: transparent, and its error is not carried
                if(transp >= 0 && Same(c,&prev_[i * 3])) { idx[i] = (uint8_t)(transp); continue; }
                float v[3];
                for(int ax = 0; ax < 3; ax++) v[ax] = std::clamp((float)(c[ax]) + (dither? err0[(size_t)(x + 1) * 3 + ax] : 0.0f),0.0f,255.0f);
                uint8_t q = Nearest(pal,(int)(v[0] + 0.5f),(int)(v[1] + 0.5f),(int)(v[2] + 0.5f));
                idx[i] = q;
                if(!dither) continue;
                int dx = rev? -1 : 1;
                for(int ax = 0; ax < 3; ax++)
                {
                    float e = v[ax] - (float)(pal[q][ax]);
                    err0[(size_t)(x + 1 + dx) * 3 + ax] += e * 7.0f / 16.0f;
                    err1[(size_t)(x + 1 - dx) * 3 + ax] += e * 3.0f / 16.0f;
                    err1[(size_t)(x + 1) * 3 + ax] += e * 5.0f / 16.0f;
                    err1[(size_t)(x + 1 + dx) * 3 + ax] += e * 1.0f / 16.0f;
                }
            }
            std::swap(err0,err1);
        }
    }

    // LZW of the GIF: codes in sub-blocks of at most 255 bytes
    void Lzw(const std::vector<uint8_t> & data, int min_bits)
    {
        Byte((uint8_t)(min_bits));
        const int clear = 1 << min_bits, eoi = clear + 1;
        int bits = min_bits + 1, next = eoi + 1;
        //the table: (prefix code, byte) -> code, open addressing
        const size_t HS = 1 << 13;
        std::vector<int32_t> hkey(HS,-1), hval(HS,0);
        auto reset = [&]() { std::fill(hkey.begin(),hkey.end(),-1); bits = min_bits + 1; next = eoi + 1; };
        std::vector<uint8_t> block;
        uint32_t acc = 0;
        int nacc = 0;
        auto emit = [&](int code)
        {
            acc |= (uint32_t)(code) << nacc;
            nacc += bits;
            while(nacc >= 8)
            {
                block.push_back((uint8_t)(acc & 0xFF));
                acc >>= 8; nacc -= 8;
                if(block.size() == 255) { Byte(255); Put(block.data(),255); block.clear(); }
            }
        };
        emit(clear);
        if(data.empty()) { emit(eoi); }
        else
        {
            int prefix = data[0];
            for(size_t i = 1; i < data.size(); i++)
            {
                int c = data[i];
                int32_t key = (prefix << 8) | c;
                size_t h = ((uint32_t)(key) * 2654435761u) >> 19;
                int found = -1;
                while(hkey[h] != -1)
                {
                    if(hkey[h] == key) { found = hval[h]; break; }
                    h = (h + 1) & (HS - 1);
                }
                if(found >= 0) { prefix = found; continue; }
                emit(prefix);
                if(next < 4096)
                {
                    hkey[h] = key; hval[h] = next;
                    // the code size grows when the next code no longer fits: the decoder reads it one code later
                    if(next == (1 << bits) && bits < 12) bits++;
                    next++;
                }else
                {
                    emit(clear);
                    reset();
                }
                prefix = c;
            }
            emit(prefix);
            emit(eoi);
        }
        if(nacc > 0) { block.push_back((uint8_t)(acc & 0xFF)); }
        if(!block.empty()) { Byte((uint8_t)(block.size())); Put(block.data(),block.size()); }
        Byte(0);
    }
};

#endif // FHGIF_H
