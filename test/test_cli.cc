#include <gtest/gtest.h>
#include "common/fferror.h"
#include "util/cl/clargparser.h"

TEST(CliArgParserSuite, DefaultValuesFromArgv) {
    ArgParser parser;
    parser.AddOption("sim", "Run simulation", 0, {}, {}, false);
    parser.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                     {"Gradient", "Distance"}, false, false, {"0.15", "300"});

    // Case 1: -bath specified with NO arguments, followed by -sim
    const char* argv1[] = {"app", "-bath", "-sim"};
    EXPECT_EQ(parser.Parse(3, argv1), 0);
    EXPECT_TRUE(parser.IsArgSet("bath"));
    EXPECT_TRUE(parser.IsArgSet("sim"));
    EXPECT_EQ(parser.GetValue("bath", 0), "0.15");
    EXPECT_EQ(parser.GetValue("bath", 1), "300");
    EXPECT_DOUBLE_EQ(parser.GetValueD("bath", 0), 0.15);
    EXPECT_DOUBLE_EQ(parser.GetValueD("bath", 1), 300.0);

    // Case 2: -bath at the end of argv with NO arguments
    ArgParser parser2;
    parser2.AddOption("sim", "Run simulation", 0, {}, {}, false);
    parser2.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                      {"Gradient", "Distance"}, false, false, {"0.15", "300"});
    const char* argv2[] = {"app", "-sim", "-bath"};
    EXPECT_EQ(parser2.Parse(3, argv2), 0);
    EXPECT_TRUE(parser2.IsArgSet("bath"));
    EXPECT_TRUE(parser2.IsArgSet("sim"));
    EXPECT_EQ(parser2.GetValue("bath", 0), "0.15");
    EXPECT_EQ(parser2.GetValue("bath", 1), "300");

    // Case 3: -bath with 1 explicit argument (partial default)
    ArgParser parser3;
    parser3.AddOption("sim", "Run simulation", 0, {}, {}, false);
    parser3.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                      {"Gradient", "Distance"}, false, false, {"0.15", "300"});
    const char* argv3[] = {"app", "-bath", "0.25", "-sim"};
    EXPECT_EQ(parser3.Parse(4, argv3), 0);
    EXPECT_TRUE(parser3.IsArgSet("bath"));
    EXPECT_TRUE(parser3.IsArgSet("sim"));
    EXPECT_EQ(parser3.GetValue("bath", 0), "0.25");
    EXPECT_EQ(parser3.GetValue("bath", 1), "300");
    EXPECT_DOUBLE_EQ(parser3.GetValueD("bath", 0), 0.25);
    EXPECT_DOUBLE_EQ(parser3.GetValueD("bath", 1), 300.0);

    // Case 4: -bath with 2 explicit arguments
    ArgParser parser4;
    parser4.AddOption("sim", "Run simulation", 0, {}, {}, false);
    parser4.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                      {"Gradient", "Distance"}, false, false, {"0.15", "300"});
    const char* argv4[] = {"app", "-bath", "0.20", "500", "-sim"};
    EXPECT_EQ(parser4.Parse(5, argv4), 0);
    EXPECT_TRUE(parser4.IsArgSet("bath"));
    EXPECT_TRUE(parser4.IsArgSet("sim"));
    EXPECT_EQ(parser4.GetValue("bath", 0), "0.20");
    EXPECT_EQ(parser4.GetValue("bath", 1), "500");
    EXPECT_DOUBLE_EQ(parser4.GetValueD("bath", 0), 0.20);
    EXPECT_DOUBLE_EQ(parser4.GetValueD("bath", 1), 500.0);

    // Case 5: -bath NOT specified
    ArgParser parser5;
    parser5.AddOption("sim", "Run simulation", 0, {}, {}, false);
    parser5.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                      {"Gradient", "Distance"}, false, false, {"0.15", "300"});
    const char* argv5[] = {"app", "-sim"};
    EXPECT_EQ(parser5.Parse(2, argv5), 0);
    EXPECT_FALSE(parser5.IsArgSet("bath"));
    EXPECT_TRUE(parser5.IsArgSet("sim"));
}

TEST(CliArgParserSuite, DefaultValuesFromVector) {
    ArgParser parser;
    parser.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                     {"Gradient", "Distance"}, false, {"0.15", "300"});

    // Case 1: Empty args
    EXPECT_EQ(parser.Parse("-bath", {}), 0);
    EXPECT_TRUE(parser.IsArgSet("bath"));
    EXPECT_EQ(parser.GetValue("bath", 0), "0.15");
    EXPECT_EQ(parser.GetValue("bath", 1), "300");

    // Case 2: Partial args
    ArgParser parser2;
    parser2.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                      {"Gradient", "Distance"}, false, {"0.15", "300"});
    EXPECT_EQ(parser2.Parse("-bath", {"0.40"}), 0);
    EXPECT_TRUE(parser2.IsArgSet("bath"));
    EXPECT_EQ(parser2.GetValue("bath", 0), "0.40");
    EXPECT_EQ(parser2.GetValue("bath", 1), "300");

    // Case 3: Full args
    ArgParser parser3;
    parser3.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                      {"Gradient", "Distance"}, false, {"0.15", "300"});
    EXPECT_EQ(parser3.Parse("-bath", {"0.40", "800"}), 0);
    EXPECT_TRUE(parser3.IsArgSet("bath"));
    EXPECT_EQ(parser3.GetValue("bath", 0), "0.40");
    EXPECT_EQ(parser3.GetValue("bath", 1), "800");
}

TEST(CliArgParserSuite, MissingArgsWithoutDefaultsFails) {
    ArgParser parser;
    parser.AddOption("dem", "Elevation map", 1, {"STRING"}, {"File path"}, false);

    // Missing argument followed by next option
    const char* argv[] = {"app", "-dem", "-sim"};
    EXPECT_EQ(parser.Parse(3, argv), -1);

    // Missing argument at end
    const char* argv2[] = {"app", "-dem"};
    EXPECT_EQ(parser.Parse(2, argv2), -1);

    // Missing argument vector parse
    EXPECT_EQ(parser.Parse("-dem", {}), -1);
}

TEST(CliArgParserSuite, DefaultHelpersAndReset) {
    ArgParser parser;
    parser.AddOption("bath", "Bathymetry estimation", 2, {"DOUBLE", "DOUBLE"},
                     {"Gradient", "Distance"}, false, {"0.15", "300"});
    parser.AddOption("sim", "Simulation", 0, {}, {}, false);

    EXPECT_TRUE(parser.HasDefaultValues("bath"));
    EXPECT_FALSE(parser.HasDefaultValues("sim"));
    std::vector<std::string> defs = parser.GetDefaultValues("bath");
    ASSERT_EQ(defs.size(), 2);
    EXPECT_EQ(defs[0], "0.15");
    EXPECT_EQ(defs[1], "300");

    // Parse explicit
    EXPECT_EQ(parser.Parse("-bath", {"0.8", "999"}), 0);
    EXPECT_TRUE(parser.IsArgSet("bath"));
    EXPECT_EQ(parser.GetValue("bath", 0), "0.8");
    EXPECT_EQ(parser.GetValue("bath", 1), "999");

    // RemoveArg restores defaults
    parser.RemoveArg("bath");
    EXPECT_FALSE(parser.IsArgSet("bath"));
    EXPECT_EQ(parser.GetValue("bath", 0), "0.15");
    EXPECT_EQ(parser.GetValue("bath", 1), "300");
}
