#ifndef FF_LDDH
#define FF_LDDH

/*
 * Walks over drainage networks, and statistics of areas (Clump, MapArea...)
 *
 * A walk visits the cells that drain into a cell (upstream) with a stack of cells still to visit: the cell added last
 * is visited next, so a walk goes up one branch to its end before it goes on with the next one.
 */

#include <vector>
#include "../common/defines.h"
#include "map/map.h"

// a cell of a grid: its row and its column
struct FHCellRC
{
    int r;
    int c;
};

// the cells still to visit in a walk over a network
using FHCellStack = std::vector<FHCellRC>;

// one step of a walk upstream over the faces of the cells: the cell on top of the stack is taken away, and the cells
// around it whose water goes into it (by the gradients of their faces: GradX1 and GradX2 the west and east faces,
// GradY1 and GradY2 the north and south faces) and that are not in visited yet are added, in the order west, east,
// north, south
inline void FHStepUpstreamByFaces(GeoMapf * GradX1, GeoMapf * GradX2, GeoMapf * GradY1, GeoMapf * GradY2, GeoMapf * visited, FHCellStack & stack)
{
    if(stack.empty())
    {
        return;
    }
    const FHCellRC at = stack.back();
    stack.pop_back();
    const float slope_min = 1e-12f;
    auto open = [visited](int r, int c){ return INSIDE(visited,r,c) && pcr::isMV(visited->data[r][c]); };
    //west: water goes east, over its east face
    if(open(at.r,at.c - 1))
    {
        float g = GradX2->data[at.r][at.c - 1];
        if(!pcr::isMV(g) && g > slope_min) stack.push_back({at.r,at.c - 1});
    }
    //east: water goes west, over its west face
    if(open(at.r,at.c + 1))
    {
        float g = GradX1->data[at.r][at.c + 1];
        if(!pcr::isMV(g) && g < -slope_min) stack.push_back({at.r,at.c + 1});
    }
    //north: water goes south
    if(open(at.r - 1,at.c))
    {
        float g = GradY2->data[at.r - 1][at.c];
        if(!pcr::isMV(g) && g > slope_min) stack.push_back({at.r - 1,at.c});
    }
    //south: water goes north
    if(open(at.r + 1,at.c))
    {
        float g = GradY1->data[at.r + 1][at.c];
        if(!pcr::isMV(g) && g < -slope_min) stack.push_back({at.r + 1,at.c});
    }
}

// one step of a walk over a region of nearly equal values: the cell on top of the stack is taken away, and the 8 cells
// around it whose value differs less than tolerance from its value and that are not in visited yet are added (in the
// order of the ldd directions 1 to 9)
inline void FHStepToSimilarNeighbours(GeoMapf * values, GeoMapf * visited, float tolerance, FHCellStack & stack)
{
    if(stack.empty())
    {
        return;
    }
    const FHCellRC at = stack.back();
    stack.pop_back();
    static const int around_c[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
    static const int around_r[8] = {1, 1, 1, 0, 0, -1, -1, -1};
    const float here = values->data[at.r][at.c];
    for(int k = 0; k < 8; k++)
    {
        int r = at.r + around_r[k], c = at.c + around_c[k];
        if(!INSIDE(values,r,c) || pcr::isMV(values->data[r][c]))
        {
            continue;
        }
        if(std::fabs(values->data[r][c] - here) < tolerance && pcr::isMV(visited->data[r][c]))
        {
            stack.push_back({r,c});
        }
    }
}

// the regions of connected cells (8 neighbours) whose neighbouring values differ less than threshold, numbered from 1
// (adjust_threshold: kept for the callers, the regions are the same)
inline GeoMapf * Clump(GeoMapf * Other, float threshold = 0.0, bool adjust_threshold = false)
{
    (void)(adjust_threshold);
    //MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(nullptr, Other->data.nr_cols(), Other->data.nr_rows(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());//std::move(raster_data),Other->projectionstring(),"");

    for(int ro = 0; ro < map->data.nr_rows();ro++)
    {
        for(int co = 0; co < map->data.nr_cols();co++)
        {
            pcr::setMV(map->data[ro][co]);
        }
    }

    int classn = 1;

    for(int ro = 0; ro < map->data.nr_rows();ro++)
    {
        for(int co = 0; co < map->data.nr_cols();co++)
        {


            if(!pcr::isMV(Other->data[ro][co]) && pcr::isMV(map->data[ro][co]))
            {
                {
                    //(the region of nearly equal values around this cell gets the next class)
                    FHCellStack stack = {{ro,co}};
                    while(!stack.empty())
                    {
                        const FHCellRC at = stack.back();
                        map->data[at.r][at.c] = classn;
                        FHStepToSimilarNeighbours(Other,map,threshold,stack);
                    }
                    classn++;
                }

            }

        }
    }

    return map;

}






inline GeoMapf * MapAreaArea(GeoMapf * Other)
{


    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMap(std::move(raster_data),Other->projectionstring(),"");

    std::vector<int> classes;
    std::vector<float> vals;

    float cellarea = std::fabs(map->cellSizeX() * map->cellSizeY());

    //we need to find averages for each class
    //first, we find all the classes
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                bool found = false;
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        found = true;
                        break;
                    }

                }

                if(found)
                {
                    vals.at(i) += cellarea;
                }else
                {
                    i = classes.size();
                    classes.push_back(class_current);
                    vals.push_back(0.0);
                    vals.at(i) += cellarea;
                }
            }

        }
    }

    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        break;
                    }

                }
                map->data[r][c] = vals.at(i);
            }else {
                pcr::setMV(map->data[r][c]);
            }
        }
    }

    return map;

}

