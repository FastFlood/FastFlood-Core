// unit tests of the web services (visualization/fhwebservices.h): the parsers of WMS, WMTS, WFS and ArcGIS REST answers,
// and the discovery of a local capabilities file (no network is needed)
#include <gtest/gtest.h>
#include "test_helpers.h"
#include <fstream>
#include "../visualization/fhwebservices.h"

namespace
{

const char * kWMS = R"(<?xml version="1.0" encoding="UTF-8"?>
<WMS_Capabilities version="1.3.0" xmlns="http://www.opengis.net/wms" xmlns:xlink="http://www.w3.org/1999/xlink">
 <Service><Name>WMS</Name><Title>Example</Title></Service>
 <Capability>
  <Request><GetMap><Format>image/png</Format>
   <DCPType><HTTP><Get><OnlineResource xlink:href="https://example.org/wms?map=x"/></Get></HTTP></DCPType></GetMap></Request>
  <Layer><Title>Root</Title>
   <Layer><Name>elevation</Name><Title>Elevation</Title><Abstract>Heights</Abstract></Layer>
   <Layer><Title>Group</Title><Layer><Name>roads</Name><Title>Roads</Title></Layer></Layer>
  </Layer>
 </Capability>
</WMS_Capabilities>)";

const char * kWMTS = R"(<?xml version="1.0"?>
<Capabilities xmlns="http://www.opengis.net/wmts/1.0" xmlns:ows="http://www.opengis.net/ows/1.1" version="1.0.0">
 <Contents>
  <Layer><ows:Title>True color</ows:Title><ows:Identifier>TrueColor</ows:Identifier>
   <Style isDefault="true"><ows:Identifier>default</ows:Identifier></Style>
   <Format>image/jpeg</Format>
   <Dimension><ows:Identifier>Time</ows:Identifier><Default>2024-01-01</Default></Dimension>
   <TileMatrixSetLink><TileMatrixSet>GoogleMapsCompatible_Level9</TileMatrixSet></TileMatrixSetLink>
   <ResourceURL format="image/jpeg" resourceType="tile" template="https://tiles.example.org/{Time}/{TileMatrixSet}/{TileMatrix}/{TileRow}/{TileCol}.jpg"/>
  </Layer>
  <Layer><ows:Title>Polar</ows:Title><ows:Identifier>Polar</ows:Identifier>
   <TileMatrixSetLink><TileMatrixSet>Arctic</TileMatrixSet></TileMatrixSetLink>
  </Layer>
  <TileMatrixSet><ows:Identifier>GoogleMapsCompatible_Level9</ows:Identifier><ows:SupportedCRS>urn:ogc:def:crs:EPSG::3857</ows:SupportedCRS>
   <TileMatrix><ows:Identifier>0</ows:Identifier></TileMatrix><TileMatrix><ows:Identifier>1</ows:Identifier></TileMatrix></TileMatrixSet>
  <TileMatrixSet><ows:Identifier>Arctic</ows:Identifier><ows:SupportedCRS>urn:ogc:def:crs:EPSG::3413</ows:SupportedCRS></TileMatrixSet>
 </Contents>
</Capabilities>)";

const char * kWFS = R"(<?xml version="1.0"?>
<wfs:WFS_Capabilities xmlns:wfs="http://www.opengis.net/wfs/2.0" version="2.0.0">
 <FeatureTypeList><FeatureType><Name>ns:buildings</Name><Title>Buildings</Title></FeatureType></FeatureTypeList>
</wfs:WFS_Capabilities>)";

}

TEST(WebServices, WMS)
{
    std::vector<FHServiceLayer> l;
    std::string err;
    ASSERT_TRUE(FHParseWMS(kWMS,"https://example.org/wms",l,err)) << err;
    ASSERT_EQ(l.size(),2u);
    EXPECT_EQ(l[0].name,"elevation");
    EXPECT_EQ(l[1].title,"Roads");
    EXPECT_NE(l[0].url.find("https://example.org/wms?map=x&SERVICE=WMS&VERSION=1.3.0"),std::string::npos) << l[0].url;
    EXPECT_NE(l[0].url.find("CRS=EPSG:3857&BBOX={bbox-epsg-3857}"),std::string::npos);
}

TEST(WebServices, WMTS)
{
    std::vector<FHServiceLayer> l;
    std::string err;
    ASSERT_TRUE(FHParseWMTS(kWMTS,"https://example.org/wmts/WMTSCapabilities.xml",l,err)) << err;
    ASSERT_EQ(l.size(),1u);          //(the polar layer has no web mercator set)
    EXPECT_EQ(l[0].url,"https://tiles.example.org/2024-01-01/GoogleMapsCompatible_Level9/{z}/{y}/{x}.jpg");
}

TEST(WebServices, WFS)
{
    std::vector<FHServiceLayer> l;
    std::string err;
    ASSERT_TRUE(FHParseWFS(kWFS,"https://example.org/wfs?service=WFS",l,err)) << err;
    ASSERT_EQ(l.size(),1u);
    EXPECT_EQ(l[0].kind,"features");
    EXPECT_EQ(l[0].url,"WFS:https://example.org/wfs");
}

