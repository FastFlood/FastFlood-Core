#ifndef GRIDRESAMPLE_H
#define GRIDRESAMPLE_H

#include "../geospatial/map/map.h"


inline static GeoMapf * ReSampleNearest(GeoMapf * m , float scale)
{

    if(!(scale > 0.0))
    {
        FF_ERROR("Scale for resampling must be greater than 0.0");
        throw 1;
    }

    int colsn = std::max(1,(int)(scale * m->nrCols()));
    int rowsn = std::max(1,(int)(scale * m->nrRows()));

    GeoMapf * dup = m;
    MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(rowsn, colsn, dup->north(),
        dup->west(), dup->cellSizeX() *(((double)(m->nrCols()))/(colsn)) ,dup->cellSizeY()*(((double)(m->nrRows()))/(rowsn)));

    GeoMapf * ret = new GeoMapf(std::move(datac),m->projectionstring(),"",false);
    ret->setcellSizeX(m->cellSizeX() *1.0/scale);
    ret->setcellSizeY(m->cellSizeY()*1.0/scale);

    if(scale > 1.0) // linear interpolation, sparse
    {

        for(int r = 0; r < ret->nrRows(); r++)
        {
            for(int c = 0; c < ret->nrCols(); c++)
            {
                ret->data[r][c] = m->Sample(ret->west() + ((double)(c)) * ret->cellSizeX(),ret->north() + ((double)(r)) * ret->cellSizeY());
            }
        }

    }else // averaging
    {

        GeoMapf * w = ret->GetCopy0();

        for(int r = 0; r < m->nrRows(); r++)
        {
            for(int c = 0; c < m->nrCols(); c++)
            {

                int indexr = (((double)(r)) * m->cellSizeX())/(ret->cellSizeX());
                int indexc = (((double)(c)) * m->cellSizeY())/(ret->cellSizeY());

                if(indexr > -1 && indexr < ret->nrRows() && indexc > -1 && indexc < ret->nrCols())
                {
                    ret->data[indexr][indexc] += m->data[r][c];
                    w->data[indexr][indexc] += 1.0;
                }
            }
        }

        for(int r = 0; r < ret->nrRows(); r++)
        {
            for(int c = 0; c < ret->nrCols(); c++)
            {

                if(w->data[r][c] > 0.0)
                {
                    ret->data[r][c] = ret->data[r][c]/w->data[r][c];
                }else
                {
                    pcr::setMV(ret->data[r][c]);
                }
            }
        }

        delete w;
    }

    return ret;

}



inline static GeoMapf * ReSampleLinear(GeoMapf * m , float scale)
{

    if(!(scale > 0.0))
    {
        FF_ERROR("Scale for resampling must be greater than 0.0");
        throw 1;
    }

    int colsn = std::max(1,(int)(scale * m->nrCols()));
    int rowsn = std::max(1,(int)(scale * m->nrRows()));

    GeoMapf * dup = m;
    MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(rowsn, colsn, dup->north(),
        dup->west(), dup->cellSizeX() *(((double)(m->nrCols()))/(colsn)) ,dup->cellSizeY()*(((double)(m->nrRows()))/(rowsn)));

    GeoMapf * ret = new GeoMapf(std::move(datac),m->projectionstring(),"",false);
    ret->setcellSizeX(m->cellSizeX() *1.0/scale);
    ret->setcellSizeY(m->cellSizeY()*1.0/scale);

    if(scale > 1.0) // linear interpolation, sparse
    {

        for(int r = 0; r < ret->nrRows(); r++)
        {
            for(int c = 0; c < ret->nrCols(); c++)
            {
                ret->data[r][c] = m->SampleLinear(ret->west() + ((double)(c)) * ret->cellSizeX(),ret->north() + ((double)(r)) * ret->cellSizeY());
            }
        }

    }else // averaging
    {

        GeoMapf * w = ret->GetCopy0();

        for(int r = 0; r < m->nrRows(); r++)
        {
            for(int c = 0; c < m->nrCols(); c++)
            {

                int indexr = (((double)(r)) * m->cellSizeX())/(ret->cellSizeX());
                int indexc = (((double)(c)) * m->cellSizeY())/(ret->cellSizeY());

                if(indexr > -1 && indexr < ret->nrRows() && indexc > -1 && indexc < ret->nrCols())
                {
                    ret->data[indexr][indexc] += m->data[r][c];
                    w->data[indexr][indexc] += 1.0;
                }
            }
        }

        for(int r = 0; r < ret->nrRows(); r++)
        {
            for(int c = 0; c < ret->nrCols(); c++)
            {

                if(w->data[r][c] > 0.0)
                {
                    ret->data[r][c] = ret->data[r][c]/w->data[r][c];
                }else
                {
                    pcr::setMV(ret->data[r][c]);
                }
            }
        }

        delete w;
    }

    return ret;

}

