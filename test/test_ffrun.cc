#include <chrono>
#include <future>
#include <gtest/gtest.h>
#include "test_helpers.h"
#include "common/defines.h"
#include "common/registry/clitools.h"

#include <atomic>
#include <filesystem>
#include <thread>

// the run of a model inside a program (common/ffrun.h): its output, folder and stop are its own, also on the threads
// that do its work; the series it reports; the loops of the thread pool from any thread

namespace
{
struct Lines
{
    std::mutex m;
    std::vector<std::string> v;
    void Add(const std::string & l) { std::lock_guard<std::mutex> lock(m); v.push_back(l); }
};
}

TEST(FFRunSuite, OutputGoesToTheRunAlsoFromThePool)
{
    Lines lines;
    FFRunContext run;
    run.print = [&lines](const std::string & l) { lines.Add(l); };
    std::ostringstream leaked;
    std::streambuf * out = std::cout.rdbuf(leaked.rdbuf());
    {
        FFRunScope scope(run);
        FF::coutI << "on the thread of the run" << std::endl;
        GetTPool().parallel_for(0,64,[](int i) { if(i % 16 == 0) FF::coutI << "a task " << i << std::endl; });
        FFRunThread([]() { FF_INFO("a thread of the run"); }).join();
    }
    FF::coutI << "after the run" << std::endl;
    std::cout.rdbuf(out);
    EXPECT_EQ(lines.v.size(),(size_t)(6));
    EXPECT_EQ(leaked.str(),"after the run\n");
}

TEST(FFRunSuite, TwoRunsKeepTheirOwnOutput)
{
    Lines a, b;
    auto work = [](Lines & lines, const char * name)
    {
        FFRunContext run;
        run.print = [&lines](const std::string & l) { lines.Add(l); };
        FFRunScope scope(run);
        for(int k = 0; k < 50; k++)
        {
            GetTPool().parallel_for(0,8,[name](int i) { FF::coutI << name << " " << i << std::endl; });
        }
    };
    std::thread ta([&]() { work(a,"a"); }), tb([&]() { work(b,"b"); });
    ta.join();
    tb.join();
    ASSERT_EQ(a.v.size(),(size_t)(400));
    ASSERT_EQ(b.v.size(),(size_t)(400));
    for(const std::string & l : a.v) EXPECT_EQ(l[0],'a');
    for(const std::string & l : b.v) EXPECT_EQ(l[0],'b');
}

// a loop of the pool from a thread that did not make the pool is done when it returns (it used to return at once)
TEST(FFRunSuite, ParallelForWaitsOnAnyThread)
{
    std::thread t([]()
    {
        for(int k = 0; k < 20; k++)
        {
            std::vector<int> v(1000,0);
            GetTPool().parallel_for(0,1000,[&v](int i) { v[i] = i; });
            for(int i = 0; i < 1000; i++) ASSERT_EQ(v[i],i);
        }
    });
    t.join();
}

// a pool that ends with tasks still queued (a parallel_for leaves the tasks of the ranges its caller did itself): its
// destructor returns, the workers do not wait for tasks that will never run
TEST(FFRunSuite, PoolEndsWithTasksQueued)
{
    for(int k = 0; k < 20; k++)
    {
        auto ended = std::make_shared<std::promise<void>>();
        std::future<void> done = ended->get_future();
        std::thread([ended]()
        {
            {
                quickpool::ThreadPool pool(2);
                for(int i = 0; i < 200; i++) pool.push([]() { std::this_thread::sleep_for(std::chrono::microseconds(50)); });
                std::thread t([&pool]()
                {
                    std::vector<int> v(1000,0);
                    pool.parallel_for(0,1000,[&v](int i) { v[i] = i; });
                });
                t.join();
            }
            ended->set_value();
        }).detach();
        ASSERT_EQ(done.wait_for(std::chrono::seconds(20)),std::future_status::ready) << "the pool did not end (round " << k << ")";
    }
}

TEST(FFRunSuite, StopAndFolder)
{
    EXPECT_FALSE(FFRunStopped());
    EXPECT_EQ(FFRunPath("sx.tif"),"sx.tif");
    std::atomic<bool> asked{false};
    FFRunContext run;
    run.folder = "/runs/one";
    run.stop_asked = [&asked]() { return asked.load(); };
    FFRunScope scope(run);
    EXPECT_FALSE(FFRunStopped());
    asked = true;
    EXPECT_TRUE(FFRunStopped());
    EXPECT_EQ(std::filesystem::path(FFRunPath("sx.tif")),std::filesystem::path("/runs/one") / "sx.tif");
    EXPECT_EQ(FFRunPath("/abs/sx.tif"),"/abs/sx.tif");
}

TEST(FFRunSuite, SeriesLinesAreReadBack)
{
    std::string line = FFSeriesLine("Water balance",{{"Time (h)",0.5},{"Outflow (m3/s)",12.25},{"Balance error (%)",-0.01}});
    std::string name;
    std::vector<std::pair<std::string,double>> v;
    ASSERT_TRUE(CLIParseSeriesLine(line,name,v));
    EXPECT_EQ(name,"Water balance");
    ASSERT_EQ(v.size(),(size_t)(3));
    EXPECT_EQ(v[1].first,"Outflow (m3/s)");
    EXPECT_DOUBLE_EQ(v[1].second,12.25);
    EXPECT_DOUBLE_EQ(v[2].second,-0.01);
    EXPECT_FALSE(CLIParseSeriesLine("progress: 50%",name,v));
}

TEST(FFRunSuite, LongSeriesStayLight)
{
    ToolContext ctx;
    for(int i = 0; i < 10000; i++) ctx.AddSeriesRow("Water balance",{{"Time (h)",i * 0.01},{"Outflow (m3/s)",(double)(i)}});
    std::vector<ToolSeries> s = ctx.Series();
    ASSERT_EQ(s.size(),(size_t)(1));
    EXPECT_LE(s[0].rows.size(),(size_t)(4000));
    EXPECT_GE(s[0].rows.size(),(size_t)(2000));
    EXPECT_DOUBLE_EQ(s[0].rows.back()[1],9999.0);
    EXPECT_EQ(ctx.SeriesRows(),(size_t)(10000));
}

// the files of a run inside the program are those of its folder, as for a program started there
TEST(FFRunSuite, ArgumentsInTheFolderOfTheRun)
{
    std::string dir = FHTestDir("ffrun_args");
    std::vector<std::string> a = CLIArgsInFolder({"-dem","dem.tif","-rain","50","-autohazard","4.5","52.1","all","-whout","out/wh.tif",
                                                  "-customurl","https://example.org/a.tif","-token","eyJ.abc.def"},dir);
    EXPECT_EQ(std::filesystem::path(a[1]),std::filesystem::path(dir) / "dem.tif");
    EXPECT_EQ(a[3],"50");
    EXPECT_EQ(a[5],"4.5");
    EXPECT_EQ(a[7],"all");
    EXPECT_EQ(std::filesystem::path(a[9]),std::filesystem::path(dir) / "out/wh.tif");
    EXPECT_EQ(a[11],"https://example.org/a.tif");
    EXPECT_EQ(a[13],"eyJ.abc.def");
}
