#ifndef STRINGUTIL_H
#define STRINGUTIL_H

#include <string>
#include <vector>
#include "cctype"
#include <sstream>
#include <algorithm>
#include <cctype>
#include <locale>
#include <math.h>
#include <filesystem>


#include <cctype>    // std::tolower
#include <algorithm> // std::equal

template <typename T>
std::vector<T> MergeLists(std::vector<std::vector<T>> listOfLists) {
    std::vector<T> result;

    // Reserve space to improve performance if we know total size
    size_t totalSize = 0;
    for (const auto& sublist : listOfLists) {
        totalSize += sublist.size();
    }
    result.reserve(totalSize);

    for (const auto& sublist : listOfLists) {
        result.insert(result.end(), sublist.begin(), sublist.end());
    }

    return result;
}


/*template <typename T>
std::vector<T> MergeLists(const std::vector<std::vector<T>>& listOfLists) {
    std::vector<T> result;

    // Reserve space to improve performance if we know total size
    size_t totalSize = 0;
    for (const auto& sublist : listOfLists) {
        totalSize += sublist.size();
    }
    result.reserve(totalSize);

    for (const auto& sublist : listOfLists) {
        result.insert(result.end(), sublist.begin(), sublist.end());
    }

    return result;
}*/

inline bool ichar_equals(char a, char b)
{
    return std::tolower(static_cast<unsigned char>(a)) ==
           std::tolower(static_cast<unsigned char>(b));
}

inline bool iequals(const std::string& a, const std::string& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), ichar_equals);
}

inline std::string decToHexa(int n)
{
    // char array to store hexadecimal number
    char hexaDeciNum[2];

    // counter for hexadecimal number array
    int i = 0;
    while (n != 0) {

        // temporary variable to store remainder
        int temp = 0;

        // storing remainder in temp variable.
        temp = n % 16;

        // check if temp < 10
        if (temp < 10) {
            hexaDeciNum[i] = temp + 48;
            i++;
        }
        else {
            hexaDeciNum[i] = temp + 55;
            i++;
        }

        n = n / 16;
    }

    std::string hexCode = "";
    if (i == 2) {
        hexCode.push_back(hexaDeciNum[0]);
        hexCode.push_back(hexaDeciNum[1]);
    }
    else if (i == 1) {
        hexCode = "0";
        hexCode.push_back(hexaDeciNum[0]);
    }
    else if (i == 0)
        hexCode = "00";

    // Return the equivalent
    // hexadecimal color code
    return hexCode;
}


// trim from start (in place)
static inline void ltrim(std::string &s) {
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](unsigned char ch) {
        return !std::isspace(ch);
    }));
}

// trim from end (in place)
static inline void rtrim(std::string &s) {
    s.erase(std::find_if(s.rbegin(), s.rend(), [](unsigned char ch) {
        return !std::isspace(ch);
    }).base(), s.end());
}

// trim from both ends (in place)
static inline void trim(std::string &s) {
    rtrim(s);
    ltrim(s);
}
static inline std::string trimc(std::string s) {
    rtrim(s);
    ltrim(s);
    return s;
}
inline std::string string_replace(std::string input,std::string replace_word,std::string replace_by)
{

    // Find the first occurrence of the substring
    size_t pos = input.find(replace_word);

    // Iterate through the string and replace all
    // occurrences
    while (pos != std::string::npos) {
        // Replace the substring with the specified string
        input.replace(pos, replace_word.size(), replace_by);

        // Find the next occurrence of the substring
        pos = input.find(replace_word,
                         pos + replace_by.size());
    }

    return input;
}

template <typename T>
inline std::string to_string_with_precision(const T a_value, const int n = 6, bool scientific = false)
{
    std::ostringstream out;
    out.precision(n);
    if(scientific)
    {
          out << std::fixed;
    }
    out << std::fixed << a_value;
    return std::move(out).str();
}
template <typename T>
inline std::string to_string_scientific(T value) {
  std::stringstream out;
  out << std::fixed;
  out << value;
  return out.str();
}
template <typename T>
inline std::string to_string(const int a_value)
{
    std::ostringstream out;
    out << std::fixed << a_value;
    return std::move(out).str();
}
template <typename T>
inline std::string to_string(const float a_value)
{
    std::ostringstream out;
    out.precision(12);
    out << std::fixed << a_value;
    return std::move(out).str();
}

template <typename T>
inline std::string to_string(const double a_value)
{
    std::ostringstream out;
    out.precision(12);
    out << std::fixed << a_value;
    return std::move(out).str();
}
template <typename T>
inline std::string to_string(const long int a_value)
{
    std::ostringstream out;
    out << a_value;
    return std::move(out).str();
}
template <typename T>
inline std::string to_string(const uint32_t a_value)
{
    std::ostringstream out;
    out << a_value;
    return std::move(out).str();
}


//(where int64_t is long, the version for long above already covers it)
#if !(defined(__LP64__) || defined(_LP64))
template <typename T>
inline std::string to_string(const int64_t a_value)
{
    std::ostringstream out;
    out << a_value;
    return std::move(out).str();
}
#endif
template <typename T>
inline std::string to_string(const uint64_t a_value)
{
    std::ostringstream out;
    out << a_value;
    return std::move(out).str();
}
template <typename T>
inline std::string to_string(const bool x)
{
    return x? "1":"0";
}

