#include <gtest/gtest.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "math/spline.h"

// the interpolation with splines of math/spline.h: every kind, end condition and function. The expected numbers are
// exact (hexadecimal floating point): the values of the implementation that math/spline.h replaced, so that these tests
// show that the results are the same to the last bit.

namespace
{

// a point and the value and the first three derivatives of the spline there
struct Expected
{
    double x, value, d1, d2, d3;
};

// the same double to the last bit (and NaN for NaN)
::testing::AssertionResult SameBits(double got, double want)
{
    uint64_t a = 0, b = 0;
    std::memcpy(&a,&got,sizeof(a));
    std::memcpy(&b,&want,sizeof(b));
    if(a == b || (std::isnan(got) && std::isnan(want)))
    {
        return ::testing::AssertionSuccess();
    }
    char t[128];
    std::snprintf(t,sizeof(t),"%a (%.17g) instead of %a (%.17g)",got,got,want,want);
    return ::testing::AssertionFailure() << t;
}

void ExpectSpline(const spline & s, const std::vector<Expected> & expected)
{
    for(const Expected & e : expected)
    {
        SCOPED_TRACE("x = " + std::to_string(e.x));
        EXPECT_TRUE(SameBits(s(e.x),e.value));
        EXPECT_TRUE(SameBits(s.deriv(1,e.x),e.d1));
        EXPECT_TRUE(SameBits(s.deriv(2,e.x),e.d2));
        EXPECT_TRUE(SameBits(s.deriv(3,e.x),e.d3));
        //(derivatives above the third are 0)
        EXPECT_TRUE(SameBits(s.deriv(4,e.x),0.0));
    }
}

// a spline goes through its points exactly
void ExpectThroughPoints(const spline & s, const std::vector<double> & x, const std::vector<double> & y)
{
    for(size_t i = 0; i < x.size(); i++)
    {
        EXPECT_TRUE(SameBits(s(x[i]),y[i]));
    }
}

} // namespace

