#ifndef LDDRESAMPLE_H
#define LDDRESAMPLE_H

#include "../geospatial/map/map.h"

inline void LDD4FromGradients(GeoMapf * GradX1, GeoMapf * GradX2, GeoMapf * GradY1, GeoMapf * GradY2, GeoMapf * CHANNELLDD)
{
    for (int r = 0; r < GradX1->Rows(); r++) {
       for (int c = 0; c < GradX1->Cols(); c++) {
           if (!pcr::isMV(GradX1->data[r][c])) {

               //We want an actual ldd d-4, to create a network for Kinematic Wave
               //if(QDRAIN->data[r][c] * cellareakm > min_drainchancor)
               {
                   //see which one of the directions has the greatest outflow, and use that exclusively

                   float gx1 = std::fabs(GradX1->data[r][c]);
                   float gx2 = std::fabs(GradX2->data[r][c]);
                   float gy1 = std::fabs(GradY1->data[r][c]);
                   float gy2 = std::fabs(GradY2->data[r][c]);

                   GradX1->data[r][c] = 0.0;
                   GradX2->data[r][c] = 0.0;
                   GradY1->data[r][c] = 0.0;
                   GradY2->data[r][c] = 0.0;

                   int retldd = 5;

                   if(gx1 > gx2)
                   {
                       if(gy1 > gy2)
                       {
                           if(gx1 > gy1)
                           {
                               retldd = 4;
                               GradX1->data[r][c] = -1.0;
                               GradX2->data[r][c] = 0.0;
                               GradY1->data[r][c] = 0.0;
                               GradY2->data[r][c] = 0.0;
                           }else{

                               retldd = 8;
                               GradX1->data[r][c] = 0.0;
                               GradX2->data[r][c] = 0.0;
                               GradY1->data[r][c] = -1.0;
                               GradY2->data[r][c] = 0.0;
                           }
                       }else{
                           if(gx1 > gy2)
                           {
                               retldd = 4;
                               GradX1->data[r][c] = -1.0;
                               GradX2->data[r][c] = 0.0;
                               GradY1->data[r][c] = 0.0;
                               GradY2->data[r][c] = 0.0;
                           }else{
                               retldd = 2;
                               GradX1->data[r][c] = 0.0;
                               GradX2->data[r][c] = 0.0;
                               GradY1->data[r][c] = 0.0;
                               GradY2->data[r][c] = 1.0;
                           }

                       }

                   }else{

                       if(gy1 > gy2)
                       {
                           if(gx2 > gy1)
                           {
                               retldd = 6;
                               GradX1->data[r][c] = 0.0;
                               GradX2->data[r][c] = 1.0;
                               GradY1->data[r][c] = 0.0;
                               GradY2->data[r][c] = 0.0;
                           }else{
                               retldd = 8;
                               GradX1->data[r][c] = 0.0;
                               GradX2->data[r][c] = 0.0;
                               GradY1->data[r][c] = -1.0;
                               GradY2->data[r][c] = 0.0;

                           }
                       }else{
                           if(gx2 > gy2)
                           {
                               retldd = 6;
                               GradX1->data[r][c] = 0.0;
                               GradX2->data[r][c] = 1.0;
                               GradY1->data[r][c] = 0.0;
                               GradY2->data[r][c] = 0.0;
                           }else{
                               retldd = 2;
                               GradX1->data[r][c] = 0.0;
                               GradX2->data[r][c] = 0.0;
                               GradY1->data[r][c] = 0.0;
                               GradY2->data[r][c] = 1.0;
                           }

                       }
                   }

                   CHANNELLDD->data[r][c] = retldd;

               }
           }else{
               pcr::setMV(CHANNELLDD->data[r][c]);
           }
        }
   }

    int dx[10] = {0, -1, 0, 1, -1, 0, 1, -1, 0, 1};
    int dy[10] = {0, 1, 1, 1, 0, 0, 0, -1, -1, -1};

    for (int r = 0; r < GradX1->Rows(); r++) {
    for (int c = 0; c < GradX1->Cols(); c++) {
    if (!pcr::isMV(GradX1->data[r][c])) {

        int ldd = (int) CHANNELLDD->data[r][c];

        //calculate channel dimensions




        if(ldd < 1 || ldd > 9)
        {
            CHANNELLDD->data[r][c] = 5.0;
            continue;
        }

        int r3 = r + dy[ldd];
        int c3 = c + dx[ldd];
        if(!(r3 >-1 && c3 > -1 && c3 < CHANNELLDD->Cols() && r3 < CHANNELLDD->Rows()))
        {
            CHANNELLDD->data[r][c] = 5.0;
            continue;
        }
        if(pcr::isMV(CHANNELLDD->data[r3][c3]))
        {
            CHANNELLDD->data[r][c] = 5.0;
            continue;
        }

        int ldd2 = CHANNELLDD->data[r3][c3];
        if(ldd2 < 1 || ldd2 > 9)
        {
            CHANNELLDD->data[r][c] = 5.0;
            continue;
        }

        if(ldd2 == 5)
        {
            continue;
        }
        int r4 = r3 + dy[ldd2];
        int c4 = c3 + dx[ldd2];

        if(r4 == r3 && c4 == c3)
        {
            FF::cout << "Warning: Pit found due to incorrect cycli in r1 scale, increased iterations required!";
            CHANNELLDD->data[r][c] = 5.0;
            continue;
        }
        //are there really never cycly made by the sweep ldd algorithm?


    }}}
}

