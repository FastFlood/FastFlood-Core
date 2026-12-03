#ifndef FF_DEMPREPARE_H
#define FF_DEMPREPARE_H

#include <map>
#include <vector>
#include <algorithm>
#include "map/map.h"
#include "../../geospatial/shape/shapefile.h"

/*
 * Generic elevation model processing for model input: river profiles and land masks from vector data.
 */

//one line of the river profile filter (see FFEnforceMonotonicRiverProfiles); adds the river lines that start where this one ends to next_shapes if the end was lowered
inline void FFMonotonicRiverLine(cTMapf * demptr, cTMapf * cellref, LSMShape * s, std::map<int, std::vector<LSMShape*>> &river_start_map, std::vector<LSMShape*> &next_shapes)
{
    int pcount = s->GetVertexCount();

    if (pcount < 2) return;

    bool last_changed = false;
    // Process all segments of the shape
    for(int j = 0; j < pcount - 1; j++) {
        LSMVector2 p1 = s->GetVertex(j);
        LSMVector2 p2 = s->GetVertex(j+1);

        int r0 = std::floor((p1.y - demptr->north())/cellref->cellSizeY());
        int c0 = std::floor((p1.x - demptr->west())/cellref->cellSizeX());
        int r1 = std::floor((p2.y - demptr->north())/cellref->cellSizeY());
        int c1 = std::floor((p2.x - demptr->west())/cellref->cellSizeX());

        int r_prev = r0;
        int c_prev = c0;
        bool found_prev = false;
        Bresenham_Drawline(c0,r0,c1,r1,[&](int c, int r, int cl0, int rl0){
            last_changed = false;
            if (
                c >= 0 && c < demptr->nrCols() && r >= 0 && r < demptr->nrRows()) {
                if (!found_prev)
                {
                    r_prev = r;
                    c_prev = c;
                    found_prev = true;
                }
                float& prev_dem_val = demptr->data[r_prev][c_prev];
                if (pcr::isMV(prev_dem_val)) return true;

                bool is_diagonal_move = (c != c_prev && r != r_prev);

                if (is_diagonal_move) {
                    float& neighbor1_dem = demptr->data[r_prev][c];
                    float& neighbor2_dem = demptr->data[r][c_prev];
                    float& current_dem = demptr->data[r][c];

                    if (!pcr::isMV(neighbor1_dem) && (pcr::isMV(neighbor2_dem) || neighbor1_dem <= neighbor2_dem)) {
                        if (neighbor1_dem > prev_dem_val)
                        {
                            neighbor1_dem = prev_dem_val;
                        }

                        if (!pcr::isMV(current_dem) && current_dem > neighbor1_dem) {

                            last_changed=  true;
                            current_dem = neighbor1_dem;
                        }
                    } else if (!pcr::isMV(neighbor2_dem)) {
                        if (neighbor2_dem > prev_dem_val) neighbor2_dem = prev_dem_val;
                        if (!pcr::isMV(current_dem) && current_dem > neighbor2_dem) {

                            last_changed=  true;
                            current_dem = neighbor2_dem;
                        }

                    }
                } else {
                    float& current_dem = demptr->data[r][c];
                    if (!pcr::isMV(current_dem) && current_dem > prev_dem_val)
                    {
                        last_changed=  true;
                        current_dem = prev_dem_val;

                    }
                }


                r_prev = r;
                c_prev = c;
            }
            return true;
        });
    }



    // After processing the shape, check if its end connects to another shape's start
    if (last_changed) {
        LSMVector2 p_last = s->GetVertex(pcount - 1);
        int r_last = std::floor((p_last.y - demptr->north())/demptr->cellSizeY());
        int c_last = std::floor((p_last.x - demptr->west())/demptr->cellSizeX());

        if (r_last >= 0 && r_last < demptr->nrRows() && c_last >= 0 && c_last < demptr->nrCols()) {
            int last_index = r_last * demptr->nrCols() + c_last;
            auto it = river_start_map.find(last_index);
            if (it != river_start_map.end()) {
                next_shapes.insert(next_shapes.end(), it->second.begin(), it->second.end());
            }
        }
    }

}

/*
 * @brief
 * Remove bridges and other obstacles from river beds: along every detailed river line (attribute is_detaile == "1") of
 * rivers, no cell is higher than the cell before it (for diagonal steps through the lower of the two side neighbours).
 * Lines that start where a lowered line ends are processed again, up to iterations times. demptr is changed, cellref gives
 * the cell size used for the line segments (the elevation model the profiles belong to).
 */
