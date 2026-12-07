#include <gtest/gtest.h>
#include "model/fastmodeldata/fastmodeldata.h"
#include "test_helpers.h"
#include "model/fastmodeldata/fastmodelclimate.h"
#include "model/fastmodeldata/fastmodelheat.h"
#include "model/fastmodeldata/fastmodelwind.h"
#include "model/fastmodeldata/fastmodelhail.h"
#include "model/fastmodeldata/fastmodeldrought.h"

TEST(FastModelDataSuite, BasicSetup) {
    EXPECT_TRUE(true);
}

// the shared helpers of the data of the hazard models (model/fastmodeldata), without the network: the reading of the
// climate options, the urls of the COG proxy and the area of a map in longitude and latitude

TEST(ModelDataSuite, ScenarioQuantileAndYear)
{
    std::string name, label;
    EXPECT_EQ(ParseClimateScenarioIndex("SSP5-8.5",&name,&label),3);
    EXPECT_EQ(name,"ssp585");
    EXPECT_FALSE(label.empty());
    EXPECT_EQ(ParseClimateScenarioIndex("ssp126"),0);
    EXPECT_EQ(ParseClimateScenarioIndex("ssp1_2.4"),0);
    EXPECT_EQ(ParseClimateScenarioIndex("370"),2);
    EXPECT_EQ(ParseClimateScenarioIndex("something"),1);
    EXPECT_EQ(ParseClimateQuantileIndex("q85"),2);
    EXPECT_EQ(ParseClimateQuantileIndex("15"),0);
    EXPECT_EQ(ParseClimateQuantileIndex(""),1);
    EXPECT_DOUBLE_EQ(ParseClimateTargetYear("2041-2060"),2050.0);
    EXPECT_DOUBLE_EQ(ParseClimateTargetYear("2075"),2075.0);
    EXPECT_DOUBLE_EQ(ParseClimateTargetYear("ssp245_2063"),2063.0);
    EXPECT_DOUBLE_EQ(ParseClimateTargetYear("1900"),2080.0);
    EXPECT_DOUBLE_EQ(ParseClimateTargetYear("none"),2080.0);
    //(the hazards: the same as the shared functions)
    EXPECT_EQ(ParseHeatScenarioIndex("ssp370"),ParseClimateScenarioIndex("ssp370"));
    EXPECT_EQ(ParseHailQuantileIndex("q15"),0);
    EXPECT_EQ(ParseDroughtScenarioIndex("ssp585"),3);
    EXPECT_DOUBLE_EQ(ParseWindTargetYear("2081-2100"),2090.0);
    EXPECT_DOUBLE_EQ(ParseHailTargetYear("2081-2100"),2100.0);
}

TEST(ModelDataSuite, CogUrls)
{
    EXPECT_EQ(FFCogUrl(g_cog_base_url,"","a/b.tif",""),"https://cogdata.fastflood.workers.dev/?path=a/b.tif");
    EXPECT_EQ(FFCogUrl(g_cog_base_url,"","a/b.tif","T"),"https://cogdata.fastflood.workers.dev/?path=a/b.tif&token=T");
    EXPECT_EQ(FFCogUrl(g_cog_base_url,"https://my.server","x.tif","T"),"https://my.server/?path=x.tif&token=T");
    EXPECT_EQ(FFCogUrl(g_cog_base_url,"https://my.server/get?a=1","x.tif",""),"https://my.server/get?a=1&path=x.tif");
    EXPECT_EQ(FFCogUrl(g_cog_base_url,"https://my.server/files/","x.tif","T"),"https://my.server/files/x.tif?token=T");
}

TEST(ModelDataSuite, LngLatBoxOfAMap)
{
    //(a map in longitude and latitude: its corners; one in Dutch RD: around the Netherlands)
    GeoMapf ll(MaskedRaster<float>(2,2,52.5,5.0,0.25,-0.25),GeoProjection::GetFromEPSG(4326).GetWKT(),"");
    FFLngLatBox b = MapLngLatBox(ll,0.1);
    EXPECT_NEAR(b.min_lng,5.125,0.2);
    EXPECT_NEAR(b.max_lat,52.375,0.2);
    EXPECT_LT(b.min_lng,b.max_lng);
    EXPECT_LT(b.min_lat,b.max_lat);
    std::unique_ptr<GeoMapf> rd(FHTestValley(20,20,10.0,true));
    FFLngLatBox r = MapLngLatBox(*rd,0.1);
    EXPECT_GT(r.min_lng,3.0);
    EXPECT_LT(r.max_lng,8.0);
    EXPECT_GT(r.min_lat,50.0);
    EXPECT_LT(r.max_lat,54.0);
}
