#ifndef MAPDEFINES_H
#define MAPDEFINES_H


//==========================================================
//              Map and raster structure definitions
//
//Some global definitions related to iteration over,
//and structures of maps and rasters
//such as ldd values, which are defined like the numpad on
//a keyboard, or some related macros
//==========================================================


#define MAPMATH_PI 3.14159f
#define Drc data[r][c]
#define FOR_ROW_COL_MV(map) for(int r = 0; r < map->nrRows(); r++)\
    for (int c = 0; c < map->nrCols(); c++)\
    if(!pcr::isMV(map->data[r][c]))

#define FOR_ROW_COL(map) for(int r = 0; r < map->nrRows(); r++)\
    for (int c = 0; c < map->nrCols(); c++)\

#ifndef SWAPMAP
#define SWAPMAP(x, y) do { GeoMapf * SWAP = x; x = y; y = SWAP; } while (0)
#endif

#define LDD4_VAL_LIST {0,1,2,3,4,5}
#define LDD_VAL_LIST {0,1,2,3,4,5,6,7,8,9}
#define LDD_X_LIST {0, -1, 0, 1, -1, 0, 1, -1, 0, 1}
#define LDD_DIR_LENGTH 10
#define LDD_Y_LIST {0, 1, 1, 1, 0, 0, 0, -1, -1, -1}
//these indices are not the final values, but we convert at the end to be consistent with the 8-dir ldd values
#define LDD4_X_LIST {0, -1, 0, 0, -1, 0}
#define LDD4_DIR_LENGTH 6
#define LDD4_Y_LIST {0, 0, 1, -1, 0, 0}
#define LDD_DIST_DIAG 1.41421356237f
#define LDD4_DIST 1.0f
#define LDD4_DIST_LIST {1.0f,LDD_DIST, LDD_DIST, LDD_DIST,LDD_DIST, 1.0f}
#define LDD_DIST 1.0f
#define LDD_DIST_LIST {1.0f,LDD_DIST_DIAG, LDD_DIST, LDD_DIST_DIAG,LDD_DIST, 1.0f, LDD_DIST,LDD_DIST_DIAG, LDD_DIST, LDD_DIST_DIAG }
#define LDD_PIT 5
#define LDD_FLAT 0
#define LDD4_PIT 5
#define LDD4_FLAT 0
#define LDD_MAKE_TEMP(x) (x + LDD_DIR_LENGTH)
#define LDD_MAKE_ACTUAL(x) (x - LDD_DIR_LENGTH)
#define LDD_IS_ACTUAL(x) ((x> 0 && x < LDD_DIR_LENGTH) ? true : false)
#define LDD_IS_TEMP(x) (!(x < LDD_DIR_LENGTH) ? true : false)
#define INSIDE(map, r, c) (r>=0 && r<map->data.nr_rows() && c>=0 && c<map->data.nr_cols())
// check if cell From flows to To
#define FLOWS_TO(ldd, rFrom, cFrom, rTo, cTo) \
    ( ldd != 0 && rFrom >= 0 && cFrom >= 0 && rFrom+dy[ldd]==rTo && cFrom+dx[ldd]==cTo )
#define LDD4_MAKE_TEMP(x) (x + LDD4_DIR_LENGTH)
#define LDD4_MAKE_ACTUAL(x) (x - LDD4_DIR_LENGTH)
#define LDD4_IS_ACTUAL(x) ((x> 0 && x < LDD4_DIR_LENGTH) ? true : false)
#define LDD4_IS_TEMP(x) (!(x < LDD4_DIR_LENGTH) ? true : false)
#define INSIDE4(map, r, c) (r>=0 && r<map->data.nr_rows() && c>=0 && c<map->data.nr_cols())
// check if cell From flows to To
#define FLOWS4_TO(ldd, rFrom, cFrom, rTo, cTo) \
    ( ldd != 0 && rFrom >= 0 && cFrom >= 0 && rFrom+dy[ldd]==rTo && cFrom+dx[ldd]==cTo )
/// linked list structure for network in kin wave





#endif // MAPDEFINES_H
