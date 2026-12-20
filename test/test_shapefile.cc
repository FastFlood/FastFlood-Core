#include <gtest/gtest.h>
#include "geospatial/shape/shapefile.h"
#include "geospatial/map/algorithms.h"
#include "web/gendownload.h"

TEST(ShapeFileSuite, BasicSetup) {
    ShapeFile sf;
    EXPECT_EQ(sf.GetLayerCount(), 0);
    EXPECT_EQ(sf.GetFeatureCount(), 0);
    EXPECT_EQ(sf.GetShapeCount(), 0);
}

TEST(ShapeFileSuite, AddLayer) {
    ShapeFile sf;
    ShapeLayer* layer = new ShapeLayer();
    layer->SetName("TestLayer");
    sf.AddLayer(layer);

    EXPECT_EQ(sf.GetLayerCount(), 1);
    EXPECT_EQ(sf.GetLayer(0)->GetName(), "TestLayer");
    
    // sf.Destroy() is needed to clean up layers correctly unless handled by smart pointers/destructor
    sf.Destroy(); 
}

// the vector tiles of a download that could not be read are nullptr: merging leaves them out (in the browser such a
// pointer was followed: wasm reads address 0 without a crash, and the run hung on what it found there)
TEST(ShapeFileSuite, MergeOfTilesSkipsTilesNotRead) {
    ShapeFile tile;
    ShapeLayer* layer = new ShapeLayer();
    layer->SetName("waterways");
    tile.AddLayer(layer);

    ShapeFile * merged = MergePMTiles({nullptr, &tile, nullptr});
    ASSERT_NE(merged, nullptr);
    EXPECT_EQ(merged->GetLayerCount(), 1);
    merged->Destroy();
    delete merged;

    ShapeFile * none = MergePMTiles({nullptr, nullptr});
    ASSERT_NE(none, nullptr);
    EXPECT_EQ(none->GetLayerCount(), 0);
    delete none;

    tile.Destroy();
}