inline void ResampleLDD3Scale(GeoMapf * R3DEM,GeoMapf * CHANNELLDD,GeoMapf * CHANNELW,GeoMapf * CHANNELD,GeoMapf * QDRAIN,GeoMapf * R3CHANNELLDD,GeoMapf * R3CHANNELW,GeoMapf * R3CHANNELD)
{
    int dx[10] = {0, -1, 0, 1, -1, 0, 1, -1, 0, 1};
    int dy[10] = {0, 1, 1, 1, 0, 0, 0, -1, -1, -1};

    auto get_cell_max_flow_route = [](GeoMapf * q,int r, int c)
    {
        float qmax = 0.0;
        for (int r2 = 0; r2 < 3; r2++) {
            for (int c2 = 0; c2 < 3; c2++) {
                int r3 = r2 + r*3;
                int c3 = c2 + c*3;
                if(r3 >-1 && c3 > -1 && c3 < q->Cols() && r3 < q->Rows())
                {
                    qmax = std::max(qmax,q->data[r2 + r*3][c2 +c*3]);
                }
            }
        }
        return qmax;
    };
    auto get_cell_has_pit = [](GeoMapf * LDD,int r, int c)
    {

        for (int r2 = 0; r2 < 3; r2++) {
            for (int c2 = 0; c2 < 3; c2++) {
                int r3 = r*3 + r2;
                int c3 = c*3 + c2;
                if(r3 >-1 && c3 > -1 && c3 < LDD->Cols() && r3 < LDD->Rows())
                    {
                        //does an LDD path end here?
                        if((int) LDD->data[r3][c3] == 5)
                        {
                            return true;
                        }
                    }
            }
        }
        return false;
    };

    auto get_ldd_dir_out_maxprop = [](GeoMapf * LDD,GeoMapf * prop, int r, int c)
    {
        float maxprop = 0.0;
        int dx[10] = {0, -1, 0, 1, -1, 0, 1, -1, 0, 1};
        int dy[10] = {0, 1, 1, 1, 0, 0, 0, -1, -1, -1};
        int ldd_ret = 0;
        for (int r2 = 0; r2 < 3; r2++) {
            for (int c2 = 0; c2 < 3; c2++) {
                int r3 = r2 + r*3;
                int c3 = c2 + c*3;
                if(r3 >-1 && c3 > -1 && c3 < LDD->Cols() && r3 < LDD->Rows())
                    {
                        if(!(r2 == 1 && c2 == 1))
                        {
                            if(r3 >-1 && c3 > -1 && c3 < LDD->Cols() && r3 < LDD->Rows())
                            {
                                //does an LDD path start here?
                                if((int) LDD->data[r3][c3] > 0)
                                {
                                    int lddh = (int) LDD->data[r3][c3];

                                    if(lddh < 1 || lddh > 9)
                                    {
                                        continue;
                                    }

                                    int r4 = r2 + dy[lddh];
                                    int c4 = c2 + dx[lddh];

                                    if(r4 < 0 || c4 < 0 || c4 > 2 || r4 > 2)
                                    {
                                        if(prop->data[r3][c3] > maxprop)
                                        {
                                            maxprop = prop->data[r3][c3];
                                            if(r4 < 0 &&  c4 < 0)
                                            {
                                                ldd_ret = 7;
                                            }else if(r4 < 0 &&  c4 > 2)
                                            {
                                                ldd_ret = 9;
                                            }else if(r4 > 2 &&  c4 < 0)
                                            {
                                                ldd_ret = 1;
                                            }else if(r4 > 2 &&  c4 > 2)
                                            {
                                                ldd_ret = 3;
                                            }else if(r4 < 0 )
                                            {
                                                ldd_ret = 8;
                                            }else  if(r4 > 2 )
                                            {
                                                ldd_ret = 2;
                                            }else  if(c4 < 0 )
                                            {
                                                ldd_ret = 4;
                                            }else  if(c4 >2 )
                                            {
                                                ldd_ret = 6;
                                            }else{
                                                //error value for detection
                                                ldd_ret = 5;//-5;
                                            }
                                        }
                                    }
                                }
                            }
                        }

                    }

            }
        }
        return ldd_ret;
    };
    auto get_cell_max_min_flow_routeprop = [](GeoMapf * LDD,GeoMapf * prop, int r, int c)
    {
        float maxprop = 0.0;

        int dx[10] = {0, -1, 0, 1, -1, 0, 1, -1, 0, 1};
        int dy[10] = {0, 1, 1, 1, 0, 0, 0, -1, -1, -1};

        for (int r2 = 0; r2 < 3; r2++) {
            for (int c2 = 0; c2 < 3; c2++) {
                int r3 = r2 + r*3;
                int c3 = c2 + c*3;
                if(r3 >-1 && c3 > -1 && c3 < LDD->Cols() && r3 < LDD->Rows())
                    {
                        maxprop = std::max(maxprop, prop->data[r3][c3]);
                    }
                /*if(r2 != 1 && c2 != 1)
                {
                    if(r3 >-1 && c3 > -1 && c3 < LDD->Cols() && r3 < LDD->Rows())
                    {
                        int i = 0;
                        //does an LDD path start here?
                        if((int) LDD->data[r][c] > 0)
                        {
                            float valmin = 0.0;

                            //if so, keep following it, with a max of 4 tries, within bounds
                            //and check the minimum of the proporty map along the route
                            while(i < 4)
                            {

                                if(!(r3 >-1 && c3 > -1 && c3 < LDD->Cols() && r3 < LDD->Rows()))
                                {
                                    break;
                                }
                                if(pcr::isMV(LDD->data[r3][c3]))
                                {
                                    break;
                                }
                                if(i == 0)
                                {
                                    valmin = prop->data[r3][c3];

                                }else{
                                    valmin = std::min(valmin, prop->data[r3][c3]);

                                }

                                int ldd = (int) LDD->data[r3][c3];

                                if(ldd < 1 || ldd > 9)
                                {
                                    break;
                                }

                                i++;
                                r3 = r3 + dy[ldd];
                                c3 = c3 + dx[ldd];
                            }

                            maxprop = std::max(maxprop,valmin);

                        }
                    }
                }*/
            }
        }


        return maxprop;
    };

FF::cout << "do channnels4" <<std::endl;

    //now convert all the channel stuff to R3 scale
    for (int r = 0; r < R3DEM->Rows(); r++) {
        for (int c = 0; c < R3DEM->Cols(); c++) {
            if (!pcr::isMV(R3DEM->data[r][c])) {


                //get max of min subroute width and depth
                float width = get_cell_max_min_flow_routeprop(CHANNELLDD,CHANNELW, r,c);
                float height = get_cell_max_min_flow_routeprop(CHANNELLDD,CHANNELD, r,c);

                int ldd = 5;
                if(!get_cell_has_pit(CHANNELLDD,r,c))
                {
                    //get ldd route towards greatest drainage area
                    ldd = get_ldd_dir_out_maxprop(CHANNELLDD,QDRAIN,r,c);
                }
                R3CHANNELLDD->data[r][c] = ldd;
                if(width > 0.5 && height > 0.5)
                {

                    R3CHANNELD->data[r][c] = std::max(0.01f,height);
                    R3CHANNELW->data[r][c] = std::max(0.01f,width);
                }else
                {

                    R3CHANNELD->data[r][c] = 0.0;
                    R3CHANNELW->data[r][c] = 0.0;
                }
            }else{

                pcr::setMV(R3CHANNELLDD->data[r][c]);
                R3CHANNELD->data[r][c] = 0;
                R3CHANNELW->data[r][c] = 0;
            }
        }
    }


    for (int r = 0; r < R3DEM->Rows(); r++) {
    for (int c = 0; c < R3DEM->Cols(); c++) {
        if (!pcr::isMV(R3DEM->data[r][c])) {

            int ldd = (int) R3CHANNELLDD->data[r][c];

            if(ldd == 5)
            {
                continue;
            }

            if(ldd < 1 || ldd > 9)
            {
                FF::cout << "pit due to wrong value" << std::endl;
                R3CHANNELLDD->data[r][c] = 5.0;
                continue;
            }

            int r3 = r + dy[ldd];
            int c3 = c + dx[ldd];
            if(!(r3 >-1 && c3 > -1 && c3 < R3CHANNELLDD->Cols() && r3 < R3CHANNELLDD->Rows()))
            {
                //FF::cout << "pit due to aob" << std::endl;
                R3CHANNELLDD->data[r][c] = 5.0;
                continue;
            }
            if(pcr::isMV(R3CHANNELLDD->data[r3][c3]))
            {
                //FF::cout << "pit due to mv" << std::endl;
                R3CHANNELLDD->data[r][c] = 5.0;
                continue;
            }

            int ldd2 = R3CHANNELLDD->data[r3][c3];
            if(ldd2 < 1 || ldd2 > 9)
            {
                FF::cout << "pit due to pointing to invalid" << std::endl;
                R3CHANNELLDD->data[r][c] = 5.0;
                continue;
            }
            if(ldd2 == 5)
            {
                continue;
            }
            int r4 = r3 + dy[ldd2];
            int c4 = c3 + dx[ldd2];

            if(r4 == r && c4 == c)
            {
                FF::cout << "pit due to direct cycle " << std::endl;
                R3CHANNELLDD->data[r][c] = 5.0;
                continue;
            }
            //are there really never cycly made by the sweep ldd algorithm?

            //FF::cout << "normal ldd r3 val" <<std::endl;

        }}}
}



#endif // LDDRESAMPLE_H
