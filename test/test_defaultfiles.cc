// The files of the settings folder the program writes from its own copies (the catalog of models, the color scales),
// and the translations of the interface.

#include <algorithm>
#include <gtest/gtest.h>
#include "common/registry/defaultfiles_models.h"
#include "visualization/ui/fhgradients.h"
#include "visualization/ui/fhi18n.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>

TEST(DefaultFiles, ModelCatalogIsTheDataFile)
{
    // the copy in the program is data/models/catalog.json (tools/embed_defaults.py)
    std::ifstream f(std::string(FH_TEST_DATA_DIR) + "/models/catalog.json",std::ios::binary);
    ASSERT_TRUE(f.good());
    std::stringstream ss;
    ss << f.rdbuf();
    // (the same text, whatever the line ends of the checkout: git on Windows can check the file out with CRLF)
    auto lf = [](std::string t) { t.erase(std::remove(t.begin(),t.end(),'\r'),t.end()); return t; };
    EXPECT_EQ(lf(ss.str()),lf(FHDefaultModelCatalog()));
    nlohmann::json j = nlohmann::json::parse(FHDefaultModelCatalog(),nullptr,false);
    ASSERT_FALSE(j.is_discarded());
    EXPECT_GT(j["models"].size(),5u);
}

TEST(DefaultFiles, ColorScalesAreWrittenEditedAndRestored)
{
    //(a file of the test, not the one of the user)
    FHGradientsFileOverride() = std::filesystem::path(FH_TEST_OUTPUT_DIR) / "colorscales_test.json";
    std::error_code ec;
    std::filesystem::remove(FHGradientsFile(),ec);
    FHGradientsStore() = FHGradientStore();
    const auto & all = FHGradients();
    ASSERT_EQ(all.size(),FHBuiltinGradients().size());
    EXPECT_TRUE(std::filesystem::exists(FHGradientsFile()));
    // a new scale and a changed one survive a reload
    FHGradientPreset p{"My depth",{0,0.5,2},{"#ffffff","#3399ff","#000066"},true,"m"};
    ASSERT_TRUE(FHSetGradient(p));
    FHGradientPreset w = *FHFindGradient("Water");
    w.colors[0] = "#123456";
    ASSERT_TRUE(FHSetGradient(w));
    ASSERT_TRUE(FHRemoveGradient("Spectral"));
    FHLoadGradients();
    ASSERT_NE(FHFindGradient("My depth"),nullptr);
    EXPECT_EQ(FHFindGradient("Water")->colors[0],"#123456");
    EXPECT_EQ(FHFindGradient("Spectral"),nullptr);              // removed, and not added back from the program
    // one back as in the program, then all
    ASSERT_TRUE(FHRestoreGradients("Water"));
    const FHGradientPreset * bw = nullptr;
    for(const FHGradientPreset & b : FHBuiltinGradients()) if(b.name == "Water") bw = &b;
    ASSERT_NE(bw,nullptr);
    EXPECT_EQ(FHFindGradient("Water")->colors[0],bw->colors[0]);
    ASSERT_TRUE(FHRestoreGradients());
    FHLoadGradients();
    EXPECT_EQ(FHGradients().size(),FHBuiltinGradients().size());
    EXPECT_NE(FHFindGradient("Spectral"),nullptr);
    // a broken file: the scales of the program, with the error said
    { std::ofstream o(FHGradientsFile()); o << "{ not json"; }
    FHLoadGradients();
    EXPECT_FALSE(FHGradientsStore().error.empty());
    EXPECT_EQ(FHGradients().size(),FHBuiltinGradients().size());
    std::filesystem::remove(FHGradientsFile(),ec);
    FHGradientsStore() = FHGradientStore();
    FHGradientsFileOverride().clear();
}

TEST(DefaultFiles, TranslationsOfLabels)
{
    std::string before = fhi18n::Current();
    fhi18n::Set("de",false);
    EXPECT_STREQ(fhi18n::Tr("Save"),"Speichern");
    EXPECT_STREQ(fhi18n::Tr("A text without a translation"),"A text without a translation");
    // an icon before the words and an id after them stay; a widget keeps the English as its id
    std::string icon = "\xee\x80\x80";
    EXPECT_EQ(fhi18n::Label(icon + "  Save##x"),icon + "  Speichern##x");
    EXPECT_EQ(fhi18n::Label("Save"),"Speichern###Save");
    EXPECT_EQ(fhi18n::Text("Save"),"Speichern");
    fhi18n::Set("ja",false);
    EXPECT_STRNE(fhi18n::Tr("Settings"),"Settings");
    fhi18n::Set(before.empty()? "en" : before,false);
}
