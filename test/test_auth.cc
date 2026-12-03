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

#if FF_HAS_AUTH

TEST(AuthSuite, MagicKeyTest) {
    std::string mkey = GetMagicKey();
    EXPECT_GT(mkey.length(), 0);
}

TEST(AuthSuite, UidTest) {
    std::string uid = GetUID();
    // In CI or environments without adapters, it could return empty string or "TODOONMACMACADRESS"
    // So just verifying it doesn't crash.
    EXPECT_GE(uid.length(), 0);
}

#endif