TEST(WebServices, ArcGIS)
{
    std::vector<FHServiceLayer> l;
    std::string err;
    //(the services directory)
    ASSERT_TRUE(FHParseArcGIS(R"({"folders":["Elevation"],"services":[{"name":"World_Imagery","type":"MapServer"},{"name":"Geocode","type":"GeocodeServer"}]})",
                              "https://server/arcgis/rest/services",l,err)) << err;
    ASSERT_EQ(l.size(),2u);
    EXPECT_EQ(l[1].url,"https://server/arcgis/rest/services/World_Imagery/MapServer");
    //(a tiled map service)
    l.clear();
    ASSERT_TRUE(FHParseArcGIS(R"({"mapName":"Imagery","tileInfo":{"spatialReference":{"wkid":102100,"latestWkid":3857}},"layers":[{"id":0,"name":"World"}]})",
                              "https://server/arcgis/rest/services/World_Imagery/MapServer?f=pjson",l,err)) << err;
    ASSERT_GE(l.size(),2u);
    EXPECT_EQ(l[0].url,"https://server/arcgis/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}");
    EXPECT_EQ(l[1].kind,"features");
    //(a feature service)
    l.clear();
    ASSERT_TRUE(FHParseArcGIS(R"({"layers":[{"id":0,"name":"Points","geometryType":"esriGeometryPoint"},{"id":1,"name":"Group","subLayerIds":[2]}]})",
                              "https://server/arcgis/rest/services/X/FeatureServer",l,err)) << err;
    ASSERT_EQ(l.size(),1u);
    EXPECT_EQ(l[0].url,"https://server/arcgis/rest/services/X/FeatureServer/0");
}

TEST(WebServices, DiscoverLocalFile)
{
    std::string file = FHTestDir("webservices") + "/caps.xml";
    {
        std::ofstream f(file,std::ios::binary);
        f << kWMTS;
    }
    std::vector<FHServiceLayer> l;
    std::string err;
    ASSERT_TRUE(FHDiscoverService(file,l,err)) << err;
    EXPECT_EQ(l.size(),1u);
}

TEST(WebServices, OtherCoordinateSystems)
{
    const char * wms = R"(<?xml version="1.0"?>
<WMS_Capabilities version="1.3.0" xmlns="http://www.opengis.net/wms" xmlns:xlink="http://www.w3.org/1999/xlink">
 <Capability><Request><GetMap><DCPType><HTTP><Get><OnlineResource xlink:href="https://nl.example/wms?"/></Get></HTTP></DCPType></GetMap></Request>
  <Layer><Title>Root</Title><CRS>EPSG:28992</CRS><CRS>EPSG:4326</CRS>
   <Layer><Name>dtm</Name><Title>Elevation</Title></Layer>
  </Layer>
 </Capability>
</WMS_Capabilities>)";
    std::vector<FHServiceLayer> l;
    std::string err;
    ASSERT_TRUE(FHParseWMS(wms,"https://nl.example/wms",l,err)) << err;
    ASSERT_EQ(l.size(),1u);
    EXPECT_EQ(l[0].crs,"EPSG:4326");
    EXPECT_EQ(l[0].url.rfind("fhservice:",0),0u);
    nlohmann::json j = nlohmann::json::parse(l[0].url.substr(10));
    EXPECT_EQ(j["kind"],"wms");
    EXPECT_TRUE(j["axis_latlon"].get<bool>());
    EXPECT_NE(j["getmap"].get<std::string>().find("CRS=EPSG:4326&BBOX={bbox}&WIDTH={width}"),std::string::npos);

    const char * wmts = R"(<?xml version="1.0"?>
<Capabilities xmlns="http://www.opengis.net/wmts/1.0" xmlns:ows="http://www.opengis.net/ows/1.1" version="1.0.0">
 <Contents>
  <Layer><ows:Title>Map</ows:Title><ows:Identifier>brt</ows:Identifier>
   <TileMatrixSetLink><TileMatrixSet>EPSG:28992</TileMatrixSet></TileMatrixSetLink>
   <ResourceURL format="image/png" resourceType="tile" template="https://nl.example/wmts/brt/{TileMatrixSet}/{TileMatrix}/{TileCol}/{TileRow}.png"/>
  </Layer>
  <TileMatrixSet><ows:Identifier>EPSG:28992</ows:Identifier><ows:SupportedCRS>urn:ogc:def:crs:EPSG::28992</ows:SupportedCRS>
   <TileMatrix><ows:Identifier>00</ows:Identifier><ScaleDenominator>12288000</ScaleDenominator><TopLeftCorner>-285401.92 903401.92</TopLeftCorner>
    <TileWidth>256</TileWidth><TileHeight>256</TileHeight><MatrixWidth>1</MatrixWidth><MatrixHeight>1</MatrixHeight></TileMatrix>
  </TileMatrixSet>
 </Contents>
</Capabilities>)";
    l.clear();
    ASSERT_TRUE(FHParseWMTS(wmts,"https://nl.example/wmts",l,err)) << err;
    ASSERT_EQ(l.size(),1u);
    EXPECT_EQ(l[0].crs,"EPSG:28992");
    nlohmann::json w = nlohmann::json::parse(l[0].url.substr(10));
    EXPECT_EQ(w["kind"],"wmts");
    EXPECT_EQ(w["matrices"][0]["x0"].get<double>(),-285401.92);
    EXPECT_NE(w["template"].get<std::string>().find("{TileMatrix}"),std::string::npos);
}

TEST(WebServices, UrlParam)
{
    EXPECT_EQ(FHUrlParam("https://a/b?x=1&request=old","REQUEST","GetCapabilities"),"https://a/b?x=1&REQUEST=GetCapabilities");
    EXPECT_EQ(FHServiceBase("https://a/b/MapServer/?f=json"),"https://a/b/MapServer");
}
