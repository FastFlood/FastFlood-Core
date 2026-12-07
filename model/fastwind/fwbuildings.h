#ifndef FWBUILDINGS_H
#define FWBUILDINGS_H

/*
 * Buildings at the resolution of the model (FastWind).
 *
 * At a fine resolution every building is an obstacle: the flow goes around and over it. At a coarse resolution the
 * buildings of a town touch each other in the grid (the gaps between them are smaller than a cell) and become one solid
 * block: no wind in the whole town, and no flow through its streets. Here every building (a connected group of cells
 * of the building height map) is either
 *   - an obstacle: when the grid resolves it: at least 3 cells across (a block of 3 x 3 cells inside it), not larger
 *     than one building can be (max_building_area), and compact (it fills at least min_fill of its bounding box; the
 *     buildings of a town that touch in the grid make a sprawling shape that does not); or
 *   - part of the urban canopy: not an obstacle, but its plan area and height go into the urban morphology of the model
 *     (Macdonald roughness, displacement height and the canopy profile below roof height), so the wind in the town is
 *     slowed as by its buildings, without solid blocks.
 * Data that cannot show single buildings (gridded building heights, bh_gridded) is all canopy. Its plan area fraction
 * is estimated from the data at hand, at the resolution of the model (no finer data is read or drawn):
 *   lambda_p = clamp(urban_plan_fraction x s, min_plan_fraction, urban_plan_fraction)
 *   s        = the share of built-up land use (ESA WorldCover class 50, center sampled in the grid) within
 *              density_radius of the cell (at least its 8 neighbours); without a land use map the share of cells with
 *              buildings
 * urban_plan_fraction is the built part of fully built-up land (about 0.3 to 0.45 in most towns): a town centre keeps
 * it, a village or scattered houses in fields or trees (a few built-up samples, or none) get a few percent, and the
 * model treats such sparse buildings by their roughness only (no canopy, fastwind.h).
 * Buildings drawn as footprints (center sampled in the grid) count as built where the center of a cell is in them,
 * which averages to their plan area fraction over the neighbourhood of the morphology.
 * Cells that the user changed (adaptations, barriers, windmills: forced) always stay obstacles.
 * At resolve_dx or finer nothing changes: all buildings are obstacles, as the model was validated.
 */

#include <vector>
#include <memory>
#include <cmath>
#include <algorithm>
#include "../../geospatial/map/map.h"

struct FWBuildingOptions
{
    float resolve_dx = 5.0f;              // at this cell size or finer every building is an obstacle (m)
    float max_building_area = 25000.0f;   // a group of cells larger than this is not one building (m2)
    float min_fill = 0.45f;               // a building fills at least this part of its bounding box
    float plan_fraction = 0.35f;          // the built part of fully built-up land (gridded building heights)
    float min_plan_fraction = 0.02f;      // a cell with buildings in the gridded data has at least this
    float density_radius = 100.0f;        // radius (m) of the neighbourhood for the share of built-up land
    float min_height = 2.0f;              // lower is not a building (as the urban morphology of the model)
};

struct FWBuildingSplit
{
    std::shared_ptr<GeoMapf> obstacles;    // the building heights of the buildings that are obstacles (for in_BH)
    std::shared_ptr<GeoMapf> plan;         // the plan area fraction of buildings in every cell (all buildings)
    std::shared_ptr<GeoMapf> height;       // their height
    int n_obstacle = 0, n_canopy = 0;     // buildings (groups of cells)
    bool split = false;                   // false: all buildings are obstacles (fine resolution)
    float mean_plan = 0.0f;               // gridded: the mean plan fraction of the built cells
    bool plan_from_lu = false;            // gridded: estimated from the land use (else from the building cells)
};

