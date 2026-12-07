#ifndef FHGISMORE_H
#define FHGISMORE_H

/*
 * More terrain, landscape, classification, interpolation and climate tools, on the algorithms of algorithms/ (which
 * work on plain grids, fhalg::Grid):
 *  - ConvergenceIndex, ValleyBottomFlatness (MrVBF and MrRTF)
 *  - LandscapeMetrics, LandscapeWindow (patches, diversity; as r.li)
 *  - GaussianMixture (as i.gensigset / i.cluster), ContextualClassification (in the spirit of i.smap), FuzzyRules
 *    (as r.fuzzy.system)
 *  - CostWeightedInterpolation (as v.surf.icw), VisibilityNetwork
 *  - ReferenceET (FAO-56 Penman-Monteith; as r.evapo.pm)
 *  - (fhvectoroverlay.cpp) Union, SymmetricDifference, Identity, Uncovered, CleanPolygons, GeneralizeCoverage
 */

#include "fhgisutil.h"
#include "../algorithms/grid.h"

namespace fhgis
{

// a map to a grid (cell sizes in meters) and back
inline fhalg::Grid GridOf(const GeoMapf * m)
{
    fhalg::Grid g;
    g.rows = m->nrRows(); g.cols = m->nrCols();
    CellMeters(m,g.dx,g.dy);
    g.v.resize((size_t)(g.rows) * g.cols);
    for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++) { float v = m->data[r][c]; g.v[(size_t)(r) * g.cols + c] = IsMV(v)? fhalg::NaNf() : v; }
    return g;
}

inline GeoMapf * MapOf(const fhalg::Grid & g, const GeoMapf * like)
{
    GeoMapf * m = NewMV(like);
    for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++) { float v = g.at(r,c); if(std::isfinite(v)) m->data[r][c] = v; }
    return m;
}

}

void FHRegisterGisMoreTools();
void FHRegisterVectorOverlayTools();
void FHRegisterFireTools();

#endif
