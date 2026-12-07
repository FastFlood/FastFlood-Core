#ifndef VELCOR_H
#define VELCOR_H

extern "C"
{
inline GeoMapf * WindowDistributeWRDir(GeoMapf  *Other, GeoMapf  *sx,GeoMapf  *sy,GeoMapf * WindowSizeL,GeoMapf * WindowSizeR, GeoMapf * WindowW ,float dx)
{

    GeoMapf * map = Other->GetCopy0();
    GeoMapf * mapw = Other->GetCopy0();

   for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]) )
            {
                pcr::setMV(map->data[r][c]);
            }else
            {

                float sizel = std::max(1e-12f,WindowSizeL->data[r][c]);
                float sizer = std::max(1e-12f,WindowSizeR->data[r][c]);
                
                int cells = std::min(100.f,std::max(1.0f,std::max(sizel,sizer)/dx));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = Other->data[r][c];
                float w = WindowW->data[r][c];

                float sxh = sx->data[r][c];
                float syh = sy->data[r][c];

                float st = std::max(1e-12f,std::sqrt(sxh*sxh+syh*syh));
                sxh = sxh/st;
                syh = syh/st;


                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {
                           //directional weight based on dot product
                           float distc = std::sqrt(((float)(rn-r))*((float)(rn-r))+((float)(cn -c))*((float)(cn-c)));
                           float dirwl = std::max(0.0f, 0.5f +  (-syh * ((float)(cn -c)) + sxh * ((float)(rn -r)))/distc);
                           float dirwr = std::max(0.0f, 0.5f +  (syh * ((float)(cn -c)) - sxh * ((float)(rn -r)))/distc);
                           float dist = distc*dx;
                           float distf_l = std::max(0.0f,1.0f-dist/sizel);
                           float distf_r = std::max(0.0f,1.0f-dist/sizer);
                           float dirw = dirwl * distf_l + dirwr * distf_r;
                           map->data[rn][cn] +=val*w*dirw;
                           mapw->data[rn][cn] += w*dirw;
                        }

                    }
                }
            }
        }
    }

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]) )
            {
                map->data[r][c] = map->data[r][c]/std::max(1e-12f,mapw->data[r][c]);
            }
        }
    }
        
    delete mapw;
    return map;

}
//WindowDistributeWRDir for two maps at once (the x and the y gradient), with the same weights, and in parallel; the
//results are the same as two calls of WindowDistributeWRDir to the last bit: the work is split by the rows of the target
//cells, and every band runs over the source cells in the same order as the serial version, adding only to its own rows,
//so every target cell gets the same sums in the same order. The weights are computed once for both maps.
inline void WindowDistributeWRDir2(GeoMapf  *OtherA, GeoMapf  *OtherB, GeoMapf  *sx,GeoMapf  *sy,GeoMapf * WindowSizeL,GeoMapf * WindowSizeR, GeoMapf * WindowW ,float dx, GeoMapf ** ret_a, GeoMapf ** ret_b)
{
    const int rows = OtherA->data.nr_rows();
    const int cols = OtherA->data.nr_cols();
    GeoMapf * mapa = OtherA->GetCopy0();
    GeoMapf * mapb = OtherB->GetCopy0();
    GeoMapf * mapwa = OtherA->GetCopy0();
    GeoMapf * mapwb = OtherB->GetCopy0();

    //the window of every source cell (in cells), -1 where the source is missing in both maps
    std::vector<int> win((size_t)rows * (size_t)cols,-1);
    GetTPool().parallel_for(0,rows,[&](int r)
    {
        for(int c = 0; c < cols; c++)
        {
            bool mva = pcr::isMV(OtherA->data[r][c]);
            bool mvb = pcr::isMV(OtherB->data[r][c]);
            if(mva)
            {
                pcr::setMV(mapa->data[r][c]);
            }
            if(mvb)
            {
                pcr::setMV(mapb->data[r][c]);
            }
            if(!mva || !mvb)
            {
                float sizel = std::max(1e-12f,WindowSizeL->data[r][c]);
                float sizer = std::max(1e-12f,WindowSizeR->data[r][c]);
                win[(size_t)r * cols + c] = std::min(100.f,std::max(1.0f,std::max(sizel,sizer)/dx));
            }
        }
    });
    GetTPool().waitext();

    //(the largest window decides which source rows can reach a band)
    int wmax = 0;
    for(size_t i = 0; i < win.size(); i++)
    {
        wmax = std::max(wmax,win[i]);
    }
    const int band = std::max(1,std::min(32,rows/std::max(1,(int)(4 * std::max(1u,std::thread::hardware_concurrency())))));
    const int nbands = (rows + band - 1)/band;
    GetTPool().parallel_for(0,nbands,[&](int b)
    {
        const int tr0 = b * band;
        const int tr1 = std::min(rows - 1,tr0 + band - 1);
        const int sr0 = std::max(0,tr0 - wmax);
        const int sr1 = std::min(rows - 1,tr1 + wmax);
        for(int r = sr0; r <= sr1; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                const int cells = win[(size_t)r * cols + c];
                if(cells < 0)
                {
                    continue;
                }
                //the rows of this band within the window of the source
                int rbegin = std::max(std::max(r-cells,0),tr0);
                int rend = std::min(std::min(r+cells,rows-1),tr1);
                if(rbegin > rend)
                {
                    continue;
                }
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,cols-1);

                const bool doa = !pcr::isMV(OtherA->data[r][c]);
                const bool dob = !pcr::isMV(OtherB->data[r][c]);
                float vala = OtherA->data[r][c];
                float valb = OtherB->data[r][c];
                float w = WindowW->data[r][c];
                float sizel = std::max(1e-12f,WindowSizeL->data[r][c]);
                float sizer = std::max(1e-12f,WindowSizeR->data[r][c]);

                float sxh = sx->data[r][c];
                float syh = sy->data[r][c];

                float st = std::max(1e-12f,std::sqrt(sxh*sxh+syh*syh));
                sxh = sxh/st;
                syh = syh/st;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        const bool ta = doa && !pcr::isMV(OtherA->data[rn][cn]);
                        const bool tb = dob && !pcr::isMV(OtherB->data[rn][cn]);
                        if(ta || tb)
                        {
                           //directional weight based on dot product (as WindowDistributeWRDir)
                           float distc = std::sqrt(((float)(rn-r))*((float)(rn-r))+((float)(cn -c))*((float)(cn-c)));
                           float dirwl = std::max(0.0f, 0.5f +  (-syh * ((float)(cn -c)) + sxh * ((float)(rn -r)))/distc);
                           float dirwr = std::max(0.0f, 0.5f +  (syh * ((float)(cn -c)) - sxh * ((float)(rn -r)))/distc);
                           float dist = distc*dx;
                           float distf_l = std::max(0.0f,1.0f-dist/sizel);
                           float distf_r = std::max(0.0f,1.0f-dist/sizer);
                           float dirw = dirwl * distf_l + dirwr * distf_r;
                           if(ta)
                           {
                               mapa->data[rn][cn] +=vala*w*dirw;
                               mapwa->data[rn][cn] += w*dirw;
                           }
                           if(tb)
                           {
                               mapb->data[rn][cn] +=valb*w*dirw;
                               mapwb->data[rn][cn] += w*dirw;
                           }
                        }
                    }
                }
            }
        }
    });
    GetTPool().waitext();

    GetTPool().parallel_for(0,rows,[&](int r)
    {
        for(int c = 0; c < cols; c++)
        {
            if(!pcr::isMV(OtherA->data[r][c]) )
            {
                mapa->data[r][c] = mapa->data[r][c]/std::max(1e-12f,mapwa->data[r][c]);
            }
            if(!pcr::isMV(OtherB->data[r][c]) )
            {
                mapb->data[r][c] = mapb->data[r][c]/std::max(1e-12f,mapwb->data[r][c]);
            }
        }
    });
    GetTPool().waitext();

    delete mapwa;
    delete mapwb;
    *ret_a = mapa;
    *ret_b = mapb;
}

