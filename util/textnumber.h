#ifndef TEXTNUMBER_H
#define TEXTNUMBER_H

/*
 * Numbers from text without exceptions: as std::stod and std::stoi read them (leading white space, the number at the
 * start, the rest ignored), but false instead of an exception when there is no number or it does not fit. For the
 * many places that try a number and keep a default otherwise (options, attributes, settings).
 */

#include <string>
#include <cstdlib>
#include <cerrno>
#include <limits>
#include <type_traits>

// a number at the start of s into out (out unchanged and false when there is none, or it does not fit in T)
template<typename T>
inline bool TryParseNumber(const std::string & s, T & out)
{
    const char * b = s.c_str();
    char * e = nullptr;
    errno = 0;
    if constexpr(std::is_floating_point_v<T>)
    {
        double v = std::strtod(b,&e);
        if(e == b || errno == ERANGE) return false;
        if(v > (double)(std::numeric_limits<T>::max()) || v < -(double)(std::numeric_limits<T>::max())) return false;
        out = (T)(v);
    }else
    {
        long long v = std::strtoll(b,&e,10);
        if(e == b || errno == ERANGE) return false;
        if(v > (long long)(std::numeric_limits<T>::max()) || v < (long long)(std::numeric_limits<T>::lowest())) return false;
        out = (T)(v);
    }
    return true;
}

// as TryParseNumber, but the whole of s must be the number (white space around it allowed): "12" yes, "12m" no
template<typename T>
inline bool TryParseWholeNumber(const std::string & s, T & out)
{
    size_t e = s.find_last_not_of(" \t\r\n");
    if(e == std::string::npos) return false;
    std::string t = s.substr(0,e + 1);
    const char * b = t.c_str();
    char * end = nullptr;
    errno = 0;
    std::strtod(b,&end);
    if(end == b || *end != 0) return false;
    return TryParseNumber(t,out);
}

// the number of s, or def
template<typename T>
inline T NumberOr(const std::string & s, T def)
{
    T v = def;
    return TryParseNumber(s,v)? v : def;
}

#endif // TEXTNUMBER_H