inline GeoMapf * MapAreaTotal(GeoMapf * Other,GeoMapf * Other2)
{

    /*if(!(Other->data.nr_rows() ==  Other2->data.nr_rows() && Other->data.nr_cols() == Other2->data.nr_cols()))
    {
        FH_ERROR_MSG("Numbers of rows and column do not match");
        throw -1;
    }*/

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMap(std::move(raster_data),Other->projectionstring(),"");

    std::vector<int> classes;
    std::vector<float> vals;

    float cellarea = map->cellSize() * map->cellSize();

    //we need to find averages for each class
    //first, we find all the classes
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                bool found = false;
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        found = true;
                        break;
                    }

                }

                if(found)
                {
                    vals.at(i) += Other2->data[r][c];
                }else
                {
                    i = classes.size();
                    classes.push_back(class_current);
                    vals.push_back(0.0);
                    vals.at(i) += Other2->data[r][c];
                }
            }

        }
    }

    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        break;
                    }

                }
                map->data[r][c] = vals.at(i);
            }else {
                pcr::setMV(map->data[r][c]);
            }
        }
    }

    return map;


}
inline GeoMapf * MapAreaAverage(GeoMapf * Other,GeoMapf * Other2)
{

    /*if(!(Other->data.nr_rows() ==  Other2->data.nr_rows() && Other->data.nr_cols() == Other2->data.nr_cols()))
    {
        FH_ERROR_MSG("Numbers of rows and column do not match");
        throw -1;
    }*/

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMap(std::move(raster_data),Other->projectionstring(),"");

    std::vector<int> classes;
    std::vector<float> vals;
    std::vector<float> ns;

    float cellarea = map->cellSize() * map->cellSize();

    //we need to find averages for each class
    //first, we find all the classes
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                bool found = false;
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        found = true;
                        break;
                    }

                }

                if(found)
                {
                    vals.at(i) += Other2->data[r][c];
                    ns.at(i) += 1.0f;
                }else
                {
                    i = classes.size();
                    classes.push_back(class_current);
                    vals.push_back(0.0);
                    ns.push_back(0.0);
                    vals.at(i) += Other2->data[r][c];
                    ns.at(i) += 1.0f;
                }
            }

        }
    }

    for(int i= 0; i < classes.size(); i++)
    {
            vals.at(i) = vals.at(i)/std::max(1.0f,ns.at(i));
    }

    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        break;
                    }

                }
                map->data[r][c] = vals.at(i);
            }else {
                pcr::setMV(map->data[r][c]);
            }
        }
    }

    return map;


}