template<typename T>
inline  int IndexOf(std::vector<T> v, T &s)
{
    for(int i = 0; i < v.size(); i++)
    {
        if(v[i] == s)
        {
            return i;
        }
    }
    return -1;
}
inline double StringToInt(std::string s, bool *ok = nullptr)
{
    int ret = 0.0;
    try
    {
        ret = std::stoi(s);
    }catch(...)
    {
        if(ok != nullptr)
        {
            *ok = false;
        }
        return 0.0;
    }
    if(ok != nullptr)
    {
        *ok = true;
    }
    return ret;
}

inline double StringToDouble(std::string s, bool *ok = nullptr)
{
    double ret = 0.0;
    try
    {
        ret = std::stod(s);
    }catch(...)
    {
        if(ok != nullptr)
        {
            *ok = false;
        }
        return 0.0;
    }
    if(ok != nullptr)
    {
        *ok = true;
    }
    return ret;
}

inline std::string tail(std::string const& source, size_t const length) {
  if (length >= source.size()) { return source; }
  return source.substr(source.size() - length);
} // tail

//this should caputer all variations of True, and 1/0 and numbers greater or equal then 0.5
inline bool StringToBool(std::string s)
{
    if(std::ranges::equal(s, "true", ichar_equals))
    {
        return true;
    }else if(StringToDouble(s) >= 0.5)
    {
        return true;
    }
    return false;
}

inline bool StringContainsAt(const std::string &text, int i, const std::string sep)
{
    if(text.size() <= i + sep.size())
    {
        return false;
    }
    for(int j = 0; j < sep.size(); j++)
    {
        if(text[i+j] != sep[j])
        {
            return false;
        }
    }

    return true;
}

//std::string stringsplit function
inline std::vector<std::string> string_split(const std::string& s, std::string seperator)
{
   std::vector<std::string> output;

    std::string::size_type prev_pos = 0, pos = 0;

    while((pos = s.find(seperator, pos)) != std::string::npos)
    {
        std::string substring( s.substr(prev_pos, pos-prev_pos) );

        output.push_back(substring);

        prev_pos = ++pos;
    }

    output.push_back(s.substr(prev_pos, pos-prev_pos)); // Last word

    return output;
}


//std::string stringsplit function
inline std::vector<std::string> string_split(const std::string& s, char seperator)
{
   std::vector<std::string> output;

    std::string::size_type prev_pos = 0, pos = 0;

    while((pos = s.find(seperator, pos)) != std::string::npos)
    {
        std::string substring( s.substr(prev_pos, pos-prev_pos) );

        output.push_back(substring);

        prev_pos = ++pos;
    }

    output.push_back(s.substr(prev_pos, pos-prev_pos)); // Last word

    return output;
}

inline bool is_number(const std::string& s)
{
    char* end = nullptr;
    double val = strtod(s.c_str(), &end);
    return end != s.c_str() && *end == '\0' && val != HUGE_VAL;
}

inline bool IsDigit(const char &c)
{
    return isdigit(c);
    /*std::string digits = "0123456789";
    for(int i = 0; i < digits.size(); i++)
    {
        if(c== digits[i])
        {
            return true;
        }
    }
    return false;*/
}

inline std::string GetFileNameSuffix(std::string name)
{
    std::filesystem::path f(name);
    return f.stem().string();

}

inline std::string GetFileNameBase(std::string name)
{
    std::filesystem::path f(name);
    return f.extension().string();
}
inline int BestIndexOfInt(int t, std::vector<std::string> list)
{
    size_t index_best = 0;

    bool found = false;
    int min_dif = 0;
    for(size_t i = 0; i < list.size(); i++)
    {
        if(found == false)
        {
            index_best =i;
            min_dif = std::abs(std::stoi(list[i]) - t);
            found = true;
        }else
        {
            int difn = std::abs(std::stoi(list[i]) - t);
            if(difn < min_dif)
            {
                index_best = i;
                min_dif = difn;
            }
        }
    }
    return index_best;
}
inline int IndexOf(std::string t, std::vector<std::string> list)
{
    for(int i = 0; i < list.size(); i++)
    {
        if(t == list[i])
        {
            return i;
        }
    }
    return -1;
}
/**
 * @brief Removes all occurrences of a substring from a given string.
 * * This function finds all non-overlapping occurrences of the substring `toRemove`
 * within the `source` string and removes them.
 * * @param source The original string from which to remove substrings.
 * @param toRemove The substring to be removed from the source string.
 * @return A new std::string with all occurrences of `toRemove` removed.
 */
inline std::string removeSubstrings(const std::string& source, const std::string& toRemove) {
    // If the string to remove is empty, return the original string to avoid an infinite loop.
    if (toRemove.empty()) {
        return source;
    }

    std::string result = source;
    size_t pos = std::string::npos;

    // Find the substring and erase it until it's no longer found
    while ((pos = result.find(toRemove)) != std::string::npos) {
        result.erase(pos, toRemove.length());
    }

    return result;
}


#endif // STRINGUTIL_H
