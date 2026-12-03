#ifndef FHUNICODE_H
#define FHUNICODE_H

/*
 * Text in any language: UTF-8 helpers and script functions that count characters instead of bytes (the strings of
 * scripts are UTF-8 bytes): Utf8Length, Utf8Substr, Utf8Upper, Utf8Lower, Utf8Chars, Utf8Valid, Utf8Fix, Utf8Codes,
 * Utf8FromCodes. Upper and lower case for Latin (with the accented letters of Europe), Greek, Cyrillic and Armenian.
 * Also the code page 1252 of the standard fonts of PDF (ToWinAnsi), and paths of files from UTF-8 (U8Path).
 */

#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>

namespace fhutf8
{

// the code points of UTF-8 text; invalid bytes become U+FFFD
inline std::vector<char32_t> Decode(const std::string & s)
{
    std::vector<char32_t> v;
    v.reserve(s.size());
    size_t i = 0, n = s.size();
    while(i < n)
    {
        unsigned char c = (unsigned char)(s[i]);
        char32_t cp;
        int len;
        if(c < 0x80) { cp = c; len = 1; }
        else if((c >> 5) == 0x6) { cp = c & 0x1F; len = 2; }
        else if((c >> 4) == 0xE) { cp = c & 0x0F; len = 3; }
        else if((c >> 3) == 0x1E) { cp = c & 0x07; len = 4; }
        else { v.push_back(0xFFFD); i++; continue; }
        if(i + (size_t)(len) > n) { v.push_back(0xFFFD); i++; continue; }
        bool ok = true;
        for(int k = 1; k < len; k++)
        {
            unsigned char d = (unsigned char)(s[i + (size_t)(k)]);
            if((d >> 6) != 0x2) { ok = false; break; }
            cp = (cp << 6) | (d & 0x3F);
        }
        //(overlong forms, surrogates and values above U+10FFFF are invalid)
        if(!ok || (len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000) || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { v.push_back(0xFFFD); i++; continue; }
        v.push_back(cp);
        i += (size_t)(len);
    }
    return v;
}

inline void Append(std::string & s, char32_t c)
{
    if(c < 0x80) s += (char)(c);
    else if(c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 0x3F)); }
    else if(c < 0x10000) { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
    else { s += (char)(0xF0 | (c >> 18)); s += (char)(0x80 | ((c >> 12) & 0x3F)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
}

inline std::string Encode(const std::vector<char32_t> & v)
{
    std::string s;
    s.reserve(v.size());
    for(char32_t c : v) Append(s,c);
    return s;
}

inline bool Valid(const std::string & s) { return Encode(Decode(s)) == s; }

// lower case to upper case (and back) for the scripts with case that are most used
inline char32_t Upper(char32_t c)
{
    if(c >= 'a' && c <= 'z') return c - 32;
    if(c < 0x80) return c;
    if((c >= 0xE0 && c <= 0xFE && c != 0xF7)) return c - 32;
    if(c == 0xFF) return 0x178;
    if(c == 0x138 || c == 0x149) return c;
    if(c >= 0x100 && c <= 0x17F)
    {
        if(c == 0x131) return 'I';
        if((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c % 2 == 0)? c - 1 : c;
        if(c == 0x17F) return 'S';
        return (c % 2 == 1)? c - 1 : c;
    }
    if(c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) return c - 32;
    if(c == 0x3C2) return 0x3A3;
    if(c >= 0x3AC && c <= 0x3AF) { static const char32_t m[] = {0x386,0x388,0x389,0x38A}; return m[c - 0x3AC]; }
    if(c == 0x3CC) return 0x38C;
    if(c == 0x3CD) return 0x38E;
    if(c == 0x3CE) return 0x38F;
    if(c >= 0x430 && c <= 0x44F) return c - 32;
    if(c >= 0x450 && c <= 0x45F) return c - 80;
    if((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x4FF)) return (c % 2 == 1)? c - 1 : c;
    if(c >= 0x4C1 && c <= 0x4CE) return (c % 2 == 0)? c - 1 : c;
    if(c >= 0x561 && c <= 0x586) return c - 48;
    if(c >= 0x1E00 && c <= 0x1EFF) return (c % 2 == 1)? c - 1 : c;
    return c;
}
inline char32_t Lower(char32_t c)
{
    if(c >= 'A' && c <= 'Z') return c + 32;
    if(c < 0x80) return c;
    if(c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    if(c == 0x178) return 0xFF;
    if(c == 0x138 || c == 0x149) return c;
    if(c >= 0x100 && c <= 0x17F)
    {
        if(c == 0x130) return 'i';
        if((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c % 2 == 1)? c + 1 : c;
        return (c % 2 == 0)? c + 1 : c;
    }
    if(c >= 0x391 && c <= 0x3A9 && c != 0x3A2) return c + 32;
    if(c == 0x386) return 0x3AC;
    if(c >= 0x388 && c <= 0x38A) return c + 37;
    if(c == 0x38C) return 0x3CC;
    if(c == 0x38E) return 0x3CD;
    if(c == 0x38F) return 0x3CE;
    if(c >= 0x410 && c <= 0x42F) return c + 32;
    if(c >= 0x400 && c <= 0x40F) return c + 80;
    if((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x4FF)) return (c % 2 == 0)? c + 1 : c;
    if(c >= 0x4C1 && c <= 0x4CE) return (c % 2 == 1)? c + 1 : c;
    if(c >= 0x531 && c <= 0x556) return c + 48;
    if(c >= 0x1E00 && c <= 0x1EFF) return (c % 2 == 0)? c + 1 : c;
    return c;
}

inline std::string ToUpper(const std::string & s) { std::vector<char32_t> v = Decode(s); for(char32_t & c : v) c = Upper(c); return Encode(v); }
inline std::string ToLower(const std::string & s) { std::vector<char32_t> v = Decode(s); for(char32_t & c : v) c = Lower(c); return Encode(v); }

// text for the standard fonts of PDF (code page 1252); characters it has not become ?
inline std::string ToWinAnsi(const std::string & s)
{
    static const char32_t hi[32] = {0x20AC,0,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,0x2C6,0x2030,0x160,0x2039,0x152,0,0x17D,0,
                                    0,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x2DC,0x2122,0x161,0x203A,0x153,0,0x17E,0x178};
    std::string o;
    for(char32_t c : Decode(s))
    {
        if(c < 0x80 || (c >= 0xA0 && c <= 0xFF)) { o += (char)(c); continue; }
        int k = -1;
        for(int i = 0; i < 32; i++) if(hi[i] == c && c != 0) k = i;
        if(k >= 0) o += (char)(0x80 + k);
        else if(c == 0x2212) o += '-';
        else if(c == 0x00B2 || c == 0x00B3) o += (char)(c);
        else o += '?';
    }
    return o;
}

// a path of a file from UTF-8 (Windows: wide characters, so any name works)
inline std::filesystem::path U8Path(const std::string & s)
{
#if defined(_WIN32)
    std::vector<char32_t> v = Decode(s);
    std::wstring w;
    for(char32_t c : v)
    {
        if(c < 0x10000) w += (wchar_t)(c);
        else { c -= 0x10000; w += (wchar_t)(0xD800 + (c >> 10)); w += (wchar_t)(0xDC00 + (c & 0x3FF)); }
    }
    return std::filesystem::path(w);
#else
    return std::filesystem::path(s);
#endif
}

// the UTF-8 text of a path (u8string is a string of char8_t since C++20)
inline std::string PathText(const std::filesystem::path & p)
{
    auto u = p.u8string();
    return std::string(u.begin(),u.end());
}

} // namespace fhutf8

#endif // FHUNICODE_H
