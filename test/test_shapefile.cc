#include <gtest/gtest.h>
#include "geospatial/shape/shapefile.h"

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
