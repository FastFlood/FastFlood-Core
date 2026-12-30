// A storm over the island in the experimental multi-hazard model: rain, landslides, wind, trees and boulders at once
// (Experimental::MultiHazard)
//
// One grid, every process on its own clock: the rain soaks the soils until slopes fail and run out as debris flows
// with boulders (rigid bodies with Jolt Physics); the wind field is updated every 10 minutes and throws trees on the
// exposed ridges; trees that fall into the flows become logs. The island has no canopy map: the script assumes a forest
// of 20 m on the slopes under 35 degrees. 40 m cells (the 20 m lidar averaged) to keep it to a few minutes.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = ResampleCascadeAvg(LoadMap(D("island_dem.tif")), 2);
    Map slope = TerrainSlope(dem);
    Map canopy = Where(Lt(slope, 35.0), dem * 0.0 + 20.0, dem * 0.0);

    // half an hour of a storm: the rain comes in two bursts, the wind turns from the south-west to the north-west
    string storm = "0,60,15,230; 5,200,24,245; 12,80,28,270; 18,220,28,285; 25,100,20,300; 30,0,14,310";
    Map depth = Experimental::MultiHazard(dem, "landslides,wind,trees,bodies", storm: storm, canopy: canopy, soil_depth: 1.0, cohesion: 6500, friction_angle: 33, wetness: 0.7,
                                          infiltration: 150, boulders_per_release: 2, wind_coarsen: 3, frames: 31, folder: O("multihazard_storm"),
                                          paths: O("multihazard_storm_bodies.geojson"));
    DataAdd("Storm: peak flow depth (m)", depth, "Dynamic models");
    MapShow("Storm: peak flow depth (m)");
    MapLayerColors("Storm: peak flow depth (m)", "Water");
    SimulationHistoryOpen(O("multihazard_storm") + "/history.json");
}
