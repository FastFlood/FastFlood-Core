// EXPERIMENTAL: structures in the multi-hazard model (experimental/multihazard/mhcoupler.h): the water behind a wall
// pushes on it with the hydrostatic force 1/2 rho g h^2 per metre, the flow pushes on bridge piers, and logs that drift
// into a bridge jam against its piers, block the section and raise the water upstream.

#include <gtest/gtest.h>
#include "test_helpers.h"
#include "experimental/multihazard/mhcoupler.h"

using namespace fhexp::multihazard;

namespace
{
// a channel falling to the east (the columns) with high banks along its sides and its head
std::unique_ptr<GeoMapf> Channel(int R, int C, double dx, double slope)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(R,C,dx));
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        double z = (C - c) * dx * slope;
        if(r < 2 || r >= R - 2 || c < 1) z += 6.0;
        dem->data[r][c] = (float)(z);
    }
    return dem;
}
void ToMap(const GeoMapf * dem, double c, double r, double & X, double & Y)
{
    X = dem->west() + (c + 0.5) * dem->cellSizeX();
    Y = dem->north() + (r + 0.5) * dem->cellSizeY();
}
}

TEST(ExperimentalStructuresSuite, WaterBehindAWallPushesAsHydrostatics)
{
    int R = 20, C = 60;
    double dx = 2.0;
    std::unique_ptr<GeoMapf> dem(FHTestValley(R,C,dx));
    std::unique_ptr<GeoMapf> wall(dem->GetCopy0()), lake(dem->GetCopy0());
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        dem->data[r][c] = 0.0f;
        wall->data[r][c] = c == 30? 10.0f : 0.0f;
        lake->data[r][c] = c < 30? 2.0f : 0.0f;
    }
    MHSettings S;
    S.material = "water";
    S.release_alpha = 0.0;
    S.duration = 20.0;
    MultiHazard m;
    ASSERT_TRUE(m.Setup(dem.get(),nullptr,wall.get(),lake.get(),S)) << m.error;
    m.flow.p.open_boundaries = false;
    ASSERT_TRUE(m.Run()) << m.error;
    ASSERT_EQ(m.structures.size(),1u);
    double expect = 0.5 * 1000.0 * 9.81 * 2.0 * 2.0 * (R * dx);
    EXPECT_NEAR(m.structures[0].flow_force,expect,0.03 * expect) << "the force on the wall";
}

TEST(ExperimentalStructuresSuite, LogsJamAtABridgeAndRaiseTheWater)
{
    int R = 30, C = 150;
    double dx = 2.0;
    std::unique_ptr<GeoMapf> dem = Channel(R,C,dx,0.002);
    auto run = [&](bool logs, MultiHazard & m, double & level)
    {
        MHSettings S;
        S.material = "water";
        S.bodies = true;
        S.duration = 900.0;
        ASSERT_TRUE(m.Setup(dem.get(),nullptr,nullptr,nullptr,S)) << m.error;
        // the river: 40 m3/s in at the head
        for(int r = 4; r < R - 4; r++)
        {
            mp::MPInflow f;
            f.r = r; f.c = 3; f.t = {0.0,1e6}; f.q = {40.0 / (R - 8),40.0 / (R - 8)}; f.alpha = 0.0;
            m.flow.inflows.push_back(f);
        }
        m.flow.Touch();
        // a bridge at column 100: nine piers of 1 by 4 m across the channel, gaps of 5 m, a deck from 3 to 4 m above
        // the bed
        std::vector<Bodies::Box> boxes;
        double X, Y;
        for(int k = 0; k < 9; k++)
        {
            ToMap(dem.get(),100.0,2.5 + k * 3.0,X,Y);
            double zb = (C - 100) * dx * 0.002;
            boxes.push_back({X,Y,2.0,0.5,zb - 1.0,zb + 6.0,90.0});
        }
        ToMap(dem.get(),100.0,14.5,X,Y);
        double zb = (C - 100) * dx * 0.002;
        boxes.push_back({X,Y,(R - 4) * dx / 2.0,2.0,zb + 3.0,zb + 4.0,0.0});
        m.AddStructure("bridge",boxes);
        ASSERT_TRUE(m.Run(400.0)) << m.error;
        if(logs)
        {
            // 60 logs of 8 m upstream, across the flow and along it
            for(int k = 0; k < 60; k++)
            {
                double lx, ly;
                ToMap(dem.get(),50.0 + (k % 6) * 4.0,6.0 + (k / 6) * 1.8,lx,ly);
                m.AddLog(lx,ly,8.0,0.5,(k % 2)? 0.0 : 90.0);
            }
        }
        ASSERT_TRUE(m.Run()) << m.error;
        //the water level upstream of the bridge (columns 85 to 95, the middle rows)
        level = 0; int n = 0;
        for(int r = 6; r < R - 6; r++) for(int c = 85; c < 95; c++) { size_t i = m.flow.Id(r,c); level += m.flow.z[i] + m.flow.h[i]; n++; }
        level /= n;
    };
    MultiHazard clear, jammed;
    double l_clear, l_jam;
    run(false,clear,l_clear);
    run(true,jammed,l_jam);
    std::vector<MultiHazard::Report> rc = clear.Structures(), rj = jammed.Structures();
    ASSERT_EQ(rc.size(),1u); ASSERT_EQ(rj.size(),1u);
    std::cout << "level upstream " << l_clear << " m without logs, " << l_jam << " m with them; " << rj[0].touching << " logs against the bridge ("
              << rj[0].jam_volume << " m3), blocked " << rj[0].max_blocked << "; flow force " << rc[0].peak_flow_force << " N, impact " << rj[0].peak_impact << " N" << std::endl;
    //the flow pushes on the piers
    EXPECT_GT(rc[0].peak_flow_force,1000.0);
    //logs jammed against the bridge, hit it, block the section and raise the water upstream
    EXPECT_GE(rj[0].touching,5);
    EXPECT_GT(rj[0].peak_impact,0.0);
    EXPECT_GT(rj[0].max_blocked,rc[0].max_blocked + 0.1);
    EXPECT_GT(l_jam,l_clear + 0.02) << "the jam raised the water by " << l_jam - l_clear << " m";
}
