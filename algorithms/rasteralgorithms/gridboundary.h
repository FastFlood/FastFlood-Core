#ifndef GRIDBOUNDARY_H
#define GRIDBOUNDARY_H

#include "map/map.h"

inline void BlockNorth(std::shared_ptr<GeoMapf> DEM, float val)
{
    for(int r = 0; r < DEM->Rows(); r++)
    {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            if(OUTORMV(DEM,r-1,c))
            {
                DEM->data[r][c] = val;
            }
        }
    }
}
inline void BlockEast(std::shared_ptr<GeoMapf> DEM, float val)
{
    for(int r = 0; r < DEM->Rows(); r++)
    {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            if(OUTORMV(DEM,r,c+1))
            {
                DEM->data[r][c] = val;
            }
        }
    }
}
inline void BlockWest(std::shared_ptr<GeoMapf> DEM, float val)
{
    for(int r = 0; r < DEM->Rows(); r++)
    {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            if(OUTORMV(DEM,r,c-1))
            {
                DEM->data[r][c] = val;
            }
        }
    }
}
inline void BlockSouth(std::shared_ptr<GeoMapf> DEM, float val)
{
    for(int r = 0; r < DEM->Rows(); r++)
    {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            if(OUTORMV(DEM,r+1,c))
            {
                DEM->data[r][c] = val;
            }
        }
    }
}


#endif // GRIDBOUNDARY_H
