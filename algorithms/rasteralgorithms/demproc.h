#ifndef DEMPROC_H
#define DEMPROC_H

extern "C"
{
    
inline void EMSCRIPTEN_KEEPALIVE do_algo_demfill(float * ret, float * dem, int w, int h, float in_dx, float delta, int iters)
{
	
	GeoMapf * DEM = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,/*0.00001*/delta,iters);

	for(int r = 0; r < DEM->Rows(); r++) {
            for(int c = 0; c < DEM->Cols(); c++)
            {
					int index = r* DEM->Cols() + c;
                if(!pcr::isMV(DEM->data[r][c]))
                {
					
					ret[index] = DEM2->data[r][c];
				}else{
					pcr::setMV(ret[index]);
				}
			}
	}
	
	delete DEM2;
	
}



inline void EMSCRIPTEN_KEEPALIVE do_algo_demhydro(
    float *ret,
    int w, 
    int h,
    float * data_dem,
    float delta,
    int iters
)
{
    GeoMapf * DEM = new GeoMapf(data_dem,w,h,0.0,0.0, 1.0,1.0);
	

    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,/*0.00001*/delta,iters);//SpreadDirectionalAbsMaxMD(Seeds,DEM,GradX1,GradX2,GradY1,GradY2);

    for(int r = 0; r < DEM->Rows(); r++) {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            int index = r* DEM->Cols() + c;
            if(!pcr::isMV(DEM->data[r][c]))
            {
                ret[index] = DEM2->data[r][c];
            }else
            {
                ret[index] = data_dem[index];
            }
        }
    }

    delete DEM2;

}

inline void EMSCRIPTEN_KEEPALIVE do_algo_accu(float * ret, float * dem, int w, int h, float in_dx, float delta, int iters)
{
	
		GeoMapf * DEM = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,/*0.00001*/delta,iters);
	
	GeoMapf * GradX1 = DEM->GetCopy();
	GeoMapf * GradX2 = DEM->GetCopy();
	GeoMapf * GradY1 = DEM->GetCopy();
	GeoMapf * GradY2 = DEM->GetCopy();
	
	
	
	//get new normalized flux network
        //#pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {

                    float gx1 =std::min(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L));
                    float gx2 =std::max(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R));
                    float gy1 =std::min(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L));
                    float gy2 =std::max(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R));

                    float gtot = std::max(1e-12f,std::fabs(gx1) + std::fabs(gx2) + std::fabs(gy1) + std::fabs(gy2));

                    GradX1->data[r][c] = gx1/gtot;
                    GradX2->data[r][c] = gx2/gtot;
                    GradY1->data[r][c] = gy1/gtot;
                    GradY2->data[r][c] = gy2/gtot;

                } else
                {
                    pcr::setMV(GradX1->data[r][c]);
                    pcr::setMV(GradX2->data[r][c]);
                    pcr::setMV(GradY1->data[r][c]);
                    pcr::setMV(GradY2->data[r][c]);
                }
            }
        }
		
		
        //do flow accumulation
        GeoMapf * q;


        //MaskedRaster<float> raster_data4();
        GeoMapf *Rain = DEM->GetCopy1();

				
        q = SpreadFlowMD2(Rain,GradX1,GradX2,GradY1,GradY2,iters);
			
			for(int r = 0; r < DEM->Rows(); r++) {
            for(int c = 0; c < DEM->Cols(); c++)
            {
					int index = r* DEM->Cols() + c;
                if(!pcr::isMV(DEM->data[r][c]))
                {
					
					ret[index] = q->data[r][c];
				}else{
					pcr::setMV(ret[index]);
				}
			}
	}
	
	delete q;
	delete Rain;
	delete GradX1;
	delete GradX2;
	delete GradY1;
	delete GradY2;
	delete DEM2;
	
}

