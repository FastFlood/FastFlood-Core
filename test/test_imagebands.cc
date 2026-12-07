#include <gtest/gtest.h>
#include "test_helpers.h"
#include "algorithms/rasteralgorithms/derivatives.h"
#include "algorithms/rasteralgorithms/distancefield.h"
#include "visualization/fhimagefilters.h"
#include "visualization/fhtiletools.h"
#include "io/datasetio.h"

// the tools of all the bands of an image (ApplyToBands) and the structure of data files (DataStructure)
TEST(ImageBandsSuite, ApplyToBandsAndDataStructure)
{
    FHTestInit();
    RegisterDefaultDataTypes();
    FHRegisterImageFilterTools();
    FHRegisterTileTools();
    for(int b = 0; b < 3; b++)
    {
        GeoMapf * m = new GeoMapf(MaskedRaster<float>(40,50,40.0,0.0,1.0,-1.0),"","");
        for(int r = 0; r < 40; r++) for(int c = 0; c < 50; c++) m->data[r][c] = (float)(((r / 10 + c / 10) % 2) * 200 + b * 20);
        auto it = GetDataCatalog().Add<GeoMapf>(m,"img band " + std::to_string(b + 1));
        it->SetMeta("image","img"); it->SetMeta("band",std::to_string(b + 1)); it->SetMeta("range","0 255");
    }
    const ToolInfo * t = GetToolRegistry().Find("ApplyToBands");
    ASSERT_NE(t,nullptr);
    ToolContext ctx;
    ctx.args.Set("tool",std::string("GaussianBlur"));
    ctx.args.Set("image",std::string("img"));
    ctx.args.Set("args",std::string("sigma=3"));
    t->ApplyDefaults(ctx.args);
    ASSERT_TRUE(t->run(ctx)) << ctx.error;
    auto outs = ctx.Outputs();
    ASSERT_EQ(outs.size(),3u);
    for(size_t i = 0; i < 3; i++)
    {
        EXPECT_EQ(outs[i]->GetMeta("image",""),"GaussianBlur of img");
        EXPECT_EQ(outs[i]->GetMeta("band",""),std::to_string(i + 1));
        EXPECT_EQ(outs[i]->GetMeta("range",""),"0 255");
        GeoMapf * o = outs[i]->As<GeoMapf>();
        ASSERT_NE(o,nullptr);
        //(blurred: an edge cell between 0 and 200 is in between)
        float v = o->data[5][9];
        EXPECT_GT(v,(float)(i * 20) + 1.0f);
        EXPECT_LT(v,200.0f + i * 20 - 1.0f);
    }
    const ToolInfo * d = GetToolRegistry().Find("DataStructure");
    ASSERT_NE(d,nullptr);
    ToolContext c2;
    c2.args.Set("file",std::string(FH_TEST_DATA_DIR) + "/examples/data/roads.geojson");
    ASSERT_TRUE(d->run(c2)) << c2.error;
    EXPECT_NE(c2.result_text.find("traffic"),std::string::npos);
}
