#include <gtest/gtest.h>
#include "visualization/fhcompare.h"

// the expressions of the live difference of two maps (visualization/fhcompare.h) and the statistics of the view

TEST(CompareSuite, ExpressionsEvaluate)
{
    struct Case { const char * e; double a, b, v; };
    const Case cases[] = {
        {"B - A",2,3,1}, {"(B - A) / abs(A) * 100",2,3,50}, {"A > 0.3 && B < 0.3",0.5,0.1,1}, {"A > 0.3 && B < 0.3",0.1,0.1,0},
        {"max(A, B)",2,3,3}, {"A > 1 ? B : -A",2,3,3}, {"clamp(B, 0, 1) + log10(100)",2,3,3}, {"-2^2",0,0,-4},
        {"!(A < B)",2,3,0}, {"A >= 1 || B != 2",0,2,0}, {"pow(A, 2) + sqrt(B)",2,4,6}};
    for(const Case & c : cases)
    {
        FHExpr x;
        std::string err;
        ASSERT_TRUE(x.Parse(c.e,err)) << c.e << ": " << err;
        EXPECT_NEAR(x.Eval(c.a,c.b),c.v,1e-9) << c.e;
        EXPECT_FALSE(x.GLSL().empty());
    }
}

TEST(CompareSuite, InvalidExpressionsAreRefused)
{
    for(const char * e : {"B -","foo(A)","A +* B","(A","min(A)","system(A)","A; B"})
    {
        FHExpr x;
        std::string err;
        EXPECT_FALSE(x.Parse(e,err)) << e;
        EXPECT_FALSE(err.empty());
    }
}

TEST(CompareSuite, GLSLHasOnlyTheTree)
{
    //(nothing of the text goes into the shader: names that are not A, B or the functions are refused)
    FHExpr x;
    std::string err;
    ASSERT_TRUE(x.Parse("abs(B - A) > 0.5 ? 1 : 0",err));
    std::string g = x.GLSL();
    EXPECT_NE(g.find("abs((b - a))"),std::string::npos);
    std::string fs = FHCompareDiffShader(&x);
    EXPECT_EQ(fs.find("//FHEXPR"),std::string::npos);
}

TEST(CompareSuite, CategoriesAndStatistics)
{
    //(water depths: dry, newly wet, no longer wet, deeper, shallower, the same; no value counts as dry)
    const float NV = -1e30f;
    std::vector<float> a = {NV,NV,0.5f,0.5f,0.5f,0.5f};
    std::vector<float> b = {NV,0.4f,NV,0.9f,0.2f,0.51f};
    FHCompareState st;
    st.diff = FHCMPD_CATEGORIES;
    st.wet = 0.05f;
    st.hide = 0.02f;
    FHCompareComputeStats(a.data(),b.data(),a.size(),st,nullptr);
    ASSERT_TRUE(st.stats.valid);
    EXPECT_EQ(st.stats.cat[0],1u);
    EXPECT_EQ(st.stats.cat[1],1u);
    EXPECT_EQ(st.stats.cat[2],1u);
    EXPECT_EQ(st.stats.cat[3],1u);
    EXPECT_EQ(st.stats.cat[4],1u);
    //(the difference without no data as 0: only the cells with both values)
    FHCompareState sd;
    sd.diff = FHCMPD_DIFF;
    FHCompareComputeStats(a.data(),b.data(),a.size(),sd,nullptr);
    EXPECT_EQ(sd.stats.n,3u);
    EXPECT_NEAR(sd.stats.max_up,0.4,1e-6);
    EXPECT_NEAR(sd.stats.max_down,-0.3,1e-6);
}
