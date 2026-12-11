#include <gtest/gtest.h>
#include "geospatial/geoprojection.h"
#include "geospatial/projtools.h"
#include "util/platform/fhprojpaths.h"
#include "test_helpers.h"
#include <fstream>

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

// the size of an area in degrees does not depend on PROJ (without proj.db the transform did nothing: 3.5 km came out as
// 0 km2, then cells of 0 m and an assertion in the elevation download)
TEST(GeoProjectionSuite, DomainSizeInDegreesWithoutProj)
{
    double km2 = GetDomainSizeKMetersSquare(5.973223291089118,52.207241065763405,6.024511481964817,52.17580017463872);
    EXPECT_NEAR(km2,12.25,0.05);
    //(web mercator metres as they were)
    EXPECT_NEAR(GetDomainSizeKMetersSquare(0.0,2000.0,2000.0,0.0),4.0,1e-6);
}

// proj.db: only a database this PROJ can read is used (an old one of another program is skipped)
TEST(GeoProjectionSuite, ProjDatabaseThatCanBeRead)
{
    std::string dir = FHTestDir("proj_bad_db");
    {
        std::ofstream f(dir + "/proj.db",std::ios::binary);
        f << "not a database";
    }
    EXPECT_FALSE(FHProjFolderWorks(dir));
    EXPECT_FALSE(FHProjFolderWorks(dir + "/none"));
    FHProjSetupResult r = FHProjSetup(true);
    EXPECT_TRUE(r.ok) << r.message;
    if(!r.folder.empty()) EXPECT_TRUE(FHProjFolderWorks(r.folder));
    for(const std::string & c : FHProjCandidateFolders()) EXPECT_NE(c,dir);
    EXPECT_FALSE(GeoProjection::GetFromEPSG(4326).IsGeneric());
}
