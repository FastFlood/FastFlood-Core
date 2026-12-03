#include <gtest/gtest.h>
#include "test_fastflood_cli.h"
#include "app/climodelinputs.h"

TEST(CliModelInputsSuite, BasicCreationAndCopy) {
    FFInputs inputs;
    inputs.ff_input_token = "TEST_TOKEN";
    inputs.mult_runoff = 2.5;

    FFInputs inputs_copy = inputs;
    EXPECT_EQ(inputs_copy.ff_input_token, "TEST_TOKEN");
    EXPECT_DOUBLE_EQ(inputs_copy.mult_runoff, 2.5);
}
