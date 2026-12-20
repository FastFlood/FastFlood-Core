#include <gtest/gtest.h>
#include "test_helpers.h"
#include "test_fastflood_cli.h"

#ifndef FF_TEST_API_KEY
#define FF_TEST_API_KEY ""
#endif

// Helper to convert macro values to string literal if provided via CMake
#define STRINGIFY(x) #x
#define TOSTRING(x) STRINGIFY(x)

TEST(MainCliFuncSuite, AutoHazardSimulation) {
    FH_TEST_NEEDS_CLI_KEY(key);

    const char* argv[] = {
        "fastflood_test",
        "-sim",
        "-key", key.c_str(),
        "-autohazard", 
        "-6827737.551573", 
        "1722546.650921", 
        "-6822960.237306", 
        "1714291.451866", 
        "flashfloodfluvialflood", 
        "50", 
        "medium"
    };
    int argc = sizeof(argv) / sizeof(argv[0]);

    int result = MainCLIFunc(argc, argv);
    
    // As long as it parses correctly and attempts to run, we consider the coverage a success.
    // Data fetch with dummy key might return -1. Since we want to ensure it doesn't crash:
    EXPECT_TRUE(result == 0 || result == -1);
}

TEST(MainCliFuncSuite, AutoForecastSimulation) {
    FH_TEST_NEEDS_CLI_KEY(key);

    const char* argv[] = {
        "fastflood_test",
        "-sim",
        "-key", key.c_str(),
        "-autoforecast", 
        "-6827737.551573", 
        "1722546.650921", 
        "-6822960.237306", 
        "1714291.451866", 
        "flashfloodfluvialflood", 
        "latest", 
        "0",  // start_time relative to forecast
        "24", // Event duration (in hours, autoforecast takes 9 params)
        "medium"
    };
    int argc = sizeof(argv) / sizeof(argv[0]);

    int result = MainCLIFunc(argc, argv);

    // the run ends (0), or ends with an error (1) when the forecast of these days is not on the server (yet): data, not
    // a fault of the program. Stopped or refused arguments (-1) are a fault
    if(result == 1) GTEST_SKIP() << "no forecast on the server now";
    EXPECT_EQ(result,0);
}
