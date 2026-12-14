// Animations: the GIF writer (decoded again here and compared with the frames it was given) and videos through the
// ffmpeg of the system (skipped when there is none)

#include <gtest/gtest.h>
#include "../util/media/fhgif.h"
#include "../util/media/fhffmpeg.h"
#include <filesystem>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>

namespace
{
// frames of a map-like animation: a smooth ramp (the terrain) and a disc of water that grows and moves
std::vector<std::vector<uint8_t>> MakeFrames(int w, int h, int n)
{
    std::vector<std::vector<uint8_t>> fr;
    for(int k = 0; k < n; k++)
    {
        std::vector<uint8_t> px((size_t)(w) * h * 4);
        double cx = w * (0.3 + 0.4 * k / std::max(1,n - 1)), cy = h * 0.5, rad = 5.0 + 2.0 * k;
        for(int y = 0; y < h; y++) for(int x = 0; x < w; x++)
        {
            uint8_t * p = &px[((size_t)(y) * w + x) * 4];
            double g = 120.0 + 100.0 * x / w + 20.0 * std::sin(y * 0.1);
            p[0] = (uint8_t)(g); p[1] = (uint8_t)(g); p[2] = (uint8_t)(g * 0.95); p[3] = 255;
            double d = std::hypot(x - cx,y - cy);
            if(d < rad)
            {
                double t = 1.0 - d / rad;
                p[0] = (uint8_t)(40 * (1 - t)); p[1] = (uint8_t)(120 + 80 * t); p[2] = (uint8_t)(230);
            }
        }
        fr.push_back(px);
    }
    return fr;
}

// a GIF decoder for the test: the frames as they show on the screen (disposal 1, transparency)
struct GifDecoded { int w = 0, h = 0; bool loop = false; std::vector<int> delays; std::vector<std::vector<uint8_t>> frames; };
bool DecodeGif(const std::string & path, GifDecoded & out)
{
    std::ifstream f(path,std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    if(d.size() < 13 || std::memcmp(d.data(),"GIF89a",6) != 0) return false;
    size_t p = 6;
    auto u16 = [&](size_t i){ return (int)(d[i]) | ((int)(d[i + 1]) << 8); };
    out.w = u16(p); out.h = u16(p + 2);
    uint8_t flags = d[p + 4];
    p += 7;
    std::vector<uint8_t> gct;
    if(flags & 0x80) { size_t n = (size_t)(3) << ((flags & 7) + 1); gct.assign(d.begin() + (long)(p),d.begin() + (long)(p + n)); p += n; }
    std::vector<uint8_t> screen((size_t)(out.w) * out.h * 3,0);
    int transp = -1, delay = 0;
    while(p < d.size())
    {
        uint8_t b = d[p++];
        if(b == 0x3B) break;
        if(b == 0x21)
        {
            uint8_t label = d[p++];
            if(label == 0xF9) { uint8_t fl = d[p + 1]; delay = u16(p + 2); transp = (fl & 1)? d[p + 4] : -1; }
            if(label == 0xFF && d[p] == 11 && std::memcmp(&d[p + 1],"NETSCAPE2.0",11) == 0) out.loop = true;
            while(d[p] != 0) p += d[p] + 1;
            p++;
            continue;
        }
        if(b != 0x2C) return false;
        int x0 = u16(p), y0 = u16(p + 2), fw = u16(p + 4), fh = u16(p + 6);
        uint8_t ifl = d[p + 8];
        p += 9;
        std::vector<uint8_t> ct = gct;
        if(ifl & 0x80) { size_t n = (size_t)(3) << ((ifl & 7) + 1); ct.assign(d.begin() + (long)(p),d.begin() + (long)(p + n)); p += n; }
        int minb = d[p++];
        std::vector<uint8_t> data;
        while(d[p] != 0) { data.insert(data.end(),d.begin() + (long)(p + 1),d.begin() + (long)(p + 1 + d[p])); p += d[p] + 1; }
        p++;
        //LZW
        int clear = 1 << minb, eoi = clear + 1, bits = minb + 1, next = eoi + 1, prev = -1;
        std::vector<std::vector<uint8_t>> table(4096);
        for(int i = 0; i < clear; i++) table[(size_t)(i)] = {(uint8_t)(i)};
        std::vector<uint8_t> idx;
        size_t bitpos = 0;
        while(true)
        {
            if(bitpos + (size_t)(bits) > data.size() * 8) break;
            int code = 0;
            for(int k = 0; k < bits; k++) { size_t bp = bitpos + (size_t)(k); if(data[bp >> 3] & (1 << (bp & 7))) code |= 1 << k; }
            bitpos += (size_t)(bits);
            if(code == clear) { bits = minb + 1; next = eoi + 1; prev = -1; continue; }
            if(code == eoi) break;
            std::vector<uint8_t> entry;
            if(prev < 0) { entry = table[(size_t)(code)]; }
            else
            {
                if(code < next) { entry = table[(size_t)(code)]; }
                else if(code == next) { entry = table[(size_t)(prev)]; entry.push_back(table[(size_t)(prev)][0]); }
                else return false;
                if(next < 4096)
                {
                    std::vector<uint8_t> ne = table[(size_t)(prev)];
                    ne.push_back(entry[0]);
                    table[(size_t)(next)] = ne;
                    next++;
                    if(next == (1 << bits) && bits < 12) bits++;
                }
            }
            idx.insert(idx.end(),entry.begin(),entry.end());
            prev = code;
        }
        if(idx.size() < (size_t)(fw) * fh) return false;
        for(int y = 0; y < fh; y++) for(int x = 0; x < fw; x++)
        {
            int c = idx[(size_t)(y) * fw + x];
            if(c == transp) continue;
            size_t s = ((size_t)(y + y0) * out.w + x + x0) * 3;
            screen[s] = ct[(size_t)(c) * 3]; screen[s + 1] = ct[(size_t)(c) * 3 + 1]; screen[s + 2] = ct[(size_t)(c) * 3 + 2];
        }
        out.frames.push_back(screen);
        out.delays.push_back(delay);
    }
    return true;
}

double MeanError(const std::vector<uint8_t> & rgba, const std::vector<uint8_t> & rgb)
{
    double e = 0.0;
    size_t n = rgb.size() / 3;
    for(size_t i = 0; i < n; i++) for(int a = 0; a < 3; a++) e += std::fabs((double)(rgba[i * 4 + a]) - rgb[i * 3 + a]);
    return e / (double)(n * 3);
}
}

TEST(MediaSuite, GifRoundTripKeepsTheFrames)
{
    std::string path = (std::filesystem::temp_directory_path() / "fh_test_anim.gif").string();
    const int w = 161, h = 97, n = 12;
    auto frames = MakeFrames(w,h,n);
    FHGifWriter g;
    std::string err;
    ASSERT_TRUE(g.Open(path,w,h,8,true,err)) << err;
    for(auto & f : frames) ASSERT_TRUE(g.AddFrame(f.data()));
    ASSERT_TRUE(g.Close(err)) << err;
    GifDecoded dec;
    ASSERT_TRUE(DecodeGif(path,dec));
    EXPECT_EQ(dec.w,w);
    EXPECT_EQ(dec.h,h);
    EXPECT_TRUE(dec.loop);
    ASSERT_EQ((int)(dec.frames.size()),n);
    for(int k = 0; k < n; k++)
    {
        double e = MeanError(frames[(size_t)(k)],dec.frames[(size_t)(k)]);
        EXPECT_LT(e,4.0) << "frame " << k;
        EXPECT_EQ(dec.delays[(size_t)(k)],8);
    }
    // the frames after the first are only what changed: smaller than the first
    std::error_code ec;
    double bytes = (double)(std::filesystem::file_size(path,ec));
    EXPECT_GT(bytes,1000.0);
    std::printf("GIF of %d frames of %dx%d: %.0f kB\n",n,w,h,bytes / 1024.0);
}

TEST(MediaSuite, GifWithoutDitherAndLongLzwRuns)
{
    // a large frame of noise and flat areas: the LZW table fills up and is cleared many times
    std::string path = (std::filesystem::temp_directory_path() / "fh_test_noise.gif").string();
    const int w = 640, h = 360;
    std::vector<uint8_t> px((size_t)(w) * h * 4);
    uint32_t s = 12345;
    for(size_t i = 0; i < (size_t)(w) * h; i++)
    {
        s = s * 1664525u + 1013904223u;
        bool flat = (i / w) < (size_t)(h / 2);
        uint8_t v = flat? 200 : (uint8_t)(s >> 24);
        px[i * 4] = v; px[i * 4 + 1] = (uint8_t)(flat? 100 : v / 2); px[i * 4 + 2] = (uint8_t)(255 - v); px[i * 4 + 3] = 255;
    }
    FHGifWriter g;
    g.dither = false;
    std::string err;
    ASSERT_TRUE(g.Open(path,w,h,10,false,err)) << err;
    ASSERT_TRUE(g.AddFrame(px.data()));
    ASSERT_TRUE(g.Close(err));
    GifDecoded dec;
    ASSERT_TRUE(DecodeGif(path,dec));
    ASSERT_EQ(dec.frames.size(),(size_t)(1));
    EXPECT_FALSE(dec.loop);
    // the flat half exactly, the noise to within the palette of 256 colors
    double e_flat = 0.0;
    for(size_t i = 0; i < (size_t)(w) * (h / 2); i++) for(int a = 0; a < 3; a++) e_flat += std::fabs((double)(px[i * 4 + a]) - dec.frames[0][i * 3 + a]);
    EXPECT_LT(e_flat / ((double)(w) * (h / 2) * 3),1.0);
    EXPECT_LT(MeanError(px,dec.frames[0]),8.0);
}

TEST(MediaSuite, VideoThroughSystemFFmpeg)
{
    std::string ff = FHFindFFmpeg();
    if(ff.empty()) GTEST_SKIP() << "no ffmpeg on this system";
    const int w = 161, h = 97, n = 24;   // an odd size: the writer pads it to even
    auto frames = MakeFrames(w,h,n);
    for(const char * fmt : {"mp4","webm"})
    {
        std::string path = (std::filesystem::temp_directory_path() / (std::string("fh_test_anim.") + fmt)).string();
        FHVideoWriter v;
        std::string err;
        ASSERT_TRUE(v.Open(path,w,h,12.0,fmt,70,err)) << err;
        for(auto & f : frames) ASSERT_TRUE(v.AddFrame(f.data()));
        ASSERT_TRUE(v.Close(err)) << err;
        std::error_code ec;
        EXPECT_GT(std::filesystem::file_size(path,ec),(uintmax_t)(1000)) << fmt;
        // ffprobe next to ffmpeg: the number of frames and the size
        std::filesystem::path probe = std::filesystem::path(ff).parent_path() / "ffprobe";
        if(std::filesystem::exists(probe,ec))
        {
            std::string cmd = probe.string() + " -v error -count_frames -select_streams v:0 -show_entries stream=nb_read_frames,width,height -of csv=p=0 " + path;
            FILE * pp = popen(cmd.c_str(),"r");
            ASSERT_NE(pp,nullptr);
            char buf[256] = {0};
            size_t k = std::fread(buf,1,sizeof(buf) - 1,pp);
            pclose(pp);
            std::string out(buf,k);
            EXPECT_NE(out.find("162,98," + std::to_string(n)),std::string::npos) << fmt << ": " << out;
        }
    }
}

TEST(MediaSuite, VideoReportsAMissingProgram)
{
    FHVideoWriter v;
    v.ffmpeg = "/no/such/ffmpeg";
    std::string err;
    std::string path = (std::filesystem::temp_directory_path() / "fh_test_none.mp4").string();
    bool ok = v.Open(path,16,16,10.0,"mp4",50,err);
    if(ok)
    {
        std::vector<uint8_t> px(16 * 16 * 4,128);
        v.AddFrame(px.data());
        ok = v.Close(err);
    }
    EXPECT_FALSE(ok);
    EXPECT_FALSE(err.empty());
}
