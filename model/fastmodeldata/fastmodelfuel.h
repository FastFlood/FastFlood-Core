#ifndef FASTMODELFUEL_H
#define FASTMODELFUEL_H

/*
 * Fuels for the fire models from the data of FastHazard (industry practice: standard fuel models of Scott and Burgan
 * 2005 from land cover and climate, as LANDFIRE and the global fuel maps do):
 *  - the climate of the fuels from the WorldClim monthly normals on the cogdata worker (precipitation and mean
 *    temperature, 12 bands each): the annual rain, the mean temperature, and whether the summer is dry (Mediterranean)
 *  - the Scott and Burgan fuel model of every cell (ESA WorldCover land cover in that climate), as codes 101 .. 189
 *  - a flammability 0.01 .. 1 for FastWildfire from the fire line intensity of the fuel model under reference weather
 *    (dead fuels 6, 7, 8 %, herbs as cured as the cell, a mid flame wind of 5 mi/h): fuels that make hot fast fires
 *    weigh more, relative to the most intense model (log scale)
 */

#include <memory>
#include <string>

template<typename T> class GeoMap;
using GeoMapf = GeoMap<float>;

namespace FFFuel
{

// the climate of the fuels on the grid of ref; false with err (then the fuel models take the middle choice)
bool FetchFuelClimate(const std::shared_ptr<GeoMapf> & ref, const std::string & token, const std::string & customurl,
                      std::shared_ptr<GeoMapf> & precip, std::shared_ptr<GeoMapf> & tmean, std::shared_ptr<GeoMapf> & dry_summer, std::string & err);

// the Scott and Burgan codes of the land cover in a climate (the climate maps may be null)
std::shared_ptr<GeoMapf> FuelModelMap(const std::shared_ptr<GeoMapf> & landcover, const std::shared_ptr<GeoMapf> & precip, const std::shared_ptr<GeoMapf> & tmean, const std::shared_ptr<GeoMapf> & dry_summer);

// the flammability of FastWildfire from the fuel models (curing: % per cell, or null for 80 %)
std::shared_ptr<GeoMapf> FlammabilityOfFuelModels(const std::shared_ptr<GeoMapf> & codes, const std::shared_ptr<GeoMapf> & curing_pct);
// the flammability of one fuel model code
double FlammabilityOfFuel(int code, double curing = 0.8);

}

#endif
