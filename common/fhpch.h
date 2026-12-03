// The precompiled header of the large targets (the interface and the tests, CMake option FH_PCH): the standard library
// and the large headers that most of their files include, compiled once instead of in every file. It is included
// before each file of those targets by the build, so it holds no settings of its own.
#ifndef FHPCH_H
#define FHPCH_H

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#if __has_include("json/json.hpp")
#include "json/json.hpp"
#endif
#if __has_include("imgui.h")
#include "imgui.h"
#endif
#if defined(FH_TEST_BUILD) && __has_include(<gtest/gtest.h>)
#include <gtest/gtest.h>
#endif

#endif // FHPCH_H