inline GeoMapf* MapAreaVariance(GeoMapf * Other,GeoMapf * Other2)
{
    /*if(!(Other->data.nr_rows() ==  Other2->data.nr_rows() && Other->data.nr_cols() == Other2->data.nr_cols()))
    {
        FH_ERROR_MSG("Numbers of rows and column do not match");
        throw -1;
    }*/

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMap(std::move(raster_data),Other->projectionstring(),"");

    std::vector<int> classes;
    std::vector<float> vals;
    std::vector<float> variances;
    std::vector<float> ns;

    float cellarea = map->cellSize() * map->cellSize();

    //we need to find averages for each class
    //first, we find all the classes
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                bool found = false;
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        found = true;
                        break;
                    }

                }

                if(found)
                {
                    vals.at(i) += Other2->data[r][c];
                    ns.at(i) += 1.0f;
                }else
                {
                    i = classes.size();
                    classes.push_back(class_current);
                    vals.push_back(0.0);
                    ns.push_back(0.0);
                    variances.push_back(0.0);
                    vals.at(i) += Other2->data[r][c];
                    ns.at(i) += 1.0f;
                }
            }

        }
    }

    for(int i= 0; i < classes.size(); i++)
    {
            vals.at(i) = vals.at(i)/std::max(1.0f,ns.at(i));
    }


    //we need to find averages for each class
    //first, we find all the classes
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                bool found = false;
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        found = true;
                        break;
                    }

                }

                if(found)
                {
                    float mean = vals.at(i);
                    variances.at(i) += (Other2->data[r][c] - mean) * (Other2->data[r][c] - mean);

                }
            }

        }
    }

    for(int i= 0; i < classes.size(); i++)
    {
            variances.at(i) = variances.at(i)/std::max(1.0f,ns.at(i));
    }

    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        break;
                    }

                }
                map->data[r][c] = variances.at(i);
            }else {
                pcr::setMV(map->data[r][c]);
            }
        }
    }

    return map;


}

inline GeoMapf * MapAreaMaximum(GeoMapf * Other,GeoMapf * Other2)
{

    /*if(!(Other->data.nr_rows() ==  Other2->data.nr_rows() && Other->data.nr_cols() == Other2->data.nr_cols()))
    {
        FH_ERROR_MSG("Numbers of rows and column do not match");
        throw -1;
    }*/

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMap(std::move(raster_data),Other->projectionstring(),"");

    std::vector<int> classes;
    std::vector<float> vals;

    float cellarea = map->cellSize() * map->cellSize();

    //we need to find averages for each class
    //first, we find all the classes
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                bool found = false;
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        found = true;
                        break;
                    }

                }

                if(found)
                {
                    vals.at(i) = std::max(vals.at(i),Other2->data[r][c]);
                }else
                {
                    i = classes.size();
                    classes.push_back(class_current);
                    vals.push_back(-1e30);
                    vals.at(i) = std::max(vals.at(i),Other2->data[r][c]);
                }
            }

        }
    }

    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        break;
                    }

                }
                map->data[r][c] = vals.at(i);
            }else {
                pcr::setMV(map->data[r][c]);
            }
        }
    }

    return map;


}
inline GeoMapf * MapAreaMinimum(GeoMapf * Other,GeoMapf * Other2)
{
    /*if(!(Other->data.nr_rows() ==  Other2->data.nr_rows() && Other->data.nr_cols() == Other2->data.nr_cols()))
    {
        FH_ERROR_MSG("Numbers of rows and column do not match");
        throw -1;
    }*/

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMap(std::move(raster_data),Other->projectionstring(),"");

    std::vector<int> classes;
    std::vector<float> vals;

    float cellarea = map->cellSize() * map->cellSize();

    //we need to find averages for each class
    //first, we find all the classes
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                bool found = false;
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        found = true;
                        break;
                    }

                }

                if(found)
                {
                    vals.at(i)  = std::min(vals.at(i),Other2->data[r][c]);
                }else
                {
                    i = classes.size();
                    classes.push_back(class_current);
                    vals.push_back(1e30);
                    vals.at(i)  = std::min(vals.at(i),Other2->data[r][c]);
                }
            }

        }
    }

    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]))
            {
                int class_current = (int)Other->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        break;
                    }

                }
                map->data[r][c] = vals.at(i);
            }else {
                pcr::setMV(map->data[r][c]);
            }
        }
    }

    return map;

}

#endif // FF_LDDH