inline static GeoMapf * ReSampleCubic(GeoMapf * m , float scale)
{

    if(!(scale > 0.0))
    {
        FF_ERROR("Scale for resampling must be greater than 0.0");
        throw 1;
    }

    int colsn = std::max(1,(int)(scale * m->nrCols()));
    int rowsn = std::max(1,(int)(scale * m->nrRows()));

    GeoMapf * dup = m;
    MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(rowsn, colsn, dup->north(),
        dup->west(), dup->cellSizeX() *(((double)(m->nrCols()))/(colsn)) ,dup->cellSizeY()*(((double)(m->nrRows()))/(rowsn)));

    GeoMapf * ret = new GeoMapf(std::move(datac),m->projectionstring(),"",false);
    ret->setcellSizeX(m->cellSizeX() *1.0/scale);
    ret->setcellSizeY(m->cellSizeY()*1.0/scale);

    if(scale > 1.0) // linear interpolation, sparse
    {

        for(int r = 0; r < ret->nrRows(); r++)
        {
            for(int c = 0; c < ret->nrCols(); c++)
            {
                ret->data[r][c] = m->SampleCubic(ret->west() + ((double)(c)) * ret->cellSizeX(),ret->north() + ((double)(r)) * ret->cellSizeY());
            }
        }

    }else // averaging
    {

        GeoMapf * w = ret->GetCopy0();

        for(int r = 0; r < m->nrRows(); r++)
        {
            for(int c = 0; c < m->nrCols(); c++)
            {

                int indexr = (((double)(r)) * m->cellSizeX())/(ret->cellSizeX());
                int indexc = (((double)(c)) * m->cellSizeY())/(ret->cellSizeY());

                if(indexr > -1 && indexr < ret->nrRows() && indexc > -1 && indexc < ret->nrCols())
                {
                    ret->data[indexr][indexc] += m->data[r][c];
                    w->data[indexr][indexc] += 1.0;
                }
            }
        }

        for(int r = 0; r < ret->nrRows(); r++)
        {
            for(int c = 0; c < ret->nrCols(); c++)
            {

                if(w->data[r][c] > 0.0)
                {
                    ret->data[r][c] = ret->data[r][c]/w->data[r][c];
                }else
                {
                    pcr::setMV(ret->data[r][c]);
                }
            }
        }

        delete w;
    }

    return ret;

}

