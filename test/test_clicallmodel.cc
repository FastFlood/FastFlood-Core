#include <gtest/gtest.h>
#include "test_fastflood_cli.h"
#include "app/clicallmodel.h"

TEST(CliCallModelSuite, BasicConfig) {
    FFInputs inputs;
    inputs.sim = false;
    inputs.do_calibrate = false;
    inputs.do_refine = false;
    
    // Test that a disabled setup appropriately skips processing and returns success
    EXPECT_EQ(CLIRunModel(inputs), 0);
}
