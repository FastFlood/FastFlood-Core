// Links to scenarios of fastflood.org (common/registry/scenariolink.h): what they open, and what they refuse. A link
// comes from elsewhere (a browser, the clipboard, the command line), so only the id of a shared scenario or the
// scenario itself is taken from it, never an address to fetch.

#include <gtest/gtest.h>
#include "common/registry/scenariolink.h"
#include "common/registry/simhistory.h"
#include <algorithm>

using fhlink::Parse;
using Kind = fhlink::Parsed::Kind;

TEST(ScenarioLink, LinksOfTheWebsite)
{
    fhlink::Parsed p = Parse("https://global.fastflood.org/fastslide?modelid=AbC_12-3");
    EXPECT_EQ(p.kind, Kind::ShareId);
    EXPECT_EQ(p.id, "AbC_12-3");
    EXPECT_EQ(p.route, "/fastslide");
    p = Parse("  https://www.fastflood.org/?x=1&modelid=xyz789#map  ");
    EXPECT_EQ(p.kind, Kind::ShareId);
    EXPECT_EQ(p.id, "xyz789");
    p = Parse("https://global.fastflood.org/?modeljson=%7B%22rain%22%3A30%7D");
    EXPECT_EQ(p.kind, Kind::ModelJson);
    EXPECT_EQ(p.json, "{\"rain\":30}");
}

TEST(ScenarioLink, LinksOfTheProgramAndIds)
{
    EXPECT_EQ(Parse("fasthazard://open?modelid=abc123").id, "abc123");
    EXPECT_EQ(Parse("FastHazard://open/abc123").id, "abc123");
    EXPECT_EQ(Parse("abc123").kind, Kind::ShareId);
    EXPECT_EQ(fhlink::AppUrl("abc123"), "fasthazard://open?modelid=abc123");
    EXPECT_EQ(fhlink::WebUrl("/fastslide", "abc123"), "https://global.fastflood.org/fastslide?modelid=abc123");
    EXPECT_EQ(fhlink::ApiUrl("abc123"), "https://shareapi.fastflood.org/get/abc123");
}

TEST(ScenarioLink, RefusesOtherSitesAndOddIds)
{
    EXPECT_FALSE(Parse("https://evil.example/?modelid=abc123").Ok());
    EXPECT_FALSE(Parse("https://fastflood.org.evil.example/?modelid=abc123").Ok());
    EXPECT_FALSE(Parse("https://fastflood.org@evil.example/?modelid=abc123").Ok());
    EXPECT_FALSE(Parse("https://notfastflood.org/?modelid=abc123").Ok());
    EXPECT_FALSE(Parse("https://global.fastflood.org/?modelid=../../admin").Ok());
    EXPECT_FALSE(Parse("https://global.fastflood.org/?modelid=a%2Fb").Ok());
    EXPECT_FALSE(Parse("fasthazard://open?modelid=a b").Ok());
    EXPECT_FALSE(Parse("file:///etc/passwd").Ok());
    EXPECT_FALSE(Parse("").Ok());
    EXPECT_TRUE(fhlink::ApiUrl("../x").empty());
    // a word pasted on the map is not a link: only addresses and fasthazard: open something
    EXPECT_FALSE(fhlink::IsLink("Rotterdam"));
    EXPECT_TRUE(fhlink::IsLink("https://global.fastflood.org/?modelid=abc123"));
}

// the user's own data in a request of the website (an uploaded file, a signed link to one, a custom source): named, so
// that the program says these inputs do not come along; drawn inputs and the global data do
TEST(ScenarioLink, OwnDataOfTheWebsiteIsNamed)
{
    nlohmann::json jb = nlohmann::json::parse(R"({
        "autohazard": {"bbox": [5.0, 52.0, 5.1, 52.1], "processes": "flashflood"},
        "dem": {"type": "url", "url": "https://bucket.example/u/dem.tif?X-Amz-Signature=abc"},
        "barriers": {"type": "geojson", "geojson": {"type": "FeatureCollection", "features": []}},
        "culverts": "userfile::my_culverts.geojson",
        "landuse": {"source": "custom", "file": "lu.tif"},
        "rain": true,
        "adaptations": [{"type": "geojson", "geojson": {}}, {"type": "url", "url": "https://x"}]
    })");
    std::vector<std::string> own = SimulationHistoryManager::OwnDataInputs(jb);
    std::sort(own.begin(),own.end());
    EXPECT_EQ(own,(std::vector<std::string>{"adaptations","culverts","dem","landuse"}));
    EXPECT_TRUE(SimulationHistoryManager::OwnDataInputs(nlohmann::json::parse(R"({"autohazard":{"bbox":[1,2,3,4]},"rain":true})")).empty());
    EXPECT_TRUE(SimulationHistoryManager::OwnDataInputs(nlohmann::json::array()).empty());

    // a shared scenario of the share service: its entry names them
    nlohmann::json share = {{"ff_share",2},{"hazard_type","flood"},{"title","t"},{"json_body",jb}};
    SharedSimEntry e;
    std::string err;
    ASSERT_TRUE(SimulationHistoryManager::EntryFromShare(share,fhlink::Parse("AbC123"),e,err)) << err;
    EXPECT_EQ(e.own_data.size(),4u);
}
