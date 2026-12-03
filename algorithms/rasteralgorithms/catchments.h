//
// Created by basti on 07/01/2026.
//
#ifndef CATCHMENTS_H
#define CATCHMENTS_H

#include "demchannel.h"

inline std::shared_ptr<cTMapf> SubCatchmentsFromDInfDrainage(cTMapf * DEM,cTMapf * GradX1, cTMapf *GradX2, cTMapf* GradY1, cTMapf*GradY2, cTMapf*Q, float threshold)
{

  //get outlet points, but dont consider large channel cells
  //
  cTMapf* ret = SubCatchmentIDS(DEM,GradX1,GradX2,GradY1,GradY2,Q,threshold);
  //

  return std::shared_ptr<cTMapf>(ret);
}



#endif //CATCHMENTS_H