inline void FFEnforceMonotonicRiverProfiles(cTMapf * demptr, cTMapf * cellref, ShapeFile * rivers, int RIVER_FILTER_ITERATIONS = 3)
{
    std::map<int, std::vector<LSMShape*>> river_start_map;
    std::vector<LSMShape*> all_river_shapes;

    // Pre-process all shapes to build the start-point map and a list of all shapes
    for(size_t l = 0; l < rivers->GetLayerCount(); l++) {
        ShapeLayer * lay = rivers->GetLayer(l);
        int is_detailed_idx = lay->GetAttributeIndex("is_detaile");
        if (is_detailed_idx < 0) continue;

        for(size_t i = 0; i < lay->GetFeatureCount(); i++) {
            Feature* f = lay->GetFeature(i);
            std::string is_detailed_val = lay->GetAttributeValue(is_detailed_idx, i);
            if (is_detailed_val != "1") continue;

            for(size_t k = 0; k < f->GetShapeCount(); k++) {
                LSMShape * s = f->GetShape(k);
                if (s->GetType() == LISEM_SHAPE_LINE && s->GetVertexCount() > 0) {
                    all_river_shapes.push_back(s);

                    LSMVector2 p1 = s->GetVertex(0);
                    int r0 = std::floor((p1.y - demptr->north())/demptr->cellSizeY());
                    int c0 = std::floor((p1.x - demptr->west())/demptr->cellSizeX());

                    if (r0 >= 0 && r0 < demptr->nrRows() && c0 >= 0 && c0 < demptr->nrCols()) {
                        int start_index = r0 * demptr->nrCols() + c0;
                        river_start_map[start_index].push_back(s);
                    }
                }
                if (s->GetType() == LISEM_SHAPE_MULTILINE && s->GetVertexCount() > 0) {
                    all_river_shapes.push_back(s);

                    LSMMultiLine * ml = (LSMMultiLine*) s;
                    for (int i2 = 0; i2 < ml->GetLineCount(); i2++) {
                        LSMLine * sl = ml->GetLine(i2);
                        if (sl->GetVertexCount() > 0) {
                            LSMVector2 p1 = sl->GetVertex(0);
                            int r0 = std::floor((p1.y - demptr->north())/demptr->cellSizeY());
                            int c0 = std::floor((p1.x - demptr->west())/demptr->cellSizeX());

                            if (r0 >= 0 && r0 < demptr->nrRows() && c0 >= 0 && c0 < demptr->nrCols()) {
                                int start_index = r0 * demptr->nrCols() + c0;
                                river_start_map[start_index].push_back(s);
                            }
                        }
                    }


                }

            }
        }
    }

    std::vector<LSMShape*> shapes_to_process = all_river_shapes;
    std::vector<LSMShape*> next_shapes;

    for (int iter = 0; iter < RIVER_FILTER_ITERATIONS; ++iter) {
        if (shapes_to_process.empty()) {
            FF::coutI << "No more river shapes to process, stopping." << std::endl;
            break;
        }

        FF::coutI << "River filter iteration " << iter + 1 << "/" << RIVER_FILTER_ITERATIONS << ", processing " << shapes_to_process.size() << " shapes." << std::endl;
        next_shapes.clear();

        for (LSMShape* so : shapes_to_process) {
            LSMShape * s= so;
            if (s->GetType() == LISEM_SHAPE_LINE)
            {
                FFMonotonicRiverLine(demptr,cellref,s,river_start_map,next_shapes);
            }else if (s->GetType() == LISEM_SHAPE_MULTILINE) {

                LSMMultiLine * ml = (LSMMultiLine*) s;
                for (int i2 = 0; i2 < ml->GetLineCount(); i2++) {
                    LSMLine * sl = ml->GetLine(i2);
                    FFMonotonicRiverLine(demptr,cellref,sl,river_start_map,next_shapes);
                }
            }
        }

        // Prepare for the next iteration
        std::sort(next_shapes.begin(), next_shapes.end());
        next_shapes.erase(std::unique(next_shapes.begin(), next_shapes.end()), next_shapes.end());
        shapes_to_process = next_shapes;
    }
}

//set all cells of dem outside the land polygons to missing value (cells not touched by the polygons)
inline void FFMaskDEMOutsideLand(cTMapf * dem, ShapeFile * data_land)
{
    cTMapf * mask_land = dem->GetCopy0();
    Rasterize(mask_land, data_land, "", true, 1.0f, false, false, false);

    for (int r = 0; r < dem->nrRows(); r++)
    {
        for (int c = 0; c < dem->nrCols(); c++)
        {
            if (mask_land->data[r][c] < 0.5f)
            {
                pcr::setMV(dem->data[r][c]);
            }
        }
    }
    delete mask_land;
}

#endif // FF_DEMPREPARE_H
