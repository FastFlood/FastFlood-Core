#include <gtest/gtest.h>
#include "geospatial/geoprojection.h"

TEST(GeoProjectionSuite, DefaultConstructorValid) {
    GeoProjection proj;
    EXPECT_TRUE(proj.IsValid());
}

TEST(GeoProjectionSuite, EPSGCreation) {
    GeoProjection proj = GeoProjection::GetFromEPSG(4326);
    EXPECT_TRUE(proj.IsValid());
    EXPECT_EQ(proj.GetEPSG(), 4326);
    EXPECT_FALSE(proj.IsGeneric());
}

TEST(GeoProjectionSuite, GenericCreation) {
    GeoProjection proj = GeoProjection::GetGeneric();
    EXPECT_TRUE(proj.IsValid());
    EXPECT_TRUE(proj.IsGeneric());
    EXPECT_EQ(proj.GetUnitName(), "(-)");
    EXPECT_DOUBLE_EQ(proj.GetUnitMultiplier(), 1.0);
}

TEST(GeoProjectionSuite, WGS84UTMCreation) {
    GeoProjection proj = GeoProjection::GetFromWGS84UTM(31, true); // UTM Zone 31N
    EXPECT_TRUE(proj.IsValid());
    EXPECT_TRUE(proj.IsProjected());
}