inline void EMSCRIPTEN_KEEPALIVE do_algo_ldd(float * ret, float * dem, int w, int h, float in_dx, float delta, int iters)
{
	
	GeoMapf * DEM = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,/*0.00001*/delta,iters);

	
	//get new normalized flux network
        //#pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                int index = r* DEM->Cols() + c;
				
				if (!pcr::isMV(DEM->data[r][c])) {

                    float gx1 =std::fabs(std::min(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L)));
                    float gx2 =std::fabs(std::max(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R)));
                    float gy1 =std::fabs(std::min(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L)));
                    float gy2 =std::fabs(std::max(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R)));
                        if(gx1 > 0.0)
                        {
                            if(gy1 > 0.0)
                            {
                                if(gy1 > gx1)
                                {
                                    ret[index] = 2;
                                }else{
                                    ret[index] = 4;
                                }
                            }else if(gy2 > 0.0)
                            {
                                if(gy2 > gx1)
                                {
                                    ret[index] = 8;
                                }else{
                                    ret[index] = 4;
                                }
                            }else{
                                ret[index] = 4;
                                
                            }
                        }else if(gx2 > 0.0)
                        {
                            if(gy1 > 0.0)
                            {
                                if(gy1 > gx2)
                                {
                                    ret[index] = 2;
                                }else{
                                    ret[index] = 6;
                                }
                            }else if(gy2 > 0.0)
                            {
                                if(gy2 > gx2)
                                {
                                    ret[index] = 8;
                                }else{
                                    ret[index] = 6;
                                }
                            }else{
                                ret[index] = 6;
                                
                            }
                        }else if(gy1 >0.0)
                        {
                            ret[index] = 2;
                        }else if(gy2 >0.0)
                        {
                            ret[index] = 8; 
                        }
                } else
                {
                    pcr::setMV(ret[index]);
                }
            }
        }
		
	
	delete DEM2;
}


inline void EMSCRIPTEN_KEEPALIVE do_algo_demchannelize(int w, int h, float in_dx, float delta,float * dem, float * chanmask, float * dem2)
{
    //what we want to do is create an alternative second version of the DEM, just for the purpose of the drainage network creation
    //we can do so by altering all the chanmask cells with value 1 within the DEM, so that they are also monotonically decreasing in elevation, 
    //but are allways lower in value than all their neighbors
    //this does alter slopes a lot, so it means that it must only be used for flow direction networks, not for actual flow/discharge modelling

	/*GeoMapf * DEM = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * MASK = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);


    //sweep
    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(iter < iter_max)
    {
        iter ++;
        change = false;

        if(iter%2 == 0)
        {
            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float z = DEM->data[r][c];
                    bool m = MASK->data[r][c] > 0.5? true:false;

                    if((!pcr::isMV(z)) && m)
                    {
                        
                        //get all 4 neighbors dem
                        //get all 4 nieghbors channelmask


                       float z_x1 = z;
                       float z_x2 = z;
                       float z_y1 = z;
                       float z_y2 = z;
                       bool m_x1 = false;
                       bool m_x2 = false;
                       bool m_y1 = false;
                       bool m_y2 = false;

                        if(r > 0)
                        {
                            if(!pcr::isMV(DEM->data[r-1][c]))
                            {
                                z_y1 = DEM->data[r-1][c];
                                m_y1 = MASK->data[r-1][c] > 0.5? true: false;
                            }
                        }
                        if( r < map->data.nr_rows())
                        {
                            if(!pcr::isMV(DEM->data[r+1][c]))
                            {
                                z_y2 = DEM->data[r+1][c];
                                m_y2 = MASK->data[r+1][c] > 0.5? true: false;
                            }
                        }
                        if(c > 0)
                        {
                            if(!pcr::isMV(DEM->data[r][c-1]))
                            {
                                z_x1 = DEM->data[r][c-1];
                                m_x1 = MASK->data[r][c-1] > 0.5? true: false;
                            }
                        }
                        if(c < map->data.nr_cols())
                        {
                            if(!pcr::isMV(DEM->data[r][c+1]))
                            {
                                z_x2 = DEM->data[r][c+1];
                                m_x2 = MASK->data[r][c+1] > 0.5? true: false;
                            }
                        }
                            
                        //make sure it is at least lower than upstream channel cell
                        

                        //make sure it is also lower than all other non-channel neighbors
                        


                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float z = DEM->data[r][c];

                    if(!pcr::isMV(z))
                    {
                        



                    }

                }

            }
        }else
            {
                //first we move in right-lower direction
                for(int r = 0; r < map->data.nr_rows();r++)
                {
                    for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                    {
                        float z = DEM->data[r][c];

                        if(!pcr::isMV(z))
                        {
                           



                        }
                    }
                }


                //then we move in left-upper direction
                for(int r = map->data.nr_rows()-1; r > -1 ;r--)
                {
                    for(int c = 0; c < map->data.nr_cols();c++)
                    {
                        float z = DEM->data[r][c];

                        if(!pcr::isMV(z))
                        {
                            



                        }

                    }
            }


        }


        first = false;

    }
*/
 


}
}

#endif
