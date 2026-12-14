// The data token of a key (util/keytoken.h): made with the salt in official builds, exchanged at the authentication
// service otherwise. The exchange itself needs the network and is not tested here.
#include "util/keytoken.h"
#include "util/auth.h"
#include <gtest/gtest.h>

TEST(KeyToken, EmptyKeyHasNoToken)
{
    EXPECT_EQ(FHKeyDataToken(""),"");
    EXPECT_EQ(FHDataToken(""),"");
}

TEST(KeyToken, SaltedHashIsSha256OfSaltAndKey)
{
    EXPECT_EQ(FHSaltedKeyToken("",""),"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(FHSaltedKeyToken("ab","c"),FHSaltedKeyToken("","abc"));
    EXPECT_EQ(FHSaltedKeyToken("","abc"),sha256("abc"));
}

TEST(KeyToken, KeysOnlyGoOverHttps)
{
    for(const std::string & u : FHKeyExchangeUrls())
    {
        EXPECT_EQ(u.rfind("https://",0),0u) << u;
    }
}
