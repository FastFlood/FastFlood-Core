#include <gtest/gtest.h>
#include "test_helpers.h"
#include "app/fs_cli/fs_mainclifunc.h"

// the fastslide command line program (fsmainclifunc, the same function as fastslide.exe): the options and runs without a
// key

namespace
{
int RunProgram(const std::vector<std::string> & args)
{
    FHTestInit();
    std::vector<std::string> a = {"fastslide"};
    a.insert(a.end(),args.begin(),args.end());
    return FHTestRunCLI(fsmainclifunc,a);
}
}

TEST(FastslideCLISuite, Help)
{
    EXPECT_EQ(RunProgram({"-help"}),0);
}

// an option the program does not know is reported and skipped (as the programs always did with a key: scripts that
// pass an option of another program keep working)
TEST(FastslideCLISuite, UnknownOptionIsSkipped)
{
    EXPECT_EQ(RunProgram({"-this_option_does_not_exist","-help"}),0);
}

// a run as on the command line: the automatic setup with the downloads of the data (FF_CLI_KEY; skipped without it)
TEST(FastslideCLISuite, OnlineAutoHazard)
{
    FH_TEST_NEEDS_CLI_KEY(key);
    std::string dir = FHTestDir("fastslide_online");
    std::vector<std::string> a = {"-key",key,"-autohazard"};
    for(const std::string & c : FHTestOnlineArea()) a.push_back(c);
    std::vector<std::string> rest = {"all","50","low","-fosout",dir + "/fos.tif"};
    a.insert(a.end(),rest.begin(),rest.end());
    ASSERT_EQ(RunProgram(a),0) << ff_error;
    EXPECT_TRUE(FHTestOutputOk(dir + "/fos.tif"));
}
