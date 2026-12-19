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

// an offline run on synthetic data: the stability and the runout on a valley with steep sides (60 x 80 cells of 10 m),
// heavy rain on a thin, weak soil
std::vector<std::string> OfflineArgs(const std::string & dir)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(60,80,10.0,true));
    std::string d = FHTestWrite(dem.get(),dir,"dem.tif");
    return {"-dem",d,"-rain","100","-coh","2","-ifa","25","-soildepth","2","-sim_stability","-sim_runout",
            "-fosout",dir + "/fos.tif","-hmaxout",dir + "/hmax.tif"};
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
    ASSERT_EQ(RunProgram(a),0) << FFLastError();
    EXPECT_TRUE(FHTestOutputOk(dir + "/fos.tif"));
}

TEST(FastslideCLISuite, OfflineRun)
{
    std::string dir = FHTestDir("fastslide_run");
    FHTestOffline() = true;
    int r = RunProgram(OfflineArgs(dir));
    FHTestOffline() = false;
    ASSERT_EQ(r,0) << FFLastError();
    EXPECT_TRUE(FHTestOutputOk(dir + "/fos.tif"));
}

// inside FastHazard, two runs at the same time (common/ffrun.h): the same outputs as a run alone, each in its own folder,
// and all their output in their own logs
TEST(FastslideCLISuite, InAppParallelRuns)
{
    FHTestOffline() = true;
    ::testing::AssertionResult r = FHTestInAppParallel(fsmainclifunc,"fastslide",OfflineArgs);
    FHTestOffline() = false;
    EXPECT_TRUE(r);
}