inline GeoMapf * WindowDistributeWR(GeoMapf  *Other, GeoMapf * WindowSize, GeoMapf * WindowW ,float dx)
{

    GeoMapf * map = Other->GetCopy0();
    GeoMapf * mapw = Other->GetCopy0();

   for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]) )
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                int cells = std::min(100.f,std::max(1.0f, WindowSize->data[r][c]/dx));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = Other->data[r][c];
                float w = WindowW->data[r][c];

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                           map->data[rn][cn] +=val*w;
                           mapw->data[rn][cn] += w;
                        }

                    }
                }
            }
        }
    }

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(!pcr::isMV(Other->data[r][c]) )
            {
                map->data[r][c] = map->data[r][c]/std::max(1e-12f,mapw->data[r][c]);
            }
        }
    }
        
    delete mapw;
    return map;

}
inline GeoMapf * WindowAverageWR(GeoMapf * Other,GeoMapf * WindowSizepx, float dx)
{

    GeoMapf * map = Other->GetCopy0();

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]) )
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                int cells = std::min(25.f,std::max(4.0f,WindowSizepx->data[r][c]/dx));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 0.0f;
                float w = 0.0f;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(rn == r && cn == c)
                            {
                                w += WindowSizepx->data[rn][cn];
                                val +=WindowSizepx->data[rn][cn] * Other->data[rn][cn];
                            }else
                            {
                                float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                float wrncn = WindowSizepx->data[rn][cn];
                                w += wrncn;
                                val += wrncn * Other->data[rn][cn];
                            }
                        }

                    }
                }

                if(w > 0.0f)
                {
                    map->data[r][c] = val/w;
                }else {
                    pcr::setMV(map->data[r][c]);
                }
            }
        }
    }

    return map;


}