// bh: the building heights; before: the building heights before the user changed them (adaptations, barriers,
// windmills): cells that differ are obstacles whatever their size (nullptr: none); gridded: heights of a grid of
// building data (no single buildings); lu: the land use (ESA WorldCover classes) on the same grid, for the density
// of gridded buildings (nullptr: from the building cells)
inline FWBuildingSplit FWSplitBuildings(const GeoMapf * bh, const GeoMapf * forced, bool gridded, const FWBuildingOptions & o,
                                        const GeoMapf * lu = nullptr)
{
    FWBuildingSplit s;
    if (bh == nullptr) return s;
    const int nr = bh->nrRows(), nc = bh->nrCols();
    const double dx = std::fabs(bh->cellSizeX()), dy = std::fabs(bh->cellSizeY());
    s.obstacles = std::shared_ptr<GeoMapf>(bh->GetCopy());
    if (std::max(dx, dy) <= o.resolve_dx && !gridded) return s;
    s.split = true;
    s.plan = bh->GetCopySP0();
    s.height = bh->GetCopySP0();
    auto at = [&](int r, int c) -> float { float v = bh->data[r][c]; return (std::isfinite(v) && !pcr::isMV(v)) ? v : 0.0f; };
    auto built = [&](int r, int c) { return r >= 0 && c >= 0 && r < nr && c < nc && at(r, c) > o.min_height; };
    auto is_forced = [&](int r, int c)
    {
        if (forced == nullptr) return false;
        float f = forced->data[r][c];
        return std::isfinite(f) && !pcr::isMV(f) && std::fabs(f - at(r, c)) > 0.01f;
    };
    // groups of cells (4 connected), each a building
    std::vector<int> label((size_t)(nr) * nc, -1);
    std::vector<int> stack;
    std::vector<int> cells;
    int next = 0;
    for (int r0 = 0; r0 < nr; r0++) {
        for (int c0 = 0; c0 < nc; c0++) {
            if (!built(r0, c0) || label[(size_t)(r0) * nc + c0] >= 0) continue;
            int id = next++;
            cells.clear();
            stack.assign(1, r0 * nc + c0);
            label[(size_t)(r0) * nc + c0] = id;
            int rmin = r0, rmax = r0, cmin = c0, cmax = c0;
            bool core = false, any_forced = false;
            while (!stack.empty()) {
                int k = stack.back();
                stack.pop_back();
                cells.push_back(k);
                int r = k / nc, c = k % nc;
                rmin = std::min(rmin, r); rmax = std::max(rmax, r); cmin = std::min(cmin, c); cmax = std::max(cmax, c);
                if (is_forced(r, c)) any_forced = true;
                //(3 cells across: the cell and its 8 neighbours are all built)
                if (!core) {
                    bool all = true;
                    for (int dr = -1; dr <= 1 && all; dr++) for (int dc = -1; dc <= 1 && all; dc++) all = built(r + dr, c + dc);
                    core = all;
                }
                const int nb[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                for (const auto & d : nb) {
                    int rr = r + d[0], cc = c + d[1];
                    if (!built(rr, cc)) continue;
                    size_t kk = (size_t)(rr) * nc + cc;
                    if (label[kk] >= 0) continue;
                    label[kk] = id;
                    stack.push_back(rr * nc + cc);
                }
            }
            double area = (double)(cells.size()) * dx * dy;
            double box = (double)(rmax - rmin + 1) * (cmax - cmin + 1);
            double fill = (double)(cells.size()) / std::max(1.0, box);
            bool obstacle = any_forced || (!gridded && core && area <= o.max_building_area && fill >= o.min_fill);
            if (obstacle) s.n_obstacle++; else s.n_canopy++;
            for (int k : cells) {
                int r = k / nc, c = k % nc;
                float h = at(r, c);
                s.height->data[r][c] = h;
                //(an obstacle fills its cells; a building of the canopy its plan fraction)
                s.plan->data[r][c] = obstacle ? 1.0f : (gridded ? o.plan_fraction : 1.0f);
                if (!obstacle && !is_forced(r, c)) s.obstacles->data[r][c] = 0.0f;
            }
        }
    }
    // cells lower than a building (0 to min_height: the low values of gridded heights, or buildings of unknown height
    // drawn at 2 m) are not in any group above, and stayed in the obstacles: in the lowest layer they blocked the wind
    // completely (a 2 m layer), around every village. When buildings are split they are no obstacles (as they are no
    // canopy either), unless the user put them there
    for (int r = 0; r < nr; r++) for (int c = 0; c < nc; c++) {
        float h = at(r, c);
        if (h > 0.0f && h <= o.min_height && !is_forced(r, c)) s.obstacles->data[r][c] = 0.0f;
    }
    // gridded heights: the plan fraction from the share of built-up land around the cell (see the top)
    if (gridded) {
        const bool use_lu = lu != nullptr && lu->nrRows() == nr && lu->nrCols() == nc;
        auto flag = [&](int r, int c) -> int {
            if (!use_lu) return built(r, c) ? 1 : 0;
            float v = lu->data[r][c];
            return (std::isfinite(v) && !pcr::isMV(v) && std::lround(v) == 50) ? 1 : 0;
        };
        std::vector<int> S((size_t)(nr + 1) * (nc + 1), 0);
        auto id = [&](int r, int c) { return (size_t)(r) * (nc + 1) + c; };
        for (int r = 0; r < nr; r++) for (int c = 0; c < nc; c++)
            S[id(r + 1, c + 1)] = S[id(r, c + 1)] + S[id(r + 1, c)] - S[id(r, c)] + flag(r, c);
        const int rw = std::max(1, (int)(std::lround(o.density_radius / std::max(1e-3, std::max(dx, dy)))));
        double sum = 0.0;
        int n = 0;
        for (int r = 0; r < nr; r++) {
            for (int c = 0; c < nc; c++) {
                float p = s.plan->data[r][c];
                if (!(p > 0.0f && p < 1.0f)) continue;
                int r0 = std::max(0, r - rw), r1 = std::min(nr, r + rw + 1), c0 = std::max(0, c - rw), c1 = std::min(nc, c + rw + 1);
                int k = S[id(r1, c1)] - S[id(r0, c1)] - S[id(r1, c0)] + S[id(r0, c0)];
                float share = (float)(k) / (float)(std::max(1, (r1 - r0) * (c1 - c0)));
                float lp = std::max(o.min_plan_fraction, std::min(o.plan_fraction, o.plan_fraction * share));
                s.plan->data[r][c] = lp;
                sum += lp;
                n++;
            }
        }
        s.mean_plan = n > 0 ? (float)(sum / n) : 0.0f;
        s.plan_from_lu = use_lu;
    }
    return s;
}

// ------------------------------------------------------------------------------------------------
// POROSITY of buildings whose gaps the grid does not resolve.
// Buildings are center sampled in the grid: a gap between two buildings that is narrower than about a cell disappears,
// and a street of one or two cells is a channel the flow solver can barely push air through, so a dense town of small
// buildings blocks nearly all wind while in reality air flows through its alleys, yards and streets. A building cell
// on such a gap gets a porosity: the part of the cell that is in reality open air, so that it blocks
// BBF x (1 - porosity) of the layer instead of all of it.
//   porosity = r x (1 - lambda_p)
//   r        = clamp((N - w) / (N - 2), 0, 1)      how badly the gap it borders is resolved
//   w        = the width (cells) of the narrowest gap the cell borders: the local thickness of the open space (the
//              largest disk of open cells that contains the open neighbour, 2 x its radius): 2 for an alley of one or
//              two cells, 4 for three or four, large for a square or a field
//   N        = the gap width (cells) from which the flow through a gap is resolved (6: five to six cells)
//   lambda_p = the plan area fraction of buildings in the 5 x 5 cells around it (center sampling keeps the built area
//              on average: the sub-cell gaps that vanished are in 1 - lambda_p)
// So a building in the open, or along wide streets, stays solid exactly as before (also the interior of a building,
// which borders no gap), and a block of small houses with alleys of one cell becomes about half porous.
// ------------------------------------------------------------------------------------------------
inline std::shared_ptr<GeoMapf> FWBuildingPorosity(const GeoMapf * bh, float min_height = 2.0f, float resolved_cells = 6.0f, float multiplier = 1.0f)
{
    if (bh == nullptr || multiplier <= 0.0f) return nullptr;
    const int nr = bh->nrRows(), nc = bh->nrCols();
    std::shared_ptr<GeoMapf> por = bh->GetCopySP0();
    std::vector<char> b((size_t)(nr) * nc, 0);
    size_t nb = 0;
    for (int r = 0; r < nr; r++) for (int c = 0; c < nc; c++) {
        float v = bh->data[r][c];
        bool built = std::isfinite(v) && !pcr::isMV(v) && v > min_height;
        b[(size_t)(r) * nc + c] = built ? 1 : 0;
        if (built) nb++;
    }
    if (nb == 0) return por;
    const float N = std::max(3.0f, resolved_cells);
    // distance (cells) of every open cell to the nearest building (1 next to it): chamfer distance (1, sqrt 2)
    const float big = 1e9f, d1 = 1.0f, d2 = 1.41421356f;
    std::vector<float> d((size_t)(nr) * nc, big);
    for (size_t k = 0; k < d.size(); k++) if (b[k]) d[k] = 0.0f;
    auto at = [&](int r, int c) -> float { return (r < 0 || c < 0 || r >= nr || c >= nc) ? big : d[(size_t)(r) * nc + c]; };
    for (int r = 0; r < nr; r++) for (int c = 0; c < nc; c++) {
        float & v = d[(size_t)(r) * nc + c];
        v = std::min({v, at(r - 1, c) + d1, at(r, c - 1) + d1, at(r - 1, c - 1) + d2, at(r - 1, c + 1) + d2});
    }
    for (int r = nr - 1; r >= 0; r--) for (int c = nc - 1; c >= 0; c--) {
        float & v = d[(size_t)(r) * nc + c];
        v = std::min({v, at(r + 1, c) + d1, at(r, c + 1) + d1, at(r + 1, c + 1) + d2, at(r + 1, c - 1) + d2});
    }
    // the local thickness of the open space: every open cell is in the largest open disk that contains it (radii up to
    // N + 1 cells: wider is resolved anyway)
    std::vector<float> thick((size_t)(nr) * nc, 0.0f);
    const float rmax = N + 1.0f;
    for (int r = 0; r < nr; r++) {
        for (int c = 0; c < nc; c++) {
            if (b[(size_t)(r) * nc + c]) continue;
            float dq = std::min(d[(size_t)(r) * nc + c], rmax);
            float val = 2.0f * dq;
            int ri = (int)(std::ceil(dq)) - 1;
            for (int dr = -ri; dr <= ri; dr++) {
                for (int dc = -ri; dc <= ri; dc++) {
                    if ((float)(dr * dr + dc * dc) >= dq * dq) continue;
                    int rr = r + dr, cc = c + dc;
                    if (rr < 0 || cc < 0 || rr >= nr || cc >= nc) continue;
                    float & t = thick[(size_t)(rr) * nc + cc];
                    t = std::max(t, val);
                }
            }
        }
    }
    for (int r = 0; r < nr; r++) {
        for (int c = 0; c < nc; c++) {
            if (!b[(size_t)(r) * nc + c]) continue;
            // the narrowest gap it borders (its 4 neighbours that are open; else the diagonal ones)
            float w = big;
            const int n4[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            const int nd[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
            for (const auto & o : n4) {
                int rr = r + o[0], cc = c + o[1];
                if (rr < 0 || cc < 0 || rr >= nr || cc >= nc || b[(size_t)(rr) * nc + cc]) continue;
                w = std::min(w, thick[(size_t)(rr) * nc + cc]);
            }
            if (w >= big) {
                for (const auto & o : nd) {
                    int rr = r + o[0], cc = c + o[1];
                    if (rr < 0 || cc < 0 || rr >= nr || cc >= nc || b[(size_t)(rr) * nc + cc]) continue;
                    w = std::min(w, thick[(size_t)(rr) * nc + cc]);
                }
            }
            //(it borders no gap: inside a building)
            if (w >= big) continue;
            float res = std::max(0.0f, std::min(1.0f, (N - w) / (N - 2.0f)));
            if (res <= 0.0f) continue;
            int n = 0, built = 0;
            for (int dr = -2; dr <= 2; dr++) for (int dc = -2; dc <= 2; dc++) {
                int rr = r + dr, cc = c + dc;
                if (rr < 0 || cc < 0 || rr >= nr || cc >= nc) continue;
                n++;
                if (b[(size_t)(rr) * nc + cc]) built++;
            }
            float lp = n > 0 ? (float)(built) / n : 1.0f;
            por->data[r][c] = std::max(0.0f, std::min(0.9f, multiplier * res * (1.0f - lp)));
        }
    }
    return por;
}

// the wind on the roof for the layers that are inside an obstacle (no air there): the wind of the first layer above
// the building, at that place. out: the maps of every layer (velocity components, gusts); bh: the obstacles (grid of
// layer 0); a cell of a coarser layer is inside when at least 90 % of the cells under it are buildings above the layer
inline void FWRoofOutput(std::vector<std::vector<std::shared_ptr<GeoMapf>> *> outs, const std::vector<float> & layers_z, const GeoMapf * bh, const GeoMapf * porosity = nullptr)
{
    if (bh == nullptr || outs.empty() || outs[0] == nullptr || outs[0]->empty()) return;
    const std::vector<std::shared_ptr<GeoMapf>> & ref = *outs[0];
    const int nl = (int)(std::min(ref.size(), layers_z.size()));
    auto h0 = [&](int r, int c) -> float
    {
        if (r < 0 || c < 0 || r >= bh->nrRows() || c >= bh->nrCols()) return 0.0f;
        float v = bh->data[r][c];
        //(a porous building cell has air in it: its own wind, the average of the cell)
        if (porosity != nullptr && r < porosity->nrRows() && c < porosity->nrCols() && porosity->data[r][c] >= 0.1f) return 0.0f;
        return (std::isfinite(v) && !pcr::isMV(v)) ? v : 0.0f;
    };
    // the value of a layer at a place (the cell of its grid)
    auto sample = [](const GeoMapf * m, double x, double y, float & v)
    {
        int r = (int)(std::floor((y - m->north()) / m->cellSizeY())), c = (int)(std::floor((x - m->west()) / m->cellSizeX()));
        if (r < 0 || c < 0 || r >= m->nrRows() || c >= m->nrCols()) return false;
        v = m->data[r][c];
        return std::isfinite(v) && !pcr::isMV(v);
    };
    for (int i = 0; i < nl; i++) {
        const GeoMapf * mi = ref[i].get();
        if (mi == nullptr) continue;
        float z = layers_z[i];
        // the cells of layer 0 under a cell of this layer
        int sr = std::max(1, (int)(std::lround(std::fabs(mi->cellSizeY() / bh->cellSizeY()))));
        int sc = std::max(1, (int)(std::lround(std::fabs(mi->cellSizeX() / bh->cellSizeX()))));
        for (int r = 0; r < mi->nrRows(); r++) {
            for (int c = 0; c < mi->nrCols(); c++) {
                double x = mi->west() + (c + 0.5) * mi->cellSizeX(), y = mi->north() + (r + 0.5) * mi->cellSizeY();
                int r0 = (int)(std::floor((y - bh->north()) / bh->cellSizeY())) - sr / 2;
                int c0 = (int)(std::floor((x - bh->west()) / bh->cellSizeX())) - sc / 2;
                int n = 0, in = 0;
                float hmax = 0.0f;
                for (int dr = 0; dr < sr; dr++) for (int dc = 0; dc < sc; dc++) {
                    float h = h0(r0 + dr, c0 + dc);
                    n++;
                    if (h > z) in++;
                    hmax = std::max(hmax, h);
                }
                if (n == 0 || in < 0.9 * n) continue;
                // the first layer above the roof
                int k = i + 1;
                while (k < nl && layers_z[k] <= hmax) k++;
                if (k >= nl) continue;
                for (auto * o : outs) {
                    if (o == nullptr || (int)(o->size()) <= k || !(*o)[i] || !(*o)[k]) continue;
                    float v;
                    if (sample((*o)[k].get(), x, y, v)) (*o)[i]->data[r][c] = v;
                }
            }
        }
    }
}

#endif // FWBUILDINGS_H