inline static GeoMapf * ReSampleSparse(GeoMapf * m , float scale)
{
    if(!(scale > 0.0))
    {
        FF_ERROR("Scale for resampling must be greater than 0.0");
        throw 1;
    }

    int colsn = std::max(1,(int)(scale * m->nrCols()));
    int rowsn = std::max(1,(int)(scale * m->nrRows()));

    GeoMapf * dup = m;
    MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(rowsn, colsn, dup->north(),
        dup->west(), dup->cellSizeX() *(((double)(m->nrCols()))/(colsn)) ,dup->cellSizeY()*(((double)(m->nrRows()))/(rowsn)));

    GeoMapf * ret = new GeoMapf(std::move(datac),m->projectionstring(),"",false);
    ret->setcellSizeX(m->cellSizeX() *1.0/scale);
    ret->setcellSizeY(m->cellSizeY()*1.0/scale);

    if(scale > 1.0) // linear interpolation, sparse
    {

        ret->setAllMV();

        for(int r = 0; r < m->nrRows(); r++)
        {
            for(int c = 0; c < m->nrCols(); c++)
            {

                int indexr = (((double)(r)) * m->cellSizeX())/(ret->cellSizeX());
                int indexc = (((double)(c)) * m->cellSizeY())/(ret->cellSizeY());

                if(indexr > -1 && indexr < ret->nrRows() && indexc > -1 && indexc < ret->nrCols())
                {
                    ret->data[indexr][indexc] = m->data[r][c];

                }
            }
        }

    }else // averaging
    {

        GeoMapf * w = ret->GetCopy0();

        for(int r = 0; r < m->nrRows(); r++)
        {
            for(int c = 0; c < m->nrCols(); c++)
            {

                int indexr = (((double)(r)) * m->cellSizeX())/(ret->cellSizeX());
                int indexc = (((double)(c)) * m->cellSizeY())/(ret->cellSizeY());

                if(indexr > -1 && indexr < ret->nrRows() && indexc > -1 && indexc < ret->nrCols())
                {
                    ret->data[indexr][indexc] += m->data[r][c];
                    w->data[indexr][indexc] += 1.0;
                }
            }
        }

        for(int r = 0; r < ret->nrRows(); r++)
        {
            for(int c = 0; c < ret->nrCols(); c++)
            {

                if(w->data[r][c] > 0.0)
                {
                    ret->data[r][c] = ret->data[r][c]/w->data[r][c];
                }else
                {
                    pcr::setMV(ret->data[r][c]);
                }
            }
        }

        delete w;
    }

    return ret;




}



