//
// Wind turbine description for FastWind (-windmills)
//

#ifndef FWTURBINE_H
#define FWTURBINE_H

#include <string>

// One wind turbine (actuator disk). Coordinates in the CRS of the DEM.
struct FWTurbine
{
    double x = 0.0;              // easting of the tower
    double y = 0.0;              // northing of the tower
    float hub_height = 100.0f;   // [m] above ground
    float rotor_radius = 50.0f;  // [m]
    float ct = 0.8f;             // thrust coefficient [-] (typical 0.75-0.85 below rated speed)
    float rated_power_kw = 0.0f; // [kW] power cap (0 = no cap)
    float cut_in = 3.0f;         // [m/s]
    float cut_out = 25.0f;       // [m/s]
    std::string name;            // optional identifier
};

#endif // FWTURBINE_H