inline GeoMapf * WindowAverageWR2(GeoMapf * Other,GeoMapf * WindowSizepx,GeoMapf * WindowW, float dx)
{

    GeoMapf * map = Other->GetCopy0();

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]) )
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                int cells = std::min(25.f,std::max(1.0f,WindowSizepx->data[r][c]/dx));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 0.0f;
                float w = 0.0f;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(rn == r && cn == c)
                            {
                                w += WindowW->data[rn][cn];
                                val +=WindowW->data[rn][cn] * Other->data[rn][cn];
                            }else
                            {
                                float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                float wrncn = WindowW->data[rn][cn];
                                w += wrncn;
                                val += wrncn * Other->data[rn][cn];
                            }
                        }

                    }
                }

                if(w > 0.0f)
                {
                    map->data[r][c] = val/w;
                }else {
                    pcr::setMV(map->data[r][c]);
                }
            }
        }
    }

    return map;


}
inline GeoMapf* EMSCRIPTEN_KEEPALIVE SmoothWHOscillations(GeoMapf * DEM, GeoMapf *wh)
{
    GeoMapf * whn= wh->GetCopy();

    for(int i = 0; i < 50; i++)
    {
         
        //#pragma omp parallel for collapse(2)
            for (int r = 0; r < DEM->Rows(); r++) {
                for (int c = 0; c < DEM->Cols(); c++) {
                    if (!pcr::isMV(DEM->data[r][c])) {

                        float whh = wh->data[r][c];
                        float dem = DEM->data[r][c];
                        float wh_x1 = whh;
                        float wh_x2 = whh;
                        float wh_y1 = whh;
                        float wh_y2 = whh;

                        float dem_x1 = dem;
                        float dem_y1 = dem;
                        float dem_x2 = dem;
                        float dem_y2 = dem;

                        float qx1 = 0.0;
                        float qx2 = 0.0;
                        float qy1 = 0.0;
                        float qy2 = 0.0;

                        float courant = 0.01;
                        if(c > 0)
                        {
                            if(!pcr::isMV(DEM->data[r][c-1]))
                            {
                                wh_x1 = wh->data[r][c-1];
                                dem_x1 = DEM->data[r][c-1];
                                qx1 = std::min(courant*wh_x1,courant*std::max(dem_x1 + wh_x1 - dem - whh,0.0f));
                                whn->data[r][c-1] -= qx1;
                            }
                        }
                        if(c <  DEM->Cols()-1)
                        {
                            if(!pcr::isMV(DEM->data[r][c+1]))
                            {
                                wh_x2 = wh->data[r][c+1];
                                dem_x2 = DEM->data[r][c+1];
                                qx2 = std::min(courant*wh_x2,courant*std::max(dem_x2 + wh_x2 - dem - whh,0.0f));
                                whn->data[r][c+1] -= qx2;
                            }
                        }
                        if(r > 0)
                        {
                            if(!pcr::isMV(DEM->data[r-1][c]))
                            {
                                wh_y1 = wh->data[r-1][c];
                                dem_y1 = DEM->data[r-1][c];
                                qy1 = std::min(courant*wh_y1,courant*std::max(dem_y1 + wh_y1 - dem - whh,0.0f));
                                whn->data[r-1][c] -= qy1;
                            }
                        }
                        if(r < DEM->Rows()-1)
                        {
                            if(!pcr::isMV(DEM->data[r+1][c]))
                            {
                                wh_y2 = wh->data[r+1][c];
                                dem_y2 = DEM->data[r+1][c];
                                qy2 = std::min(courant*wh_y2,courant*std::max(dem_y2 + wh_y2 - dem - whh,0.0f));
                                whn->data[r+1][c] -= qy2;
                            }
                        }

                        whn->data[r][c] = whn->data[r][c] +qx1 + qx2 + qy1 + qy2;

                    }
                }
            }

            for (int r = 0; r < DEM->Rows(); r++) {
                for (int c = 0; c < DEM->Cols(); c++) {
                    wh->data[r][c] = whn->data[r][c];
                }
            }

    }

    return whn;

}
}

#endif
