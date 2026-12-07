#ifndef MAPSTATS_H
#define MAPSTATS_H

extern "C"
{
	
/*

inline float MapMinimumRed(GeoMapf * Other)
{
    float minv = 1e31;
    double n = 0.0;
    bool found = false;

    //#pragma omp parallel for shared(found) collapse(2) reduction(min:minv)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                minv = std::min(minv,Other->data[r][c]);
                found = true;

            }
        }
    }

    if(found)
    {
        return minv;
    }else {
        return minv;
    }


}

inline float MapMaximumRed(GeoMapf * Other)
{
    float maxv = -1e31;
    double n = 0.0;
    bool found = false;

    //#pragma omp parallel for collapse(2) shared(found) reduction(max:maxv)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                maxv = std::max(maxv,Other->data[r][c]);
                found = true;

            }
        }
    }

    if(found)
    {
        return maxv;
    }else {
        return maxv;
    }

}
*/
}

#endif
