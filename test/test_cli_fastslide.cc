#include <gtest/gtest.h>
#include "test_helpers.h"
#include "app/fs_cli/fs_mainclifunc.h"

// the fastslide command line program (fsmainclifunc, the same function as fastslide.exe): the options and the licence
// check (the program once compiled its main without it: the switch of FF_HAS_AUTH before the slide headers)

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

TEST(FastslideCLISuite, UnknownOptionFails)
{
    EXPECT_LT(RunProgram({"-this_option_does_not_exist"}),0);
}

TEST(FastslideCLISuite, LicenceIsRequired)
{
    std::string dir = FHTestDir("fastslide_licence");
    std::unique_ptr<GeoMapf> dem(FHTestValley(40,60,10.0,true));
    std::string f = FHTestWrite(dem.get(),dir,"dem.tif");
    EXPECT_LT(RunProgram({"-dem",f,"-sim"}),0);
}