inline void CreateMap3CascadeMin(GeoMapf * DEM, GeoMapf * R3DEM)
{
        for (int r = 0; r < R3DEM->Rows(); r++) {
            for (int c = 0; c < R3DEM->Cols(); c++) {

              //FF::cout << "rc " << r << "  "  << c<<std::endl;
            int r_ip = r *3 + 1;
            int c_ip = c *3 + 1;

            float z = 0.0;
            if(r_ip > -1 && c_ip > -1 && r_ip < DEM->nrRows() && c_ip < DEM->nrCols())
            {
                z = DEM->data[r_ip][c_ip];
            }

            if(pcr::isMV(z))
            {
                pcr::setMV(R3DEM->data[r][c]);
                 int n_znb = 0;
                float z_total = 0;
                //get backup z
                if(r_ip-1 > -1 && c_ip > -1 && r_ip-1 < DEM->nrRows() && c_ip < DEM->nrCols())
                {
                    float zy1 = DEM->data[r_ip-1][c_ip];
                    if(!pcr::isMV(zy1))
                    {
                        z_total += zy1;
                    }
                }
                if(r_ip+1 > -1 && c_ip > -1 && r_ip+1 < DEM->nrRows() && c_ip < DEM->nrCols())
                {
                    float zy2 = DEM->data[r_ip+1][c_ip];
                    if(!pcr::isMV(zy2))
                    {
                        z_total += zy2;
                    }
                }
                if(r_ip > -1 && c_ip-1 > -1 && r_ip < DEM->nrRows() && c_ip-1 < DEM->nrCols())
                {
                    float zx1 = DEM->data[r_ip][c_ip-1];
                    if(!pcr::isMV(zx1))
                    {
                        z_total += zx1;
                    }
                }
                if(r_ip > -1 && c_ip+1 > -1 && r_ip < DEM->nrRows() && c_ip+1 < DEM->nrCols())
                {
                    float zx2 = DEM->data[r_ip][c_ip+1];
                    if(!pcr::isMV(zx2))
                    {
                        z_total += zx2;
                    }
                }

                if(n_znb > 0)
                {
                    z = z_total/std::max(1.0f,((float)(n_znb)));
                }else{
                    continue;
                }
            }

            float zx1 = z;
            float zx2 = z;
            float zy1 = z;
            float zy2 = z;

            float zx1y1 = z;
            float zx1y2 = z;
            float zx2y1 = z;
            float zx2y2 = z;
            if(r_ip-1 > -1 && c_ip > -1 && r_ip-1 < DEM->nrRows() && c_ip < DEM->nrCols())
            {
                zy1 = DEM->data[r_ip-1][c_ip];
                if(pcr::isMV(zy1))
                {
                    zy1 = z;
                }
            }
            if(r_ip+1 > -1 && c_ip > -1 && r_ip+1 < DEM->nrRows() && c_ip < DEM->nrCols())
            {
                zy2 = DEM->data[r_ip+1][c_ip];
                if(pcr::isMV(zy2))
                {
                    zy2 = z;
                }
            }
            if(r_ip > -1 && c_ip-1 > -1 && r_ip < DEM->nrRows() && c_ip-1 < DEM->nrCols())
            {
                zx1 = DEM->data[r_ip][c_ip-1];
                if(pcr::isMV(zx1))
                {
                    zx1 = z;
                }
            }
            if(r_ip > -1 && c_ip+1 > -1 && r_ip < DEM->nrRows() && c_ip+1 < DEM->nrCols())
            {
                zx2 = DEM->data[r_ip][c_ip+1];
                if(pcr::isMV(zx2))
                {
                    zx2 = z;
                }
            }

            //FF::cout << 2<<std::endl;
                if(r_ip > 0 && c_ip > 0 && r_ip < DEM->nrRows()-1 && c_ip < DEM->nrCols()-1)
                {
                    zx1y1 = DEM->data[r_ip-1][c_ip-1];
                    if(pcr::isMV(zx1y1))
                    {
                        zx1y1 = z;
                    }
                    zx1y2 = DEM->data[r_ip+1][c_ip-1];
                    if(pcr::isMV(zx1y2))
                    {
                        zx1y2 = z;
                    }
                    zx2y1 = DEM->data[r_ip-1][c_ip+1];
                    if(pcr::isMV(zx2y1))
                    {
                        zx2y1 = z;
                    }
                    zx2y2 = DEM->data[r_ip+1][c_ip+1];
                    if(pcr::isMV(zx2y2))
                    {
                        zx2y2 = z;
                    }
                }

            //FF::cout << 3<<std::endl;
                R3DEM->data[r][c] = std::min(std::min(std::min(std::min(std::min(std::min(std::min(std::min(z,zx1),zx2),zy1),zy2),zx1y1),zx1y2),zx2y1),zx2y2);
            }
        }
}
inline void CreateMap3CascadeAv(GeoMapf * DEM, GeoMapf * R3DEM)
{
        for (int r = 0; r < R3DEM->Rows(); r++) {
            for (int c = 0; c < R3DEM->Cols(); c++) {

              //FF::cout << "rc " << r << "  "  << c<<std::endl;
            int r_ip = r *3 + 1;
            int c_ip = c *3 + 1;

            float z = 0.0;
            if(r_ip > -1 && c_ip > -1 && r_ip < DEM->nrRows() && c_ip < DEM->nrCols())
            {
                z = DEM->data[r_ip][c_ip];
            }

            if(pcr::isMV(z))
            {
                pcr::setMV(R3DEM->data[r][c]);
                 int n_znb = 0;
                float z_total = 0;
                //get backup z
                if(r_ip-1 > -1 && c_ip > -1 && r_ip-1 < DEM->nrRows() && c_ip < DEM->nrCols())
                {
                    float zy1 = DEM->data[r_ip-1][c_ip];
                    if(!pcr::isMV(zy1))
                    {
                        n_znb += 1.0;
                        z_total += zy1;
                    }
                }
                if(r_ip+1 > -1 && c_ip > -1 && r_ip+1 < DEM->nrRows() && c_ip < DEM->nrCols())
                {
                    float zy2 = DEM->data[r_ip+1][c_ip];
                    if(!pcr::isMV(zy2))
                    {
                        n_znb += 1.0;
                        z_total += zy2;
                    }
                }
                if(r_ip > -1 && c_ip-1 > -1 && r_ip < DEM->nrRows() && c_ip-1 < DEM->nrCols())
                {
                    float zx1 = DEM->data[r_ip][c_ip-1];
                    if(!pcr::isMV(zx1))
                    {
                        n_znb += 1.0;
                        z_total += zx1;
                    }
                }
                if(r_ip > -1 && c_ip+1 > -1 && r_ip < DEM->nrRows() && c_ip+1 < DEM->nrCols())
                {
                    float zx2 = DEM->data[r_ip][c_ip+1];
                    if(!pcr::isMV(zx2))
                    {
                        n_znb += 1.0;
                        z_total += zx2;
                    }
                }

                if(n_znb > 0)
                {
                    z = z_total/std::max(1.0f,((float)(n_znb)));
                }else{
                    continue;
                }
            }

            float zx1 = z;
            float zx2 = z;
            float zy1 = z;
            float zy2 = z;

            float zx1y1 = z;
            float zx1y2 = z;
            float zx2y1 = z;
            float zx2y2 = z;
            if(r_ip-1 > -1 && c_ip > -1 && r_ip-1 < DEM->nrRows() && c_ip < DEM->nrCols())
            {
                zy1 = DEM->data[r_ip-1][c_ip];
                if(pcr::isMV(zy1))
                {
                    zy1 = z;
                }
            }
            if(r_ip+1 > -1 && c_ip > -1 && r_ip+1 < DEM->nrRows() && c_ip < DEM->nrCols())
            {
                zy2 = DEM->data[r_ip+1][c_ip];
                if(pcr::isMV(zy2))
                {
                    zy2 = z;
                }
            }
            if(r_ip > -1 && c_ip-1 > -1 && r_ip < DEM->nrRows() && c_ip-1 < DEM->nrCols())
            {
                zx1 = DEM->data[r_ip][c_ip-1];
                if(pcr::isMV(zx1))
                {
                    zx1 = z;
                }
            }
            if(r_ip > -1 && c_ip+1 > -1 && r_ip < DEM->nrRows() && c_ip+1 < DEM->nrCols())
            {
                zx2 = DEM->data[r_ip][c_ip+1];
                if(pcr::isMV(zx2))
                {
                    zx2 = z;
                }
            }

            //FF::cout << 2<<std::endl;
                if(r_ip > 0 && c_ip > 0 && r_ip < DEM->nrRows()-1 && c_ip < DEM->nrCols()-1)
                {
                    zx1y1 = DEM->data[r_ip-1][c_ip-1];
                    if(pcr::isMV(zx1y1))
                    {
                        zx1y1 = z;
                    }
                    zx1y2 = DEM->data[r_ip+1][c_ip-1];
                    if(pcr::isMV(zx1y2))
                    {
                        zx1y2 = z;
                    }
                    zx2y1 = DEM->data[r_ip-1][c_ip+1];
                    if(pcr::isMV(zx2y1))
                    {
                        zx2y1 = z;
                    }
                    zx2y2 = DEM->data[r_ip+1][c_ip+1];
                    if(pcr::isMV(zx2y2))
                    {
                        zx2y2 = z;
                    }
                }

            //FF::cout << 3<<std::endl;
                R3DEM->data[r][c] = (zx1 + zx2 + zy1 + zy2 + zx1y1 + zx1y2 + zx2y1 + zx2y2 + z)/9.0f;
            }
        }
}


