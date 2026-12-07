//
// Created by basti on 07/01/2026.
//
#ifndef CATCHMENTS_H
#define CATCHMENTS_H

#include "demchannel.h"

inline std::shared_ptr<GeoMapf> SubCatchmentsFromDInfDrainage(GeoMapf * DEM,GeoMapf * GradX1, GeoMapf *GradX2, GeoMapf* GradY1, GeoMapf*GradY2, GeoMapf*Q, float threshold)
{

  //get outlet points, but dont consider large channel cells
  //
  GeoMapf* ret = SubCatchmentIDS(DEM,GradX1,GradX2,GradY1,GradY2,Q,threshold);
  //

  return std::shared_ptr<GeoMapf>(ret);
}



#endif //CATCHMENTS_H
