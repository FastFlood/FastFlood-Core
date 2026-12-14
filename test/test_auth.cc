#include <gtest/gtest.h>
#include "test_fastflood_cli.h"
#include "util/auth.h"

TEST(AuthSuite, SHA256Hashing) {
    std::string testString = "FastFloodTest";
    std::string hashed = sha256(testString);
    EXPECT_EQ(hashed.length(), 64);
    
    // Check known hash of an empty string
    std::string emptyString = "";
    std::string emptyHashed = sha256(emptyString);
    EXPECT_EQ(emptyHashed, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"); 
}

// an official build (FF_HAS_AUTH, the salt of FastFlood-Core-Private) makes the data token of a key itself: the
// salted hash, the same token the authentication service gives for that key
#if FF_HAS_AUTH
TEST(AuthSuite, OfficialBuildMakesTheKeyTokenItself) {
    ASSERT_FALSE(FHAuthTokenSalt().empty());
    EXPECT_EQ(FHDataToken("some-key"), FHSaltedKeyToken(FHAuthTokenSalt(), "some-key"));
    EXPECT_EQ(FHDataToken("some-key").length(), 64u);
}
#endif