inline void CreateMapCascadeMin(GeoMapf * DEM, GeoMapf * R3DEM, int cs)
{

    GetTPool().parallel_for(0,R3DEM->Rows(),[&](int r)
    {
        for (int c = 0; c < R3DEM->Cols(); c++) {

          //FF::cout << "rc " << r << "  "  << c<<std::endl;
        int r_ip = r *cs;
        int c_ip = c *cs;

            float val;
            pcr::setMV(val);

            for(int i = 0; i < cs; i++)
            {
                for(int j = 0; j < cs; j++)
                {
                    int r = r_ip + j;
                    int c = c_ip + i;
                    if(r >= 0 && r < DEM->Rows() && c>= 0 && c < DEM->Cols())
                    {
                        if(pcr::isMV(val))
                        {
                            val=DEM->data[r][c];
                        }else
                        {
                            val =std::min(val,DEM->data[r][c]);
                        }
                    }
                }
            }
            R3DEM->data[r][c] = val;
        }
    });
    GetTPool().waitext();
}
inline void CreateMapCascadeMax(GeoMapf * DEM, GeoMapf * R3DEM, int cs)
{

    GetTPool().parallel_for(0,R3DEM->Rows(),[&](int r)
    {
        for (int c = 0; c < R3DEM->Cols(); c++) {

          //FF::cout << "rc " << r << "  "  << c<<std::endl;
        int r_ip = r *cs;
        int c_ip = c *cs;

            float val;
            pcr::setMV(val);

            for(int i = 0; i < cs; i++)
            {
                for(int j = 0; j < cs; j++)
                {
                    int r = r_ip + j;
                    int c = c_ip + i;
                    if(r >= 0 && r < DEM->Rows() && c>= 0 && c < DEM->Cols())
                    {
                        if(pcr::isMV(val))
                        {
                            val=DEM->data[r][c];
                        }else
                        {
                            val =std::max(val,DEM->data[r][c]);
                        }
                    }
                }
            }
            R3DEM->data[r][c] = val;
        }
    });
    GetTPool().waitext();
}

