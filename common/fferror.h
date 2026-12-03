#ifndef FFERROR_H
#define FFERROR_H

#include <string>
#include <iostream>
#include "sstream"
#include <functional>

inline std::string ff_error = "";
inline bool g_doprint_debug = false;
inline std::function<void(std::string)> g_script_printfunc;


inline void FF_DEBUG(std::string x)
{
    if(g_doprint_debug)
    {
        std::cout << x << std::endl;
    }
}
inline void FF_INFO(std::string x)
{
    std::cout << x << std::endl;
}
inline void FF_SINFO(std::string x)
{
    std::cout << x << std::endl;
}
inline void FF_SERROR(std::string x)
{
    std::cout << x << std::endl;
    ff_error = x;
}


inline void FF_ERROR(std::string x)
{
    std::cout << x << std::endl;
    ff_error = x;
}

namespace FF {

    // A stream-like struct that mimics FF::cout.
    struct Cout {
        std::ostringstream buffer;

        // Generic template for << operator.
        template <typename T>
        Cout& operator<<(const T& data) {
            buffer << data;
            return *this;
        }

        // Overload for function pointers (e.g., std::endl).
        Cout& operator<<(std::ostream& (*manip)(std::ostream&)) {
            // Check if the manipulator is std::endl.
            if (manip == static_cast<std::ostream& (*)(std::ostream&)>(std::endl)) {
                FF_DEBUG(buffer.str());
                buffer.str("");   // Clear the buffer.
                buffer.clear();   // Reset any error flags.
            } else {
                // Allow other manipulators to work on the buffer.
                buffer << manip;
            }
            return *this;
        }
    };
    struct CoutSE {
        std::ostringstream buffer;

        // Generic template for << operator.
        template <typename T>
        CoutSE& operator<<(const T& data) {
            buffer << data;
            return *this;
        }

        // Overload for function pointers (e.g., std::endl).
        CoutSE& operator<<(std::ostream& (*manip)(std::ostream&)) {
            // Check if the manipulator is std::endl.
            if (manip == static_cast<std::ostream& (*)(std::ostream&)>(std::endl)) {
                FF_SERROR(buffer.str());
                buffer.str("");   // Clear the buffer.
                buffer.clear();   // Reset any error flags.
            } else {
                // Allow other manipulators to work on the buffer.
                buffer << manip;
            }
            return *this;
        }
    };
    struct CoutE {
        std::ostringstream buffer;

        // Generic template for << operator.
        template <typename T>
        CoutE& operator<<(const T& data) {
            buffer << data;
            return *this;
        }

        // Overload for function pointers (e.g., std::endl).
        CoutE& operator<<(std::ostream& (*manip)(std::ostream&)) {
            // Check if the manipulator is std::endl.
            if (manip == static_cast<std::ostream& (*)(std::ostream&)>(std::endl)) {
                FF_ERROR(buffer.str());
                buffer.str("");   // Clear the buffer.
                buffer.clear();   // Reset any error flags.
            } else {
                // Allow other manipulators to work on the buffer.
                buffer << manip;
            }
            return *this;
        }
    };

    struct CoutI {
        std::ostringstream buffer;

        // Generic template for << operator.
        template <typename T>
        CoutI& operator<<(const T& data) {
            buffer << data;
            return *this;
        }

        // Overload for function pointers (e.g., std::endl).
        CoutI& operator<<(std::ostream& (*manip)(std::ostream&)) {
            // Check if the manipulator is std::endl.
            if (manip == static_cast<std::ostream& (*)(std::ostream&)>(std::endl)) {
                FF_INFO(buffer.str());
                buffer.str("");   // Clear the buffer.
                buffer.clear();   // Reset any error flags.
            } else {
                // Allow other manipulators to work on the buffer.
                buffer << manip;
            }
            return *this;
        }
    };

    // Global static instance that acts like FF::cout.
    static Cout cout;
    static CoutE coutE;
    static CoutI coutI;


    static CoutSE coutSE;
}

#endif // FFERROR_H
