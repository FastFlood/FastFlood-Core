#ifndef MHBODIES_H
#define MHBODIES_H

/**
 * EXPERIMENTAL (fhexp::multihazard, option FH_EXPERIMENTAL): rigid bodies in the flow, with Jolt Physics.
 *
 * Boulders, logs and cars move over the terrain (a height field) and against buildings (static boxes), and are coupled
 * both ways with the flow of the multiphase solver (model/multiphase):
 *   - flow to body: buoyancy of the submerged volume in the fluid of the cell (water, or the denser mixture of a debris
 *     flow) and quadratic drag of the velocity relative to the flow, through Jolt's buoyancy impulse (which finds the
 *     submerged volume and its centre from the shape); a sleeping body that the flow reaches wakes up
 *   - body to flow: the horizontal impulse the flow gave the body is taken from the momentum of the cell, so momentum is
 *     exchanged, not made
 *   - cars: the body of a car is not watertight, so only a share of its volume floats (the share that makes a small car
 *     float in about 0.5 m of still water), with the friction of its tyres
 *
 * Coordinates: x along the columns (east), z along the rows, y up; metres from the centre of the cell at row 0, col 0.
 * Jolt is only in mhbodies.cpp, so this header has no Jolt types.
 */

#include <vector>
#include <string>
#include <memory>
#include <cstdint>

namespace fhexp
{
namespace multihazard
{

enum class BodyKind { Boulder, Log, Car };

struct BodyState
{
    int id = -1;
    BodyKind kind = BodyKind::Boulder;
    double x = 0, y = 0, z = 0;          // centre of mass, m
    double vx = 0, vy = 0, vz = 0;       // m/s
    double mass = 0;                     // kg
    double peak_force = 0;               // N: the largest force on it so far (from the change of its momentum)
    bool awake = false;
    bool in_flow = false;                // in the flow at the last step
};

// a structure: a bridge pier or deck, a wall, a building (static boxes), with the forces of the bodies that hit it
struct StructureState
{
    int id = -1;
    std::string name;
    double peak_impact = 0;              // N: the largest force of the bodies on it (in a sub-step)
    double impulse = 0;                  // N s: the sum of their impulses
    int touching = 0;                    // bodies against it at the last step
    double touching_volume = 0;          // m3 of them
};

// where a body is: its bounds over the ground (x, z), its lowest point and whether it is in the flow
struct Footprint
{
    int id = -1;
    double x0 = 0, z0 = 0, x1 = 0, z1 = 0, bottom = 0, top = 0;
    double vx = 0, vz = 0;
    bool in_flow = false;
};

// a fluid on the grid, as the bodies see it: the surface, the velocity and the density of every cell
struct FluidView
{
    int nr = 0, nc = 0;
    double dx = 1, dy = 1;
    const double * z = nullptr;          // bed
    const double * h = nullptr;          // depth
    const double * hu = nullptr;         // along the columns (x)
    const double * hv = nullptr;         // along the rows (z)
    const double * hs = nullptr;         // solids (nullptr: water); density rho_f + hs / h (rho_s - rho_f)
    double rho_f = 1000.0, rho_s = 2650.0;
    double min_depth = 0.02;             // m: shallower is dry for the bodies
};

class Bodies
{
public:
    Bodies();
    ~Bodies();
    Bodies(const Bodies &) = delete;
    Bodies & operator=(const Bodies &) = delete;

    // the terrain (row-major, rows by cols, cell sizes) and buildings (heights above the terrain, empty: none); false
    // with error when Jolt cannot make the shapes
    // buildings_id: the structure of every building cell (-1 or empty: one structure per run of cells along a row)
    bool Init(int rows, int cols, double dx, double dy, const std::vector<double> & z, const std::vector<double> & buildings, int max_bodies = 65536,
              const std::vector<int> & building_ids = {});

    // a structure of boxes (each: centre x, z, half sizes along its axes, base and top heights, the angle of its long
    // axis from north, degrees); returns its id. Boxes of buildings are structures of their own (Init).
    struct Box { double x, z, half_len, half_wid, base, top, angle_deg; };
    int AddStructure(const std::string & name, const std::vector<Box> & boxes);
    std::vector<StructureState> Structures() const;

    int AddBoulder(double x, double z, double diameter, double density = 2650.0);
    int AddLog(double x, double z, double length, double diameter, double direction_deg, double density = 650.0);
    int AddCar(double x, double z, double direction_deg, double mass = 1300.0, double length = 4.2, double width = 1.8, double height = 1.5);
    bool Remove(int id);

    // advances the bodies by dt in sub-steps of at most max_sub (s), with the forces of the fluid (nullptr: none);
    // momentum (kg m/s) taken from the flow per cell is added to dmx, dmz (rows by cols, may be empty: not recorded)
    void Step(double dt, const FluidView * fluid, std::vector<double> * dmx = nullptr, std::vector<double> * dmz = nullptr, double max_sub = 1.0 / 60.0);

    // the footprints of the bodies, and an impulse (N s) given to one (horizontal: x, z)
    std::vector<Footprint> Footprints() const;
    void AddImpulse(int id, double ix, double iz);

    int Count() const;
    int Awake() const;
    BodyState State(int id) const;
    std::vector<BodyState> States() const;
    // the path of a body: the positions every record (x, y, z), from its start
    const std::vector<double> & Path(int id) const;
    double record_every = 1.0;           // s between the points of the paths

    // parameters of the coupling
    double car_float_share = 0.35;       // the share of a car's volume that keeps water out
    double drag_boulder = 0.5, drag_log = 0.8, drag_car = 1.1;
    double friction_ground = 0.6, friction_car = 0.3;

    std::string error;
    double time = 0;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

}
}

#endif // MHBODIES_H