inline void CreateMapCascadeAvg(GeoMapf * DEM, GeoMapf * R3DEM, int cs)
{

    GetTPool().parallel_for(0,R3DEM->Rows(),[&](int r)
    {
        for (int c = 0; c < R3DEM->Cols(); c++) {

          //FF::cout << "rc " << r << "  "  << c<<std::endl;
        int r_ip = r *cs;
        int c_ip = c *cs;

            float val=0.0;
            float count =0.0;
            pcr::setMV(val);

            for(int i = 0; i < cs; i++)
            {
                for(int j = 0; j < cs; j++)
                {
                    int r = r_ip + j;
                    int c = c_ip + i;
                    if(r >= 0 && r < DEM->Rows() && c>= 0 && c < DEM->Cols())
                    {
                        if(!pcr::isMV(DEM->data[r][c]))
                        {
                            if(pcr::isMV(val))
                            {
                                val=DEM->data[r][c];
                                count = 1.0;
                            }else
                            {
                                val +=DEM->data[r][c];
                                count += 1.0;
                            }
                        }
                    }

                }
            }
            if(!pcr::isMV(val))
            {
                val = val/std::max(count,1.0f);
            }
            R3DEM->data[r][c] =val;
        }
    });
    GetTPool().waitext();
}
inline GeoMapf * MapResampleCascade(GeoMapf * f, int c)
{
    return f->GetCopy0Cascade(c);
}

inline GeoMapf * MapResampleCascadeMin(GeoMapf * f, int c)
{
    GeoMapf * ret = f->GetCopy0Cascade(c);
    CreateMapCascadeMin(f,ret,c);
    return ret;
}


inline GeoMapf * MapResampleCascadeMax(GeoMapf * f, int c)
{
    GeoMapf * ret = f->GetCopy0Cascade(c);
    CreateMapCascadeMax(f,ret,c);
    return ret;
}


inline GeoMapf * MapResampleCascadeAvg(GeoMapf * f, int c)
{
    GeoMapf * ret = f->GetCopy0Cascade(c);
    CreateMapCascadeAvg(f,ret,c);
    return ret;
}


#endif // GRIDRESAMPLE_H