// linear: straight pieces, beyond the points the line of the last piece (the end conditions do not apply)
TEST(SplineSuite, LinearInterpolation)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::linear,false,spline::first_deriv,5,spline::first_deriv,-5);
    const std::vector<Expected> expected = {
        {-0x1p+2, -0x1.cp+2, 0x1p+1, 0x0p+0, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.ae147ae147ae1p-1, 0x1p+1, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1p+1, 0x0p+0, 0x0p+0},
        {0x1p-2, 0x1.8p+0, 0x1p+1, 0x0p+0, 0x0p+0},
        {0x1p-1, 0x1p+1, 0x1p+1, 0x0p+0, 0x0p+0},
        {0x1p+0, 0x1.8p+1, -0x1.5555555555555p-1, 0x0p+0, 0x0p+0},
        {0x1.6p+0, 0x1.6p+1, -0x1.5555555555555p-1, 0x0p+0, 0x0p+0},
        {0x1.cp+0, 0x1.4p+1, -0x1.5555555555555p-1, 0x0p+0, 0x0p+0},
        {0x1.4p+1, 0x1p+1, 0x1p+0, 0x0p+0, 0x0p+0},
        {0x1.5p+1, 0x1.1p+1, 0x1p+0, 0x0p+0, 0x0p+0},
        {0x1.6p+1, 0x1.2p+1, 0x1p+0, 0x0p+0, 0x0p+0},
        {0x1.8p+1, 0x1.4p+1, -0x1.cp+0, 0x0p+0, 0x0p+0},
        {0x1.cp+1, 0x1.ap+0, -0x1.cp+0, 0x0p+0, 0x0p+0},
        {0x1p+2, 0x1.8p-1, -0x1.cp+0, 0x0p+0, 0x0p+0},
        {0x1.4p+2, -0x1p+0, 0x1.aaaaaaaaaaaabp+0, 0x0p+0, 0x0p+0},
        {0x1.7p+2, 0x1p-2, 0x1.aaaaaaaaaaaabp+0, 0x0p+0, 0x0p+0},
        {0x1.ap+2, 0x1.8p+0, 0x1.aaaaaaaaaaaabp+0, 0x0p+0, 0x0p+0},
        {0x1p+3, 0x1p+2, 0x1.aaaaaaaaaaaabp+0, 0x0p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.0888888888889p+2, 0x1.aaaaaaaaaaaabp+0, 0x0p+0, 0x0p+0},
        {0x1.8p+3, 0x1.5555555555556p+3, 0x1.aaaaaaaaaaaabp+0, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the classical cubic spline with natural ends (second derivative 0, the default)
TEST(SplineSuite, CubicNatural)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline,false,spline::second_deriv,0,spline::second_deriv,0);
    const std::vector<Expected> expected = {
        {-0x1p+2, -0x1.437672a07a44cp+3, 0x1.637672a07a44cp+1, 0x0p+0, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.8e407f28cea25p-1, 0x1.637672a07a44cp+1, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1.637672a07a44cp+1, 0x0p+0, -0x1.2a6357e16ece6p+2},
        {0x1p-2, 0x1.ae9f85bb39504p+0, 0x1.50d03d226357ep+1, -0x1.2a6357e16ece6p+0, -0x1.2a6357e16ece6p+2},
        {0x1p-1, 0x1.254c6afc2dd9cp+1, 0x1.18dd9ca81e912p+1, -0x1.2a6357e16ece6p+1, -0x1.2a6357e16ece6p+2},
        {0x1p+0, 0x1.8p+1, 0x1.c898d5f85bb36p-2, -0x1.2a6357e16ece6p+2, 0x1.96e61a525c8dp+2},
        {0x1.6p+0, 0x1.72983d226357ep+1, -0x1.b5fc2dd9ca821p-1, -0x1.239a1c051833p+1, 0x1.96e61a525c8dp+2},
        {0x1.cp+0, 0x1.3c2ece540f489p+1, -0x1.4340f4898d5fap+0, 0x1.b24ef715a6d8p-4, 0x1.96e61a525c8dp+2},
        {0x1.4p+1, 0x1p+1, 0x1.35bb39503d225p-1, 0x1.37f5cf9a1c053p+2, -0x1.3c3d226357e18p+4},
        {0x1.5p+1, 0x1.0dbadd9ca81e9p+1, 0x1.0f50e028c1979p+0, 0x1.33ae7cd0e028ep+1, -0x1.3c3d226357e18p+4},
        {0x1.6p+1, 0x1.2044752c93bdcp+1, 0x1.34b4db108ea5ap+0, -0x1.11d4b24ef714p-4, -0x1.3c3d226357e18p+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.249dee2b4db1p-1, -0x1.4084752c93bddp+2, 0x1.01e9131abf0b8p+2},
        {0x1.cp+1, 0x1.1f31abf0b7672p+1, -0x1.6dc569b6211d6p+0, -0x1.7f1fd73e68702p+1, 0x1.01e9131abf0b8p+2},
        {0x1p+2, 0x1.3d36c423a9648p+0, -0x1.35f85bb39503ep+1, -0x1.f4db108ea5928p-1, 0x1.01e9131abf0b8p+2},
        {0x1.4p+2, -0x1p+0, -0x1.628c1978feba1p+0, 0x1.869b6211d4b26p+1, -0x1.046796b68dcc4p+0},
        {0x1.7p+2, -0x1.4080f4898d5f9p+0, 0x1.3c3fae7cd0e02p-1, 0x1.24f4898d5f85cp+1, -0x1.046796b68dcc4p+0},
        {0x1.ap+2, -0x1.bb7672a07a44cp-3, 0x1.0628c1978febap+1, 0x1.869b6211d4b26p+0, -0x1.046796b68dcc4p+0},
        {0x1p+3, 0x1p+2, 0x1.98a3065e3fae8p+1, 0x0p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.105870e50cc99p+2, 0x1.98a3065e3fae8p+1, 0x0p+0, 0x0p+0},
        {0x1.8p+3, 0x1.0c51832f1fd74p+4, 0x1.98a3065e3fae8p+1, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the cubic spline with a given second derivative at both ends
TEST(SplineSuite, CubicSecondDerivativeEnds)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline,false,spline::second_deriv,1.5,spline::second_deriv,-2);
    const std::vector<Expected> expected = {
        {-0x1p+2, 0x1.d44c6afc2dd9cp+1, -0x1.d5131abf0b767p+1, 0x1.8p+0, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.a2cd2dd5188ecp-1, 0x1.1b90bc4b31fa3p+1, 0x1.8p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1.2aece540f4899p+1, 0x1.8p+0, -0x1.a0c6afc2dd9cbp+2},
        {0x1p-2, 0x1.9d1f0b7672a08p+0, 0x1.40e07a44c6afcp+1, -0x1.06357e16ece58p-3, -0x1.a0c6afc2dd9cbp+2},
        {0x1p-1, 0x1.1c18d5f85bb3ap+1, 0x1.22bb39503d226p+1, -0x1.c18d5f85bb396p+0, -0x1.a0c6afc2dd9cbp+2},
        {0x1p+0, 0x1.8p+1, 0x1.2898d5f85bb3bp-1, -0x1.40c6afc2dd9cbp+2, 0x1.ace8a66bd58bap+2},
        {0x1.6p+0, 0x1.763c7a44c6afcp+1, -0x1.a8785bb39503dp-1, -0x1.3fdee2b4db10ap+1, 0x1.ace8a66bd58bap+2},
        {0x1.cp+0, 0x1.3f7d9ca81e913p+1, -0x1.4b81e9131abf2p+0, 0x1.cf9a1c05182p-7, 0x1.ace8a66bd58bap+2},
        {0x1.4p+1, 0x1p+1, 0x1.337672a07a44ep-1, 0x1.429649dee2b4ep+2, -0x1.4a7a44c6afc2fp+4},
        {0x1.5p+1, 0x1.0dc9bb39503d2p+1, 0x1.11b715a6d8848p+0, 0x1.3ab24ef715a6dp+1, -0x1.4a7a44c6afc2fp+4},
        {0x1.6p+1, 0x1.207e3fae7cd0ep+1, 0x1.371460cbc7f5ep+0, -0x1.f8feb9f34384p-4, -0x1.4a7a44c6afc2fp+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.13e68701460d4p-1, -0x1.525e3fae7cd1p+2, 0x1.1fd226357e17p+2},
        {0x1.cp+1, 0x1.19e357e16ece6p+1, -0x1.8ae028c1978fep+0, -0x1.84ea59277b8bp+1, 0x1.1fd226357e17p+2},
        {0x1p+2, 0x1.251832f1fd73fp+0, -0x1.3ff0b7672a07bp+1, -0x1.9460cbc7f5dp-1, 0x1.1fd226357e17p+2},
        {0x1.4p+2, -0x1p+0, -0x1.0a6d884752c97p+0, 0x1.da8c1978feba1p+1, -0x1.e70810fb547cp+0},
        {0x1.7p+2, -0x1.be43d226357e4p-1, 0x1.346a59277b8adp+0, 0x1.23e9131abf0b9p+1, -0x1.e70810fb547cp+0},
        {0x1.ap+2, 0x1.1444c6afc2dd8p-1, 0x1.30a6d884752cap+1, 0x1.b51832f1fd744p-1, -0x1.e70810fb547cp+0},
        {0x1p+3, 0x1p+2, 0x1.8536c423a9651p+0, -0x1p+1, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.075feaefeb6d2p+2, 0x1.5c4101944d3c1p+0, -0x1p+1, 0x0p+0},
        {0x1.8p+3, -0x1.7ac93bdc569bp+2, -0x1.9eb24ef715a6cp+2, -0x1p+1, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the cubic spline with a given slope at both ends (and straight lines beyond them)
TEST(SplineSuite, CubicFirstDerivativeEnds)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline,false,spline::first_deriv,0.5,spline::first_deriv,-0.75);
    const std::vector<Expected> expected = {
        {-0x1p+2, -0x1p+0, 0x1p-1, 0x0p+0, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.eb851eb851eb8p-1, 0x1p-1, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1p-1, 0x1.edc5ee7783d2p+2, -0x1.c4a8e5b345bbp+3},
        {0x1p-2, 0x1.544a8e5b345bbp+0, 0x1.fc9bb50ab2634p+0, 0x1.0b717b9de0f48p+2, -0x1.c4a8e5b345bbp+3},
        {0x1p-1, 0x1.eb717b9de0f48p+0, 0x1.4b717b9de0f48p+1, 0x1.48e84621f0b8p-1, -0x1.c4a8e5b345bbp+3},
        {0x1p+0, 0x1.8p+1, 0x1.24742310f85cp+0, -0x1.9b8bdcef07a41p+2, 0x1.012c4305d14c8p+3},
        {0x1.6p+0, 0x1.8600a9dcc5d9ep+1, -0x1.686985449abe2p-1, -0x1.b555555555556p+1, 0x1.012c4305d14c8p+3},
        {0x1.cp+0, 0x1.4e8153b98bb3cp+1, -0x1.6b8bdcef07a4p+0, -0x1.9c978664db15p-2, 0x1.012c4305d14c8p+3},
        {0x1.4p+1, 0x1p+1, 0x1.1376a1564c67ep-1, 0x1.67f8ec226c416p+2, -0x1.6a8e5b345bbp+4},
        {0x1.5p+1, 0x1.0d49e47e6e81dp+1, 0x1.1065fb55d0deap+0, 0x1.65637d107cd2cp+1, -0x1.6a8e5b345bbp+4},
        {0x1.6p+1, 0x1.202956f11ef6fp+1, 0x1.3c6d0f33649d5p+0, -0x1.4ab788f7b75p-5, -0x1.6a8e5b345bbp+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.0920e50e8ead8p-1, -0x1.6d23ca464b1e9p+2, 0x1.49ff8476b5ed4p+2},
        {0x1.cp+1, 0x1.139b24ea86a2ap+1, -0x1.b0b75fc9f3efcp+0, -0x1.90481015e04fep+1, 0x1.49ff8476b5ed4p+2},
        {0x1p+2, 0x1.06488b9f2a627p+0, -0x1.4dffd6d23ca48p+1, -0x1.19222e7ca98a8p-1, 0x1.49ff8476b5ed4p+2},
        {0x1.4p+2, -0x1p+0, -0x1.292377eac467ap-1, 0x1.26db3ea720bcp+2, -0x1.8df7b06e3d2dcp+1},
        {0x1.7p+2, -0x1.6eb5ed2e15b72p-2, 0x1.00125660fecb4p+1, 0x1.233cb8fb9395bp+1, -0x1.8df7b06e3d2dcp+1},
        {0x1.ap+2, 0x1.90495983fb2cep+0, 0x1.6a92377eac46ap+1, -0x1.cf42d5c69328p-5, -0x1.8df7b06e3d2dcp+1},
        {0x1p+3, 0x1p+2, -0x1.7fffffffffffap-1, 0x0p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.f851eb851eb85p+1, -0x1.7fffffffffffap-1, 0x0p+0, 0x0p+0},
        {0x1.8p+3, 0x1.000000000000cp+0, -0x1.7fffffffffffap-1, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the cubic spline with a slope at the left end and a curvature at the right end
TEST(SplineSuite, CubicMixedEnds)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline,false,spline::first_deriv,-1,spline::second_deriv,0.5);
    const std::vector<Expected> expected = {
        {-0x1p+2, 0x1.4p+2, -0x1p+0, 0x0p+0, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.147ae147ae148p+0, -0x1p+0, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, -0x1p+0, 0x1.98ae6f71de15p+3, -0x1.4505a72acd1f8p+4},
        {0x1p-2, 0x1.18a0b4e559a3fp+0, 0x1.8eda0b4e559a4p+0, 0x1.ec5737b8ef0a8p+2, -0x1.4505a72acd1f8p+4},
        {0x1p-1, 0x1.ac5737b8ef0a8p+0, 0x1.6c5737b8ef0a8p+1, 0x1.4ea3211c43d6p+1, -0x1.4505a72acd1f8p+4},
        {0x1p+0, 0x1.8p+1, 0x1.9d46423887ac2p+0, -0x1.e2b9bdc77854p+2, 0x1.2014197bbce1cp+3},
        {0x1.6p+0, 0x1.93bbc29fe6286p+1, -0x1.298a183a2525cp-1, -0x1.0aaaaaaaaaaabp+2, 0x1.2014197bbce1cp+3},
        {0x1.cp+0, 0x1.5c77853fcc50dp+1, -0x1.82b9bdc77853ep+0, -0x1.94dcbc6ee80bp-1, 0x1.2014197bbce1cp+3},
        {0x1.4p+1, 0x1p+1, 0x1.b682d395668fcp-2, 0x1.7d828eabbe515p+2, -0x1.60b4e559a3efep+4},
        {0x1.5p+1, 0x1.0be4f245737b9p+1, 0x1.004b5f90044eap+0, 0x1.9a5037fdd8b2cp+1, -0x1.60b4e559a3efep+4},
        {0x1.6p+1, 0x1.1e33256ade59fp+1, 0x1.3ac8d0e445fd5p+0, 0x1.ccda9521a617p-2, -0x1.60b4e559a3efep+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.4e780f131ccd8p-1, -0x1.43e73c07898e7p+2, 0x1.fe48ae6f71de1p+1},
        {0x1.cp+1, 0x1.2376b682d3956p+1, -0x1.610044e9a83eap+0, -0x1.88aa20d75a2dep+1, 0x1.fe48ae6f71de1p+1},
        {0x1p+2, 0x1.4985c99fa13e9p+0, -0x1.350c1d1292fa8p+1, -0x1.130b933f427dap+0, 0x1.fe48ae6f71de1p+1},
        {0x1.4p+2, -0x1p+0, -0x1.7edb1ef4f6943p+0, 0x1.74c2e4cfd09f7p+1, -0x1.9bae866a6b7f4p-1},
        {0x1.7p+2, -0x1.5befd93c915cfp+0, 0x1.d992b56f2cf44p-2, 0x1.27922b9bdc779p+1, -0x1.9bae866a6b7f4p-1},
        {0x1.ap+2, -0x1.ad6d05a72acdap-2, 0x1.f7db63de9ed29p+0, 0x1.b4c2e4cfd09f7p+0, -0x1.9bae866a6b7f4p-1},
        {0x1p+3, 0x1p+2, 0x1.cfb6c7bd3da5p+1, 0x1p-1, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.12a6a546a5e57p+2, 0x1.d4d5800f292a2p+1, 0x1p-1, 0x0p+0},
        {0x1.8p+3, 0x1.67db63de9ed28p+4, 0x1.67db63de9ed28p+2, 0x1p-1, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the local cubic Hermite spline with natural ends
TEST(SplineSuite, HermiteNatural)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline_hermite,false,spline::second_deriv,0,spline::second_deriv,0);
    const std::vector<Expected> expected = {
        {-0x1p+2, -0x1.2444444444444p+3, 0x1.4444444444444p+1, 0x0p+0, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.983c131d5acb7p-1, 0x1.4444444444444p+1, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1.4444444444444p+1, 0x0p+0, -0x1.999999999999ap+1},
        {0x1p-2, 0x1.ap+0, 0x1.3777777777777p+1, -0x1.999999999999ap-1, -0x1.999999999999ap+1},
        {0x1p-1, 0x1.199999999999ap+1, 0x1.1111111111111p+1, -0x1.999999999999ap+0, -0x1.999999999999ap+1},
        {0x1p+0, 0x1.8p+1, 0x1.ddddddddddddep-1, -0x1.7bbbbbbbbbbbcp+2, 0x1.e666666666668p+2},
        {0x1.6p+0, 0x1.7ff3333333333p+1, -0x1.83bbbbbbbbbbap-1, -0x1.8aaaaaaaaaaaap+1, 0x1.e666666666668p+2},
        {0x1.cp+0, 0x1.4866666666666p+1, -0x1.6111111111111p+0, -0x1.dddddddddddcp-3, 0x1.e666666666668p+2},
        {0x1.4p+1, 0x1p+1, 0x1.2aaaaaaaaaaacp-1, 0x1.6222222222222p+2, -0x1.7333333333333p+4},
        {0x1.5p+1, 0x1.0de6666666666p+1, 0x1.18p+0, 0x1.5111111111111p+1, -0x1.7333333333333p+4},
        {0x1.6p+1, 0x1.2111111111111p+1, 0x1.3dddddddddddep+0, -0x1.111111111111p-2, -0x1.7333333333333p+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.ccccccccccccap-2, -0x1.7111111111111p+2, 0x1.5666666666666p+2},
        {0x1.cp+1, 0x1.0eccccccccccdp+1, -0x1.c3bbbbbbbbbbep+0, -0x1.8bbbbbbbbbbbcp+1, 0x1.5666666666666p+2},
        {0x1p+2, 0x1.eaaaaaaaaaaa8p-1, -0x1.5222222222223p+1, -0x1.aaaaaaaaaaabp-2, 0x1.5666666666666p+2},
        {0x1.4p+2, -0x1p+0, -0x1.8888888888888p-2, 0x1.0666666666667p+1, -0x1.5dddddddddddfp-1},
        {0x1.7p+2, -0x1.8499999999998p-1, 0x1.ec8888888888ap-1, 0x1.899999999999ap+0, -0x1.5dddddddddddfp-1},
        {0x1.ap+2, 0x1.6333333333334p-2, 0x1.ec44444444446p+0, 0x1.0666666666667p+0, -0x1.5dddddddddddfp-1},
        {0x1p+3, 0x1p+2, 0x1.5888888888888p+1, 0x0p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.0dc8057619f1p+2, 0x1.5888888888888p+1, 0x0p+0, 0x0p+0},
        {0x1.8p+3, 0x1.d888888888888p+3, 0x1.5888888888888p+1, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the Hermite spline with a given slope at both ends
TEST(SplineSuite, HermiteFirstDerivativeEnds)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline_hermite,false,spline::first_deriv,2,spline::first_deriv,0.25);
    const std::vector<Expected> expected = {
        {-0x1p+2, -0x1.cp+2, 0x1p+1, 0x0p+0, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.ae147ae147ae1p-1, 0x1p+1, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1p+1, 0x1.111111111111p+1, -0x1.9999999999998p+2},
        {0x1p-2, 0x1.8cccccccccccdp+0, 0x1.2aaaaaaaaaaaap+1, 0x1.111111111111p-1, -0x1.9999999999998p+2},
        {0x1p-1, 0x1.1111111111111p+1, 0x1.2222222222222p+1, -0x1.111111111111p+0, -0x1.9999999999998p+2},
        {0x1p+0, 0x1.8p+1, 0x1.ddddddddddddep-1, -0x1.7bbbbbbbbbbbcp+2, 0x1.e666666666668p+2},
        {0x1.6p+0, 0x1.7ff3333333333p+1, -0x1.83bbbbbbbbbbap-1, -0x1.8aaaaaaaaaaaap+1, 0x1.e666666666668p+2},
        {0x1.cp+0, 0x1.4866666666666p+1, -0x1.6111111111111p+0, -0x1.dddddddddddcp-3, 0x1.e666666666668p+2},
        {0x1.4p+1, 0x1p+1, 0x1.2aaaaaaaaaaacp-1, 0x1.6222222222222p+2, -0x1.7333333333333p+4},
        {0x1.5p+1, 0x1.0de6666666666p+1, 0x1.18p+0, 0x1.5111111111111p+1, -0x1.7333333333333p+4},
        {0x1.6p+1, 0x1.2111111111111p+1, 0x1.3dddddddddddep+0, -0x1.111111111111p-2, -0x1.7333333333333p+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.ccccccccccccap-2, -0x1.7111111111111p+2, 0x1.5666666666666p+2},
        {0x1.cp+1, 0x1.0eccccccccccdp+1, -0x1.c3bbbbbbbbbbep+0, -0x1.8bbbbbbbbbbbcp+1, 0x1.5666666666666p+2},
        {0x1p+2, 0x1.eaaaaaaaaaaa8p-1, -0x1.5222222222223p+1, -0x1.aaaaaaaaaaabp-2, 0x1.5666666666666p+2},
        {0x1.4p+2, -0x1p+0, -0x1.8888888888888p-2, 0x1.d6c16c16c16c1p+1, -0x1.27d27d27d27d2p+1},
        {0x1.7p+2, -0x1.a99999999999cp-2, 0x1.b99999999999ap+0, 0x1.f1c71c71c71c7p+0, -0x1.27d27d27d27d2p+1},
        {0x1.ap+2, 0x1.4333333333334p+0, 0x1.4444444444444p+1, 0x1.b05b05b05b06p-3, -0x1.27d27d27d27d2p+1},
        {0x1p+3, 0x1p+2, 0x1p-2, 0x0p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.0147ae147ae14p+2, 0x1p-2, 0x0p+0, 0x0p+0},
        {0x1.8p+3, 0x1.4p+2, 0x1p-2, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the Hermite spline with a given second derivative at both ends
TEST(SplineSuite, HermiteSecondDerivativeEnds)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline_hermite,false,spline::second_deriv,-3,spline::second_deriv,1);
    const std::vector<Expected> expected = {
        {-0x1p+2, -0x1.2111111111111p+5, 0x1.e911111111111p+3, -0x1.8p+1, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.749976a5c0602p-1, 0x1.c2fc962fc963p+1, -0x1.8p+1, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1.a444444444444p+1, -0x1.8p+1, 0x1.4ccccccccccdp+0},
        {0x1p-2, 0x1.bbp+0, 0x1.4977777777777p+1, -0x1.5666666666666p+1, 0x1.4ccccccccccdp+0},
        {0x1p-1, 0x1.259999999999ap+1, 0x1.f222222222222p+0, -0x1.2ccccccccccccp+1, 0x1.4ccccccccccdp+0},
        {0x1p+0, 0x1.8p+1, 0x1.ddddddddddddep-1, -0x1.7bbbbbbbbbbbcp+2, 0x1.e666666666668p+2},
        {0x1.6p+0, 0x1.7ff3333333333p+1, -0x1.83bbbbbbbbbbap-1, -0x1.8aaaaaaaaaaaap+1, 0x1.e666666666668p+2},
        {0x1.cp+0, 0x1.4866666666666p+1, -0x1.6111111111111p+0, -0x1.dddddddddddcp-3, 0x1.e666666666668p+2},
        {0x1.4p+1, 0x1p+1, 0x1.2aaaaaaaaaaacp-1, 0x1.6222222222222p+2, -0x1.7333333333333p+4},
        {0x1.5p+1, 0x1.0de6666666666p+1, 0x1.18p+0, 0x1.5111111111111p+1, -0x1.7333333333333p+4},
        {0x1.6p+1, 0x1.2111111111111p+1, 0x1.3dddddddddddep+0, -0x1.111111111111p-2, -0x1.7333333333333p+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.ccccccccccccap-2, -0x1.7111111111111p+2, 0x1.5666666666666p+2},
        {0x1.cp+1, 0x1.0eccccccccccdp+1, -0x1.c3bbbbbbbbbbep+0, -0x1.8bbbbbbbbbbbcp+1, 0x1.5666666666666p+2},
        {0x1p+2, 0x1.eaaaaaaaaaaa8p-1, -0x1.5222222222223p+1, -0x1.aaaaaaaaaaabp-2, 0x1.5666666666666p+2},
        {0x1.4p+2, -0x1p+0, -0x1.8888888888888p-2, 0x1.8cccccccccccdp+0, -0x1.7777777777774p-3},
        {0x1.7p+2, -0x1.ba99999999999p-1, 0x1.748888888888ap-1, 0x1.699999999999ap+0, -0x1.7777777777774p-3},
        {0x1.ap+2, 0x1.0ccccccccccdp-4, 0x1.bc44444444446p+0, 0x1.4666666666667p+0, -0x1.7777777777774p-3},
        {0x1p+3, 0x1p+2, 0x1.b888888888888p+1, 0x1p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.11d37d7960cd6p+2, 0x1.c2c5f92c5f92cp+1, 0x1p+0, 0x0p+0},
        {0x1.8p+3, 0x1.9c44444444444p+4, 0x1.dc44444444444p+2, 0x1p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the Hermite spline with a curvature at the left end and a slope at the right end
TEST(SplineSuite, HermiteMixedEnds)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline_hermite,false,spline::second_deriv,0.75,spline::first_deriv,-1.5);
    const std::vector<Expected> expected = {
        {-0x1p+2, -0x1.311111111111p+1, -0x1.4eeeeeeeeeefp-1, 0x1.8p-1, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.a124ba3b41664p-1, 0x1.24962fc962fc9p+1, 0x1.8p-1, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1.2c44444444444p+1, 0x1.8p-1, -0x1.14cccccccccccp+2},
        {0x1p-2, 0x1.994p+0, 0x1.32f7777777777p+1, -0x1.533333333333p-2, -0x1.14cccccccccccp+2},
        {0x1p-1, 0x1.169999999999ap+1, 0x1.1711111111111p+1, -0x1.6999999999998p+0, -0x1.14cccccccccccp+2},
        {0x1p+0, 0x1.8p+1, 0x1.ddddddddddddep-1, -0x1.7bbbbbbbbbbbcp+2, 0x1.e666666666668p+2},
        {0x1.6p+0, 0x1.7ff3333333333p+1, -0x1.83bbbbbbbbbbap-1, -0x1.8aaaaaaaaaaaap+1, 0x1.e666666666668p+2},
        {0x1.cp+0, 0x1.4866666666666p+1, -0x1.6111111111111p+0, -0x1.dddddddddddcp-3, 0x1.e666666666668p+2},
        {0x1.4p+1, 0x1p+1, 0x1.2aaaaaaaaaaacp-1, 0x1.6222222222222p+2, -0x1.7333333333333p+4},
        {0x1.5p+1, 0x1.0de6666666666p+1, 0x1.18p+0, 0x1.5111111111111p+1, -0x1.7333333333333p+4},
        {0x1.6p+1, 0x1.2111111111111p+1, 0x1.3dddddddddddep+0, -0x1.111111111111p-2, -0x1.7333333333333p+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.ccccccccccccap-2, -0x1.7111111111111p+2, 0x1.5666666666666p+2},
        {0x1.cp+1, 0x1.0eccccccccccdp+1, -0x1.c3bbbbbbbbbbep+0, -0x1.8bbbbbbbbbbbcp+1, 0x1.5666666666666p+2},
        {0x1p+2, 0x1.eaaaaaaaaaaa8p-1, -0x1.5222222222223p+1, -0x1.aaaaaaaaaaabp-2, 0x1.5666666666666p+2},
        {0x1.4p+2, -0x1p+0, -0x1.8888888888888p-2, 0x1.360b60b60b60bp+2, -0x1.bd27d27d27d28p+1},
        {0x1.7p+2, -0x1.5b33333333338p-3, 0x1.22cccccccccccp+1, 0x1.1e38e38e38e38p+1, -0x1.bd27d27d27d28p+1},
        {0x1.ap+2, 0x1.eb33333333334p+0, 0x1.7c44444444443p+1, -0x1.7d27d27d27d3p-2, -0x1.bd27d27d27d28p+1},
        {0x1p+3, 0x1p+2, -0x1.8p+0, 0x0p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.f0a3d70a3d70ap+1, -0x1.8p+0, 0x0p+0, 0x0p+0},
        {0x1.8p+3, -0x1p+1, -0x1.8p+0, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the cubic spline made monotonic (the constructor flag): no overshoot of the step, flat where the points are level
TEST(SplineSuite, CubicMonotonic)
{
    const std::vector<double> x = {0, 1, 2, 3, 4, 5, 6};
    const std::vector<double> y = {0, 0.10000000000000001, 0.20000000000000001, 5, 5.0999999999999996, 5.2000000000000002, 5.2000000000000002};
    spline s(x,y,spline::cspline,true,spline::second_deriv,0,spline::second_deriv,0);
    const std::vector<Expected> expected = {
        {-0x1.8p+1, -0x1.ccccccccccccep+1, 0x1.0cccccccccccep+1, -0x1.3333333333334p-1, 0x0p+0},
        {-0x1.eb851eb851eb8p-5, -0x1.389b52007dd45p-6, 0x1.5810624dd2f1cp-2, -0x1.3333333333334p-1, 0x0p+0},
        {0x0p+0, 0x0p+0, 0x1.3333333333334p-2, -0x1.3333333333334p-1, 0x1.3333333333333p-1},
        {0x1p-2, 0x1.d99999999999bp-5, 0x1.599999999999ap-3, -0x1.ccccccccccccep-2, 0x1.3333333333333p-1},
        {0x1p-1, 0x1.6666666666667p-4, 0x1.3333333333334p-4, -0x1.3333333333335p-2, 0x1.3333333333333p-1},
        {0x1p+0, 0x1.999999999999ap-4, 0x0p+0, 0x1p-53, 0x1.333333333333p-1},
        {0x1.4p+0, 0x1.a000000000001p-4, 0x1.3333333333338p-6, 0x1.3333333333334p-3, 0x1.333333333333p-1},
        {0x1.8p+0, 0x1.ccccccccccccep-4, 0x1.3333333333334p-4, 0x1.3333333333332p-2, 0x1.333333333333p-1},
        {0x1p+1, 0x1.999999999999ap-3, 0x1.3333333333333p-2, 0x1.bp+4, -0x1.bp+5},
        {0x1.2p+1, 0x1.f4cccccccccccp-1, 0x1.5733333333333p+2, 0x1.bp+3, -0x1.bp+5},
        {0x1.4p+1, 0x1.4cccccccccccdp+1, 0x1.c333333333333p+2, 0x0p+0, -0x1.bp+5},
        {0x1.8p+1, 0x1.4p+2, 0x1.333333333332p-2, -0x1.333333333332p-1, 0x1.333333333332p-1},
        {0x1.ap+1, 0x1.43b3333333333p+2, 0x1.5999999999984p-3, -0x1.cccccccccccbp-2, 0x1.333333333332p-1},
        {0x1.cp+1, 0x1.4599999999999p+2, 0x1.333333333332p-4, -0x1.333333333332p-2, 0x1.333333333332p-1},
        {0x1p+2, 0x1.4666666666666p+2, 0x0p+0, 0x1.333333333335p-1, -0x1.333333333335p+0},
        {0x1.1p+2, 0x1.4766666666666p+2, 0x1.cccccccccccf8p-4, 0x1.333333333335p-2, -0x1.333333333335p+0},
        {0x1.2p+2, 0x1.499999999999ap+2, 0x1.333333333335p-3, 0x0p+0, -0x1.333333333335p+0},
        {0x1.4p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.5p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.6p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.8p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.83d70a3d70a3dp+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.2p+3, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the Hermite spline made monotonic
TEST(SplineSuite, HermiteMonotonic)
{
    const std::vector<double> x = {0, 1, 2, 3, 4, 5, 6};
    const std::vector<double> y = {0, 0.10000000000000001, 0.20000000000000001, 5, 5.0999999999999996, 5.2000000000000002, 5.2000000000000002};
    spline s(x,y,spline::cspline_hermite,true,spline::first_deriv,1,spline::second_deriv,0);
    const std::vector<Expected> expected = {
        {-0x1.8p+1, -0x1.ca835cf675ccp-1, 0x1.31ace8a44e88p-2, 0x0p+0, 0x0p+0},
        {-0x1.eb851eb851eb8p-5, -0x1.2572cadb2cab8p-6, 0x1.31ace8a44e88p-2, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x0p+0, 0x1.31ace8a44e88p-2, -0x1.33e4becabeebcp-1, 0x1.39dab5a6845e7p-1},
        {0x1p-2, 0x1.d67b3974d8736p-5, 0x1.56b06932aeb01p-3, -0x1.cadc22c23ba84p-2, 0x1.39dab5a6845e7p-1},
        {0x1p-1, 0x1.63c430c449895p-4, 0x1.30fb5d0cc2cf8p-4, -0x1.2deec7eef9791p-2, 0x1.39dab5a6845e7p-1},
        {0x1p+0, 0x1.999999999999ap-4, 0x1.df105aaa877f2p-9, -0x1.dd9acd32ea94p-7, 0x1.3e5c12b197052p-1},
        {0x1.4p+0, 0x1.a21c0a90198e2p-4, 0x1.3e8ac4608aa28p-6, 0x1.208265de685bep-3, 0x1.3e5c12b197052p-1},
        {0x1.8p+0, 0x1.ceaec842668e2p-4, 0x1.2f7ae8b3bc97ep-4, 0x1.2f6f3c47ffb08p-2, 0x1.3e5c12b197052p-1},
        {0x1p+1, 0x1.999999999999ap-3, 0x1.332d5cfd54bf9p-2, 0x1.b00268cdcb437p+4, -0x1.b003572a2a77cp+5},
        {0x1.2p+1, 0x1.f4cdec4cd52dep-1, 0x1.573468d315f18p+2, 0x1.b0017a716c0f2p+3, -0x1.b003572a2a77cp+5},
        {0x1.4p+1, 0x1.4ccdbb292c012p+1, 0x1.c3345041415b2p+2, -0x1.dcb8be68ap-13, -0x1.b003572a2a77cp+5},
        {0x1.8p+1, 0x1.4p+2, 0x1.32f1c5e587aaap-2, -0x1.3f379a23d739ep-1, 0x1.5804afee21dfcp-1},
        {0x1.ap+1, 0x1.43a93a8c1b74fp+2, 0x1.51ac87a4fc576p-3, -0x1.d26cdc509d83ep-2, 0x1.5804afee21dfcp-1},
        {0x1.cp+1, 0x1.4580083be64c6p+2, 0x1.26ed5ef4e3a2cp-4, -0x1.266a84598c94p-2, 0x1.5804afee21dfcp-1},
        {0x1p+2, 0x1.4666666666666p+2, 0x1.90e8317f62d4dp-7, 0x1.1a24b01b3d07bp-1, -0x1.206850e13a93p+0},
        {0x1.1p+2, 0x1.478296b9e15b5p+2, 0x1.d6323df5c9208p-4, 0x1.13e10f553f7c6p-2, -0x1.206850e13a93p+0},
        {0x1.2p+2, 0x1.49b2a81cb18fcp+2, 0x1.2cef926d35a9bp-3, -0x1.90e8317f62d4p-7, -0x1.206850e13a93p+0},
        {0x1.4p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.5p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.6p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.8p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.83d70a3d70a3dp+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.2p+3, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// linear points stay as they are when made monotonic
TEST(SplineSuite, LinearMonotonic)
{
    const std::vector<double> x = {0, 1, 2, 3, 4, 5, 6};
    const std::vector<double> y = {0, 0.10000000000000001, 0.20000000000000001, 5, 5.0999999999999996, 5.2000000000000002, 5.2000000000000002};
    spline s(x,y,spline::linear,true,spline::second_deriv,0,spline::second_deriv,0);
    const std::vector<Expected> expected = {
        {-0x1.8p+1, 0x1.1667ffdde106cp-1, -0x1.d99bbb8e3d1a2p-2, 0x1.80016bf86d006p-3, 0x0p+0},
        {-0x1.eb851eb851eb8p-5, -0x1.7318e75951c92p-8, 0x1.6b84f30b261ebp-4, 0x1.80016bf86d006p-3, 0x0p+0},
        {0x0p+0, 0x0p+0, 0x1.999999999999ap-4, 0x1.80016bf86d006p-3, -0x1.200110fa51c04p-1},
        {0x1p-2, 0x1.e199ddd82e09bp-6, 0x1.08cd05ab9dd4ep-3, 0x1.80016bf86d008p-5, -0x1.200110fa51c04p-1},
        {0x1p-1, 0x1.f999f497b4d9cp-5, 0x1.f999f497b4d9cp-4, -0x1.80016bf86d004p-4, -0x1.200110fa51c04p-1},
        {0x1p+0, 0x1.999999999999ap-4, 0x1.9982da12c9964p-8, -0x1.9760e56f4942p-6, 0x1.4632267cc09e6p-1},
        {0x1.4p+0, 0x1.a39c99599f861p-4, 0x1.46baa3a5a0b37p-6, 0x1.134609ced7762p-3, 0x1.4632267cc09e6p-1},
        {0x1.8p+0, 0x1.d0085a5380615p-4, 0x1.2cde3770040f8p-4, 0x1.2cbc1825cc0a4p-2, 0x1.4632267cc09e6p-1},
        {0x1p+1, 0x1.999999999999ap-3, 0x1.3322238e1730ap-2, 0x1.b6677760b8268p+4, -0x1.b99a665556e9ap+5},
        {0x1.2p+1, 0x1.f998667ffda16p-1, 0x1.5b33000443df3p+2, 0x1.b334886c19636p+3, -0x1.b99a665556e9ap+5},
        {0x1.4p+1, 0x1.4fffbbc16b8ffp+1, 0x1.c666aaa4fad67p+2, -0x1.99777a4f619p-3, -0x1.b99a665556e9ap+5},
        {0x1.8p+1, 0x1.4p+2, 0x1.999999999998p-4, -0x1p-49, 0x1.8p-48},
        {0x1.ap+1, 0x1.4199999999999p+2, 0x1.999999999996cp-4, -0x1p-51, 0x1.8p-48},
        {0x1.cp+1, 0x1.4333333333333p+2, 0x1.999999999997p-4, 0x1p-50, 0x1.8p-48},
        {0x1p+2, 0x1.4666666666666p+2, 0x1.99999999999cp-4, 0x1.99999999999cp-3, -0x1.333333333335p-1},
        {0x1.1p+2, 0x1.484cccccccccdp+2, 0x1.0cccccccccce6p-3, 0x1.99999999999cp-5, -0x1.333333333335p-1},
        {0x1.2p+2, 0x1.4a66666666666p+2, 0x1.0000000000018p-3, -0x1.99999999999cp-4, -0x1.333333333335p-1},
        {0x1.4p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.5p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.6p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.8p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.83d70a3d70a3dp+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.2p+3, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// falling points with a level piece, made monotonic
TEST(SplineSuite, CubicMonotonicFalling)
{
    const std::vector<double> x = {-4, -1, 0, 2, 7};
    const std::vector<double> y = {9, 7, 7, 1, -3};
    spline s(x,y,spline::cspline,true,spline::second_deriv,0,spline::second_deriv,0);
    const std::vector<Expected> expected = {
        {-0x1.3p+3, 0x1.2364336661bf4p+4, -0x1.1a436e3bcc04cp+1, 0x1.8aea0ff53d7cbp-3, 0x0p+0},
        {-0x1.070a3d70a3d71p+2, 0x1.2410ffa75787ap+3, -0x1.2a740aacec5ebp+0, 0x1.8aea0ff53d7cbp-3, 0x0p+0},
        {-0x1p+2, 0x1.2p+3, -0x1.2505f17efdc3bp+0, 0x1.8aea0ff53d7cbp-3, 0x1.01a769cc7db38p-3},
        {-0x1.ap+1, 0x1.068c2fc3cd9e3p+3, -0x1.ede23a8f9f296p-1, 0x1.2613cfa74de1ap-2, 0x1.01a769cc7db38p-3},
        {-0x1.4p+1, 0x1.e487715c1835ap+2, -0x1.6d7d0740811e2p-1, 0x1.86b29753fd05p-2, 0x1.01a769cc7db38p-3},
        {-0x1p+0, 0x1.cp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {-0x1.8p-1, 0x1.cp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {-0x1p-1, 0x1.cp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1.cp+2, 0x0p+0, -0x1.a666666666666p+2, 0x1.5999999999999p+2},
        {0x1p-1, 0x1.9266666666666p+2, -0x1.5p+1, -0x1.f333333333333p+1, 0x1.5999999999999p+2},
        {0x1p+0, 0x1.2666666666666p+2, -0x1.f333333333333p+1, -0x1.3333333333334p+0, 0x1.5999999999999p+2},
        {0x1p+1, 0x1p+0, -0x1.3333333333333p+1, 0x1.eb851eb851eb8p-1, -0x1.89374bc6a7ef7p-3},
        {0x1.ap+1, -0x1.5p+0, -0x1.5999999999999p+0, 0x1.70a3d70a3d70bp-1, -0x1.89374bc6a7ef7p-3},
        {0x1.2p+2, -0x1.4p+1, -0x1.333333333333p-1, 0x1.eb851eb851ebbp-2, -0x1.89374bc6a7ef7p-3},
        {0x1.cp+2, -0x1.8p+1, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.c70a3d70a3d71p+2, -0x1.8p+1, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.9p+3, -0x1.8p+1, 0x0p+0, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the Hermite spline of the protection levels of the structures (FastFlood): widely uneven spacing
TEST(SplineSuite, HermiteReturnPeriods)
{
    const std::vector<double> x = {0, 2, 5, 10, 20, 50, 100, 1000, 10000, 100000};
    const std::vector<double> y = {1, 2, 5, 10, 20, 25, 30, 40, 50, 100};
    spline s(x,y,spline::cspline_hermite,false,spline::second_deriv,0,spline::second_deriv,0);
    const std::vector<Expected> expected = {
        {-0x1.86ap+15, -0x1.387cp+14, 0x1.999999999999ap-2, 0x0p+0, 0x0p+0},
        {-0x1.f4p+9, -0x1.8fp+8, 0x1.999999999999ap-2, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1.999999999999ap-2, 0x0p+0, 0x1.3333333333332p-3},
        {0x1p-1, 0x1.34p+0, 0x1.acccccccccccdp-2, 0x1.3333333333332p-4, 0x1.3333333333332p-3},
        {0x1p+0, 0x1.6cccccccccccdp+0, 0x1.e666666666666p-2, 0x1.3333333333332p-3, 0x1.3333333333332p-3},
        {0x1p+1, 0x1p+1, 0x1.6666666666666p-1, 0x1.999999999999bp-2, -0x1.999999999999bp-3},
        {0x1.6p+1, 0x1.4fccccccccccdp+1, 0x1.e333333333333p-1, 0x1.0000000000001p-2, -0x1.999999999999bp-3},
        {0x1.cp+1, 0x1.b19999999999ap+1, 0x1.1333333333334p+0, 0x1.999999999999cp-4, -0x1.999999999999bp-3},
        {0x1.4p+2, 0x1.4p+2, 0x1p+0, 0x0p+0, 0x0p+0},
        {0x1.9p+2, 0x1.9p+2, 0x1p+0, 0x0p+0, 0x0p+0},
        {0x1.ep+2, 0x1.ep+2, 0x1p+0, 0x0p+0, 0x0p+0},
        {0x1.4p+3, 0x1.4p+3, 0x1p+0, 0x1.555555555555ap-5, -0x1.999999999999cp-7},
        {0x1.9p+3, 0x1.932p+3, 0x1.10aaaaaaaaaabp+0, 0x1.555555555556p-7, -0x1.999999999999cp-7},
        {0x1.ep+3, 0x1.e855555555556p+3, 0x1.0d55555555556p+0, -0x1.5555555555554p-6, -0x1.999999999999cp-7},
        {0x1.4p+4, 0x1.4p+4, 0x1.9555555555555p-1, -0x1.4e81b4e81b4e9p-4, 0x1.0624dd2f1a9fcp-8},
        {0x1.b8p+4, 0x1.7ecp+4, 0x1.2aaaaaaaaaaa8p-2, -0x1.a740da740da76p-5, 0x1.0624dd2f1a9fcp-8},
        {0x1.18p+5, 0x1.8fp+4, 0x1.11111111110cp-6, -0x1.62fc962fc9634p-6, 0x1.0624dd2f1a9fcp-8},
        {0x1.9p+5, 0x1.9p+4, 0x1.2222222222224p-3, -0x1.9c60ea2aa9229p-9, 0x1.74562243fb6b2p-14},
        {0x1.f4p+5, 0x1.a8dce98b3a62dp+4, 0x1.bf969b18d9f98p-4, -0x1.0aef44c81aeccp-9, 0x1.74562243fb6b2p-14},
        {0x1.2cp+6, 0x1.bca26ec89bb22p+4, 0x1.73b95687ef3b8p-4, -0x1.e5f67d9632db8p-11, 0x1.74562243fb6b2p-14},
        {0x1.9p+6, 0x1.ep+4, 0x1.866ffb359866dp-4, -0x1.8654c703bfc5cp-12, 0x1.4b4662ce797edp-21},
        {0x1.45p+8, 0x1.5991e9f3c04e6p+5, 0x1.bd64cb4694904p-6, -0x1.e980b13006c31p-13, 0x1.4b4662ce797edp-21},
        {0x1.13p+9, 0x1.649b8f4f9e026p+5, -0x1.3e51042cec55p-7, -0x1.8cafa8b11bf54p-14, 0x1.4b4662ce797edp-21},
        {0x1.f4p+9, 0x1.4p+5, 0x1.4e4cbf8f76a3ap-7, -0x1.0e64cc1a1b4dp-18, 0x1.7026344e873c2p-31},
        {0x1.964p+11, 0x1.b03745d1745d2p+5, 0x1.731f5731f5732p-9, -0x1.528e9bb89390ap-19, 0x1.7026344e873c2p-31},
        {0x1.57cp+12, 0x1.ba45d1745d174p+5, -0x1.2d3368288bd8p-10, -0x1.10a73e79e10e6p-20, 0x1.7026344e873c2p-31},
        {0x1.388p+13, 0x1.9p+5, 0x1.1608116081161p-10, -0x1.21392fe2e096dp-26, 0x1.a5364b4aafe4ap-43},
        {0x1.fbdp+14, 0x1.17d45d1745d18p+6, 0x1.7e4b17e4b17e6p-11, -0x1.b1d5c7d450e24p-27, 0x1.a5364b4aafe4ap-43},
        {0x1.adbp+15, 0x1.4e1745d1745d2p+6, 0x1.022c1022c1024p-11, -0x1.21392fe2e096fp-27, 0x1.a5364b4aafe4ap-43},
        {0x1.86ap+16, 0x1.9p+6, 0x1.3dc013dc013dcp-12, 0x0p+0, 0x0p+0},
        {0x1.8a88p+16, 0x1.91364d9364d93p+6, 0x1.3dc013dc013dcp-12, 0x0p+0, 0x0p+0},
        {0x1.24f8p+17, 0x1.cc9b26c9b26cap+6, 0x1.3dc013dc013dcp-12, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// the monotonic cubic spline of the rise of the sea level
TEST(SplineSuite, CubicSeaLevel)
{
    const std::vector<double> x = {2020, 2030, 2050, 2100, 2150};
    const std::vector<double> y = {0, 0.050000000000000003, 0.20000000000000001, 0.75, 1.5};
    spline s(x,y,spline::cspline,true,spline::second_deriv,0,spline::second_deriv,0);
    const std::vector<Expected> expected = {
        {0x1.e8cp+10, -0x1.34207c4adba16p-2, 0x1.2f62f088b8be6p-8, 0x0p+0, 0x0p+0},
        {0x1.f8acccccccccdp+10, -0x1.8a67057e89b52p-8, 0x1.2f62f088b8be6p-8, 0x0p+0, 0x0p+0},
        {0x1.f9p+10, 0x0p+0, 0x1.2f62f088b8be6p-8, 0x0p+0, 0x1.7525ff2b6466p-16},
        {0x1.f9ap+10, 0x1.7d218b79d218bp-7, 0x1.33f1074620582p-8, 0x1.d26f7ef63d7f8p-15, 0x1.7525ff2b6466p-16},
        {0x1.fa4p+10, 0x1.82d327e69398ep-6, 0x1.419b4b7e57256p-8, 0x1.d26f7ef63d7f8p-14, 0x1.7525ff2b6466p-16},
        {0x1.fb8p+10, 0x1.999999999999ap-5, 0x1.78445c5f325a5p-8, 0x1.d26f7ef63d7f8p-13, -0x1.d49ae13089fd5p-18},
        {0x1.fccp+10, 0x1.4d2cd8196c672p-4, 0x1.bb6d6435f447p-8, 0x1.89374bc6a7effp-13, -0x1.d49ae13089fd5p-18},
        {0x1.fep+10, 0x1.e0c016993f34bp-4, 0x1.f325a40d46d55p-8, 0x1.3fff189712606p-13, -0x1.d49ae13089fd5p-18},
        {0x1.004p+11, 0x1.999999999999ap-3, 0x1.2021e5deceeb4p-7, 0x1.5b1d646fce824p-14, 0x1.637210d4cb45bp-22},
        {0x1.01dp+11, 0x1.44152fab4153p-2, 0x1.42e0b70c7ff71p-7, 0x1.6c787642326f2p-14, 0x1.637210d4cb45bp-22},
        {0x1.036p+11, 0x1.c944daec944dcp-2, 0x1.67516cf7bcc4fp-7, 0x1.7dd38814965c1p-14, 0x1.637210d4cb45bp-22},
        {0x1.068p+11, 0x1.8p-1, 0x1.b5488706d9a72p-7, 0x1.a089abb95e35ep-14, -0x1.0a958c9f98746p-19},
        {0x1.081p+11, 0x1.d90c5bce90c5cp-1, 0x1.d8e04a935094p-7, 0x1.386740cb06a87p-14, -0x1.0a958c9f98746p-19},
        {0x1.09ap+11, 0x1.1c070fe3c071p+0, 0x1.f24cb1ae80f4p-7, 0x1.a089abb95e35fp-15, -0x1.0a958c9f98746p-19},
        {0x1.0ccp+11, 0x1.8p+0, 0x1.0351b5488706dp-6, 0x0p+0, 0x0p+0},
        {0x1.0ce999999999ap+11, 0x1.854475aeac589p+0, 0x1.0351b5488706dp-6, 0x0p+0, 0x0p+0},
        {0x1.14ep+11, 0x1.43af7e0ed4918p+1, 0x1.0351b5488706dp-6, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// three points (the fewest) at a spacing of micrometres
TEST(SplineSuite, CubicThreePointsSmallSpacing)
{
    const std::vector<double> x = {9.9999999999999995e-07, 1.9999999999999999e-06, 4.5000000000000001e-06};
    const std::vector<double> y = {1000000, -2000000, 3000000};
    spline s(x,y,spline::cspline,false,spline::first_deriv,1000000000000,spline::second_deriv,-1e+18);
    const std::vector<Expected> expected = {
        {-0x1.92a737110e456p-21, -0x1.6e36000000002p+19, 0x1.d1a94a2p+39, 0x0p+0, 0x0p+0},
        {0x1.030a4b88699b7p-20, 0x1.d730fffffffffp+19, 0x1.d1a94a2p+39, 0x0p+0, 0x0p+0},
        {0x1.0c6f7a0b5ed8dp-20, 0x1.e848p+19, 0x1.d1a94a2p+39, -0x1.ac138d7e3f0cap+63, 0x1.26bb16b42360dp+84},
        {0x1.4f8b588e368fp-20, 0x1.9354b44ec4ec6p+19, -0x1.f6e16f968ec4ep+40, -0x1.118d73cb68734p+63, 0x1.26bb16b42360dp+84},
        {0x1.92a737110e454p-20, 0x1.19b36276276p+15, -0x1.c94415676c4fp+41, -0x1.dc1d68624767p+61, 0x1.26bb16b42360dp+84},
        {0x1.0c6f7a0b5ed8dp-19, -0x1.e848p+20, -0x1.7ed3ca7a4ec4ep+41, 0x1.7c09b29a36b26p+62, -0x1.4c4c2ba30a70ep+81},
        {0x1.6052502eec7c9p-19, -0x1.5b64eaec4ec4fp+21, 0x1.5f7c16b827618p+38, 0x1.0f268f4001a1dp+62, -0x1.4c4c2ba30a70ep+81},
        {0x1.b43526527a206p-19, -0x1.b3765d89d89d7p+20, 0x1.47fa4fe689d8ap+41, 0x1.4486d7cb99224p+61, -0x1.4c4c2ba30a70ep+81},
        {0x1.2dfd694ccab3fp-18, 0x1.6e36p+21, 0x1.d3e6694027626p+41, -0x1.bc16d674ec8p+59, 0x0p+0},
        {0x1.3056b4ed88034p-18, 0x1.7f4ee49d89d87p+21, 0x1.cfd3547127627p+41, -0x1.bc16d674ec8p+59, 0x0p+0},
        {0x1.a36e2eb1c432dp-18, 0x1.037907b13b13bp+23, 0x1.082c58d227626p+41, -0x1.bc16d674ec8p+59, 0x0p+0},
    };
    ExpectSpline(s,expected);
    ExpectThroughPoints(s,x,y);
}

// make_monotonic: true when slopes were lowered (then the spline is as with the constructor flag), false when
// there was nothing to change
TEST(SplineSuite, MakeMonotonic)
{
    const std::vector<double> x = {0, 1, 2, 3, 4, 5, 6};
    const std::vector<double> y = {0, 0.10000000000000001, 0.20000000000000001, 5, 5.0999999999999996, 5.2000000000000002, 5.2000000000000002};
    spline s(x,y,spline::cspline);
    EXPECT_EQ(s.make_monotonic(),true);
    const std::vector<Expected> expected = {
        {-0x1.8p+1, -0x1.ccccccccccccep+1, 0x1.0cccccccccccep+1, -0x1.3333333333334p-1, 0x0p+0},
        {-0x1.eb851eb851eb8p-5, -0x1.389b52007dd45p-6, 0x1.5810624dd2f1cp-2, -0x1.3333333333334p-1, 0x0p+0},
        {0x0p+0, 0x0p+0, 0x1.3333333333334p-2, -0x1.3333333333334p-1, 0x1.3333333333333p-1},
        {0x1p-2, 0x1.d99999999999bp-5, 0x1.599999999999ap-3, -0x1.ccccccccccccep-2, 0x1.3333333333333p-1},
        {0x1p-1, 0x1.6666666666667p-4, 0x1.3333333333334p-4, -0x1.3333333333335p-2, 0x1.3333333333333p-1},
        {0x1p+0, 0x1.999999999999ap-4, 0x0p+0, 0x1p-53, 0x1.333333333333p-1},
        {0x1.4p+0, 0x1.a000000000001p-4, 0x1.3333333333338p-6, 0x1.3333333333334p-3, 0x1.333333333333p-1},
        {0x1.8p+0, 0x1.ccccccccccccep-4, 0x1.3333333333334p-4, 0x1.3333333333332p-2, 0x1.333333333333p-1},
        {0x1p+1, 0x1.999999999999ap-3, 0x1.3333333333333p-2, 0x1.bp+4, -0x1.bp+5},
        {0x1.2p+1, 0x1.f4cccccccccccp-1, 0x1.5733333333333p+2, 0x1.bp+3, -0x1.bp+5},
        {0x1.4p+1, 0x1.4cccccccccccdp+1, 0x1.c333333333333p+2, 0x0p+0, -0x1.bp+5},
        {0x1.8p+1, 0x1.4p+2, 0x1.333333333332p-2, -0x1.333333333332p-1, 0x1.333333333332p-1},
        {0x1.ap+1, 0x1.43b3333333333p+2, 0x1.5999999999984p-3, -0x1.cccccccccccbp-2, 0x1.333333333332p-1},
        {0x1.cp+1, 0x1.4599999999999p+2, 0x1.333333333332p-4, -0x1.333333333332p-2, 0x1.333333333332p-1},
        {0x1p+2, 0x1.4666666666666p+2, 0x0p+0, 0x1.333333333335p-1, -0x1.333333333335p+0},
        {0x1.1p+2, 0x1.4766666666666p+2, 0x1.cccccccccccf8p-4, 0x1.333333333335p-2, -0x1.333333333335p+0},
        {0x1.2p+2, 0x1.499999999999ap+2, 0x1.333333333335p-3, 0x0p+0, -0x1.333333333335p+0},
        {0x1.4p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.5p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.6p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.8p+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.83d70a3d70a3dp+2, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
        {0x1.2p+3, 0x1.4cccccccccccdp+2, 0x0p+0, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    spline line(x,x,spline::cspline);
    EXPECT_EQ(line.make_monotonic(),false);
    spline flag(x,y,spline::cspline,true);
    for(const Expected & e : expected) EXPECT_TRUE(SameBits(flag(e.x),s(e.x)));
}

// set_boundary and set_points instead of the constructor; set_points again on the same spline (another kind) gives the
// spline of that kind
TEST(SplineSuite, SetBoundaryAndPoints)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s;
    s.set_boundary(spline::first_deriv,0.5,spline::second_deriv,-1.0);
    s.set_points(x,y,spline::cspline_hermite);
    const std::vector<Expected> expected = {
        {-0x1p+2, -0x1p+0, 0x1p-1, 0x0p+0, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.eb851eb851eb8p-1, 0x1p-1, 0x0p+0, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1p-1, 0x1.0444444444444p+3, -0x1.eccccccccccccp+3},
        {0x1p-2, 0x1.56ccccccccccdp+0, 0x1.06aaaaaaaaaaap+1, 0x1.1222222222222p+2, -0x1.eccccccccccccp+3},
        {0x1p-1, 0x1.f222222222222p+0, 0x1.5222222222222p+1, 0x1.bbbbbbbbbbbcp-2, -0x1.eccccccccccccp+3},
        {0x1p+0, 0x1.8p+1, 0x1.ddddddddddddep-1, -0x1.7bbbbbbbbbbbcp+2, 0x1.e666666666668p+2},
        {0x1.6p+0, 0x1.7ff3333333333p+1, -0x1.83bbbbbbbbbbap-1, -0x1.8aaaaaaaaaaaap+1, 0x1.e666666666668p+2},
        {0x1.cp+0, 0x1.4866666666666p+1, -0x1.6111111111111p+0, -0x1.dddddddddddcp-3, 0x1.e666666666668p+2},
        {0x1.4p+1, 0x1p+1, 0x1.2aaaaaaaaaaacp-1, 0x1.6222222222222p+2, -0x1.7333333333333p+4},
        {0x1.5p+1, 0x1.0de6666666666p+1, 0x1.18p+0, 0x1.5111111111111p+1, -0x1.7333333333333p+4},
        {0x1.6p+1, 0x1.2111111111111p+1, 0x1.3dddddddddddep+0, -0x1.111111111111p-2, -0x1.7333333333333p+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.ccccccccccccap-2, -0x1.7111111111111p+2, 0x1.5666666666666p+2},
        {0x1.cp+1, 0x1.0eccccccccccdp+1, -0x1.c3bbbbbbbbbbep+0, -0x1.8bbbbbbbbbbbcp+1, 0x1.5666666666666p+2},
        {0x1p+2, 0x1.eaaaaaaaaaaa8p-1, -0x1.5222222222223p+1, -0x1.aaaaaaaaaaabp-2, 0x1.5666666666666p+2},
        {0x1.4p+2, -0x1p+0, -0x1.8888888888888p-2, 0x1.4666666666667p+1, -0x1.2eeeeeeeeeefp+0},
        {0x1.7p+2, -0x1.4e99999999998p-1, 0x1.3244444444445p+0, 0x1.a99999999999ap+0, -0x1.2eeeeeeeeeefp+0},
        {0x1.ap+2, 0x1.419999999999ap-1, 0x1.0e22222222223p+1, 0x1.8ccccccccccccp-1, -0x1.2eeeeeeeeeefp+0},
        {0x1p+3, 0x1p+2, 0x1.f111111111111p+0, -0x1p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.09bc8d72d314ap+2, 0x1.dc962fc962fc9p+0, -0x1p+0, 0x0p+0},
        {0x1.8p+3, 0x1.e222222222222p+1, -0x1.0777777777778p+1, -0x1p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
    spline made(x,y,spline::cspline_hermite,false,spline::first_deriv,0.5,spline::second_deriv,-1.0);
    ExpectSpline(made,expected);
    spline again;
    again.set_boundary(spline::second_deriv,2.0,spline::first_deriv,1.0);
    again.set_points(x,y,spline::cspline);
    again.set_points(x,y,spline::cspline_hermite);
    again.set_points(x,y,spline::linear);
    again.set_points(x,y,spline::cspline);
    const std::vector<Expected> expected_again = {
        {-0x1p+2, 0x1.07ecf93ee1d7dp+3, -0x1.73f67c9f70ebep+2, 0x1p+1, 0x0p+0},
        {-0x1.47ae147ae147bp-4, 0x1.a9a72c1f97529p-1, 0x1.039825797013bp+1, 0x1p+1, 0x0p+0},
        {0x0p+0, 0x1p+0, 0x1.181306c11e283p+1, 0x1p+1, -0x1.c83914435a788p+2},
        {0x1p-2, 0x1.9748eb2a8622ep+0, 0x1.3b8f757ce880ap+1, 0x1.be375de52c3cp-3, -0x1.c83914435a788p+2},
        {0x1p-1, 0x1.190722886b4f1p+1, 0x1.2604c1b0478a1p+1, -0x1.90722886b4f1p+0, -0x1.c83914435a788p+2},
        {0x1p+0, 0x1.8p+1, 0x1.3f67c9f70ebefp-1, -0x1.483914435a788p+2, 0x1.b4331e17e8ea4p+2},
        {0x1.6p+0, 0x1.77749a1d1c411p+1, -0x1.a3e6b1e58da6dp-1, -0x1.494bd1f4c6415p+1, 0x1.b4331e17e8ea4p+2},
        {0x1.cp+0, 0x1.409a8ab3cca1p+1, -0x1.4e3dd5f3a2028p+0, -0x1.12bdb16bc8dp-6, 0x1.b4331e17e8ea4p+2},
        {0x1.4p+1, 0x1p+1, 0x1.3286e5a60154fp-1, 0x1.461398e082e6ep+2, -0x1.4f02918d455ap+4},
        {0x1.5p+1, 0x1.0dcd2e84fe92bp+1, 0x1.126ced119972ap+0, 0x1.3d24a033c073cp+1, -0x1.4f02918d455ap+4},
        {0x1.6p+1, 0x1.208eef8acc273p+1, 0x1.37d5c2ece0e46p+0, -0x1.1ddf15984e64p-3, -0x1.4f02918d455ap+4},
        {0x1.8p+1, 0x1.4p+1, 0x1.0ecb02f2f789p-1, -0x1.57f18a3a07cd2p+2, 0x1.29243ec97d4ap+2},
        {0x1.cp+1, 0x1.183e806d978bap+1, -0x1.93eb7395d530cp+0, -0x1.86bed5aa92504p+1, 0x1.29243ec97d4ap+2},
        {0x1p+2, 0x1.1d9a96e115064p+0, -0x1.430c14edd46ep+1, -0x1.766a5b845419p-1, 0x1.29243ec97d4ap+2},
        {0x1.4p+2, -0x1p+0, -0x1.de09b415b0a9ap-1, 0x1.f4ade6b1e58ddp+1, -0x1.16c8ba75648ep+1},
        {0x1.7p+2, -0x1.81ac17f92687ap-1, 0x1.632f171df7701p+0, 0x1.23975ad9da235p+1, -0x1.16c8ba75648ep+1},
        {0x1.ap+2, 0x1.8cbc5c77ddc04p-1, 0x1.3de09b415b0aap+1, 0x1.4a033c073ae34p-1, -0x1.16c8ba75648ep+1},
        {0x1p+3, 0x1p+2, 0x1.0000000000003p+0, 0x0p+0, 0x0p+0},
        {0x1.028f5c28f5c29p+3, 0x1.051eb851eb852p+2, 0x1.0000000000003p+0, 0x0p+0, 0x0p+0},
        {0x1.8p+3, 0x1.0000000000002p+3, 0x1.0000000000003p+0, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(again,expected_again);
    spline fresh(x,y,spline::cspline,false,spline::second_deriv,2.0,spline::first_deriv,1.0);
    ExpectSpline(fresh,expected_again);
}

// the points, the range and the description of a spline
TEST(SplineSuite, PointsRangeAndInfo)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline,false,spline::first_deriv,0.5,spline::second_deriv,-1.0);
    EXPECT_EQ(s.get_x(),x);
    EXPECT_EQ(s.get_y(),y);
    EXPECT_EQ(s.get_x_min(),0x0p+0);
    EXPECT_EQ(s.get_x_max(),0x1p+3);
    EXPECT_EQ(s.info(),std::string("type 30, left boundary deriv 1 = 0.5, right boundary deriv 2 = -1\n"));
    const std::vector<double> xs = {0, 1, 2, 3, 4, 5, 6};
    const std::vector<double> ys = {0, 0.10000000000000001, 0.20000000000000001, 5, 5.0999999999999996, 5.2000000000000002, 5.2000000000000002};
    spline m(xs,ys,spline::cspline_hermite,true);
    EXPECT_EQ(m.info(),std::string("type 31, left boundary deriv 2 = 0, right boundary deriv 2 = 0\n(spline has been adjusted for piece-wise monotonicity)"));
}

// infinite and missing inputs: NaN gives NaN, beyond the points the parabolas run to infinity
TEST(SplineSuite, SpecialInputs)
{
    const std::vector<double> x = {0, 1, 2.5, 3, 5, 8};
    const std::vector<double> y = {1, 3, 2, 2.5, -1, 4};
    spline s(x,y,spline::cspline);
    const std::vector<Expected> expected = {
        {NAN, NAN, NAN, NAN, 0x0p+0},
        {INFINITY, NAN, NAN, 0x0p+0, 0x0p+0},
        {-INFINITY, NAN, NAN, 0x0p+0, 0x0p+0},
        {-0x1.7e43c8800759cp+996, -0x1.09646eb8e2b71p+998, 0x1.637672a07a44cp+1, 0x0p+0, 0x0p+0},
        {0x1.7e43c8800759cp+996, 0x1.3117bb1b83f4dp+998, 0x1.98a3065e3fae8p+1, 0x0p+0, 0x0p+0},
        {-0x0.0000000000001p-1022, 0x1p+0, 0x1.637672a07a44cp+1, 0x0p+0, 0x0p+0},
        {0x1.0000000000001p+3, 0x1.0000000000006p+2, 0x1.98a3065e3fae8p+1, 0x0p+0, 0x0p+0},
    };
    ExpectSpline(s,expected);
}
