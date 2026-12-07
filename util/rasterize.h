
#ifndef RASTERIZE_UTIL_H
#define RASTERIZE_UTIL_H
#include "lsm_vector2.h"

extern "C"
{
    


inline void Bresenham_Drawline(int x0, int y0, int x1, int y1, std::function<bool(int,int,int,int)> f)
{
  int dx =  abs (x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs (y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy, e2; /* error value e_xy */

  for (;;){  /* loop */
    if(!f(x0,y0,x1,y1))
    {
        break;
    }
    if (x0 == x1 && y0 == y1) break;
    e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; } /* e_xy+e_x > 0 */
    if (e2 <= dx) { err += dx; y0 += sy; } /* e_xy+e_y < 0 */
  }
}


inline float direction(LSMVector2 pi, LSMVector2 pj, LSMVector2 pk) {
	return (pk.x - pi.x) * (pj.y - pi.y) - (pj.x - pi.x) * (pk.y - pi.y);
}

inline bool onSegment(LSMVector2 pi, LSMVector2 pj, LSMVector2 pk) {
	if (std::min(pi.x, pj.x) <= pk.x && pk.x <= std::max(pi.x, pj.x)
		&& std::min(pi.y, pj.y) <= pk.y && pk.y <= std::max(pi.y, pj.y)) {
		return true;
	} else {
		return false;
	}
}

inline bool segmentIntersect(LSMVector2 p1, LSMVector2 p2, LSMVector2 p3, LSMVector2 p4) {

	if(std::fabs(p4.x - p3.x) < 1e-10 && std::fabs(p4.y - p3.y) < 1e-10)
	{
		return false;
	}

	float d1 = direction(p3, p4, p1);
	float d2 = direction(p3, p4, p2);
	float d3 = direction(p1, p2, p3);
	float d4 = direction(p1, p2, p4);

	if (((d1 > 0.0 && d2 <  0.0) || (d1 <  0.0 && d2 >  0.0)) && ((d3 >  0.0 && d4 <  0.0) || (d3 <  0.0 && d4 >  0.0))) {
		return true;
	} else if (d1 ==  0.0 && onSegment(p3, p4, p1)) {
		return true;
	} else if (d2 ==  0.0 && onSegment(p3, p4, p2)) {
		return true;
	} else if (d3 ==  0.0 && onSegment(p1, p2, p3)) {
		return true;
	} else if (d4 ==  0.0 && onSegment(p1, p2, p4)) {
		return true;
	} else {
		return false;
	}
}
	
    

inline void EMSCRIPTEN_KEEPALIVE rasterize_reservoirs(GeoMapf * target, int shapes, float * point, float * lengths, float * types)
{
    //coordinates are already in pixel space
    float target_West = 0.0;
    float target_North = 0.0;
    float target_cellSizeX = 1.0;
    float target_cellSizeY = 1.0;

	    int index_values = 0;
	    int index_point = 0;
        
    for(int k=0; k< shapes; k++)
	{
        
		int point_count = lengths[k];
        int type = types[k];
		
        printf("rasterizing shape %i  points: %i  type: %i",k, point_count,type);


		std::vector<float> px;
		std::vector<float> py;

		
		for(int j = 0;j < point_count; j++)
		{
			float pxj = point[index_point*2];
			float pyj = point[index_point*2 + 1];
			
			px.push_back(pxj);
			py.push_back(pyj);
			
			index_values ++;
			index_point ++;
			
		}

        //polyline 
		if(point_count > 1 && type == 0)
		{
			//for each line
			 FF::cout << " polyline " << point_count << " " << px.at(0) << " " << py.at(0) << " "  << px.at(1) << " " << py.at(1) << std::endl;

			  //make a series of induvidual line segments
			for(int i = 0; i < point_count-1; i++)
			{
				LSMVector2 p1 = LSMVector2(px.at(i),py.at(i));
				LSMVector2 p2 = LSMVector2(px.at(i+1),py.at(i+1));

				float ulx = target_West;
				float uly = target_North;
				float brx=  ulx + ((float)(target->nrCols()) * target_cellSizeX);
				float bry=  uly + ((float)(target->nrRows()) * target_cellSizeY);

				float xmin = ulx;
				float xmax = brx;
				float ymin = uly;
				float ymax = bry;
				if(xmax < xmin)
				{
					float temp = xmax;
					xmax = xmin; xmin = temp;
				}
				if(ymax < ymin)
				{
					float temp = ymax;
					ymax = ymin; ymin = temp;
				}
				
				printf("point %f %f %f %f ",p1.x,p1.y,p2.x,p2.y);
				printf("map %f %f %f %f ",ulx,uly,brx,bry);
				//see if the points are outside of the bounds of the map
				if((p1.x < xmin && p2.x < xmin) || (p1.x > xmax && p2.x > xmax))
				{
					continue;
				}
				if((p1.y < ymin && p2.y < ymin) || (p1.y > ymax && p2.y > ymax))
				{
					continue;
				}

				//if so, cut the line by the edge of the map
				if(p1.x < xmin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(xmin - p1.x)/std::max(1e-20f,std::fabs(dir.x));
					p1.x = xmin;
					p1.y = p1.y + units * dir.y;
				}
				if(p2.x > xmax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(xmax - p2.x)/std::max(1e-20f,std::fabs(dir.x));
					p2.x = xmax;
					p2.y = p2.y - units * dir.y;
				}

				if(p2.x < xmin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(xmin - p2.x)/std::max(1e-20f,std::fabs(dir.x));
					p2.x = xmin;
					p2.y = p2.y + units * dir.y;
				}
				if(p1.x > xmax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(xmax - p1.x)/std::max(1e-20f,std::fabs(dir.x));
					p1.x = xmax;
					p1.y = p1.y - units * dir.y;
				}



				if(p1.y < ymin)
				{
					//move p1 to miny;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(ymin - p1.y)/std::max(1e-20f,std::fabs(dir.y));
					p1.y = ymin;
					p1.x = p1.x + units * dir.x;
				}
				if(p2.y > ymax)
				{
					//move p1 to miny;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(ymax - p2.y)/std::max(1e-20f,std::fabs(dir.y));
					p2.y = ymax;
					p2.x = p2.x - units * dir.x;
				}

				if(p2.y < ymin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(ymin - p2.y)/std::max(1e-20f,std::fabs(dir.y));
					p2.y = ymin;
					p2.x = p2.x + units * dir.x;
				}
				if(p1.y > ymax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(ymax - p1.y)/std::max(1e-20f,std::fabs(dir.y));
					p1.y = ymax;
					p1.x = p1.x - units * dir.x;
				}
				//use bresenhams line algorithm, as it produces single-width lines that work better for flux counting

				{
					int r0 = (p1.y - target_North)/target_cellSizeY;
					int c0 = (p1.x - target_West)/target_cellSizeX;
					int r1 = (p2.y - target_North)/target_cellSizeY;
					int c1 = (p2.x - target_West)/target_cellSizeX;
					
					
					printf("line segment: %i %i %i %i  ", r0,c0,r1,c1);
	
                    r0 = std::max(0, std::min(target->nrRows()-1,r0));
					r1 = std::max(0, std::min(target->nrRows()-1,r1));
					c0 = std::max(0, std::min(target->nrCols()-1,c0));
					c1 = std::max(0, std::min(target->nrCols()-1,c1));

					Bresenham_Drawline(c0,r0,c1,r1,[target ,k,r0,c0,c1,r1](int c, int r, int cl0, int rl0){

						if (r > -1 && c > -1 && r < target->nrRows() && c < target->nrCols())
						{
							target->data[r][c] = k;
						}
                        return true;
						
					});
				}
			}
	
	
			
		}else if(point_count > 1 && type == 1)
		{
            
            printf("rasterize polygon \n");
			float rmin = 0;
			float rmax = 0;
			float cmin = 0;
			float cmax = 0;
			
			bool is_first = true;
			for(int i = 0; i < point_count; i++)
			{
				if(is_first)
				{
					is_first=false;
					rmin = py.at(i);
					rmax = py.at(i);
					cmin = px.at(i);
					cmax = px.at(i);
					
				}else{
					rmin = std::min(rmin,py.at(i));
					rmax = std::max(rmax,py.at(i));
					cmin = std::min(cmin,px.at(i));
					cmax = std::max(cmax,px.at(i));
				}
				
			}
			
			
			rmin = std::max(0.0f, std::min((float)(target->nrRows()-1.0f),rmin));
			rmax = std::max(0.0f, std::min((float)(target->nrRows()-1.0f),rmax));
			cmin = std::max(0.0f, std::min((float)(target->nrCols()-1.0f),cmin));
			cmax = std::max(0.0f, std::min((float)(target->nrCols()-1.0f),cmax));
			
			
			float ptargetx = rmax + 1.0;
			float ptargety = cmax + 1.0;
			
			for(int r = rmin; r < rmax; r++)
			{
				for(int c = cmin; c < cmax; c++)
				{
					int intersections = 0;
					float pxh = c;
					float pyh = r;
					
					for(int i = 0; i < point_count; i++)
					{
						int ip = i+1;
						if(ip > point_count -1)
						{
							ip = 0;
						}
						
						float lsx1 = px.at(i);
						float lsx2 = px.at(ip);
						float lsy1 = py.at(i);
						float lsy2 = py.at(ip);
						
						//is there an intersection
						bool intersect = segmentIntersect(LSMVector2(pxh,pyh),LSMVector2(ptargetx,ptargety),LSMVector2(lsx1,lsy1),LSMVector2(lsx2,lsy2));
						if(intersect)
						{
							intersections ++;
						}
					}
				
					bool pixel_is_in = (intersections % 2 != 0);
					
					if(pixel_is_in)
					{
						if (r > -1 && c > -1 && r < target->nrRows() && c < target->nrCols())
						{
							target->data[r][c] = k;
						}

					}
					
				}
				
			}
            
            
        }else if(point_count == 1)
        {

            LSMVector2 p1 = LSMVector2(px.at(0),py.at(0));

            float ulx = target_West;
            float uly = target_North;
            float brx=  ulx + ((float)(target->nrCols()) * target_cellSizeX);
            float bry=  uly + ((float)(target->nrRows()) * target_cellSizeY);

            float xmin = ulx;
            float xmax = brx;
            float ymin = uly;
            float ymax = bry;
            if(xmax < xmin)
            {
                float temp = xmax;
                xmax = xmin; xmin = temp;
            }
            if(ymax < ymin)
            {
                float temp = ymax;
                ymax = ymin; ymin = temp;
            }
            
            printf("point %f %f  \n ",p1.x,p1.y);
            printf("map %f %f %f %f \n ",ulx,uly,brx,bry);
            //see if the points are outside of the bounds of the map
            if((p1.x < xmin && p1.x > xmax) || (p1.y < ymin && p1.y > ymax))
            {
                continue;
            }

            {
					int r0 = (p1.y - target_North)/target_cellSizeY;
					int c0 = (p1.x - target_West)/target_cellSizeX;

            		printf("r: %i c: %i \n",r0 ,c0);

            	    if (r0 > -1 && c0 > -1 && r0 < target->nrRows() && c0 < target->nrCols())
            	    {
						target->data[r0][c0] = k;
            	    }

            }


        }



    }



}


	
inline void EMSCRIPTEN_KEEPALIVE do_rasterize_shapes(float*ret,float*data_dem,int w, int h, float * point,
float * values, float * lengths, float * types, float in_dx, int shapes, int do_set)
{
	
	printf("rasterize shapes %i \n", shapes);
	
	//go over all shapes 
	GeoMapf * DEM = new GeoMapf(data_dem,w,h,0.0,0.0, 1.0,1.0);
	GeoMapf * Mask = DEM;
	int index_values = 0;
	int index_point = 0;
	
	if(do_set == 0)
	{

	
		for(int k=0; k< shapes; k++)
		{
			
			int point_count = lengths[k];
			float type = types[k];
			
			printf("shape %i number of points: %i type %f \n",k,point_count, type);
			
			std::vector<float> px;
			std::vector<float> py;
			std::vector<float> val;
			
			for(int j = 0;j < point_count; j++)
			{
				float pxj = point[index_point*2];
				float pyj = point[index_point*2 + 1];
				float valj = values[index_values];
				
				px.push_back(pxj);
				py.push_back(pyj);
				val.push_back(valj);
				
				index_values ++;
				index_point ++;
				
			}
			
			//polyline 
			if(type > -0.5 && type < 0.5)
			{
				//for each line
				
				//make a series of induvidual line segments
				for(int i = 0; i < point_count-1; i++)
				{
					LSMVector2 p1 = LSMVector2(px.at(i),py.at(i));
					LSMVector2 p2 = LSMVector2(px.at(i+1),py.at(i+1));
					float val0 = val.at(i);
					float val1 = val.at(i+1);

					float ulx = Mask->West();
					float uly = Mask->North();
					float brx=  ulx + ((float)(Mask->nrCols()) * Mask->cellSizeX());
					float bry=  uly + ((float)(Mask->nrRows()) * Mask->cellSizeY());

					float xmin = ulx;
					float xmax = brx;
					float ymin = uly;
					float ymax = bry;
					if(xmax < xmin)
					{
						float temp = xmax;
						xmax = xmin; xmin = temp;
					}
					if(ymax < ymin)
					{
						float temp = ymax;
						ymax = ymin; ymin = temp;
					}
					
					printf("point %f %f %f %f ",p1.x,p1.y,p2.x,p2.y);
					printf("map %f %f %f %f ",ulx,uly,brx,bry);
					//see if the points are outside of the bounds of the map
					if((p1.x < xmin && p2.x < xmin) || (p1.x > xmax && p2.x > xmax))
					{
						continue;
					}
					if((p1.y < ymin && p2.y < ymin) || (p1.y > ymax && p2.y > ymax))
					{
						continue;
					}

					//if so, cut the line by the edge of the map
					if(p1.x < xmin)
					{
						//move p1 to minx;
						LSMVector2 dir = (p2-p1).Normalize();
						float units = std::fabs(xmin - p1.x)/std::max(1e-20f,std::fabs(dir.x));
						p1.x = xmin;
						p1.y = p1.y + units * dir.y;
					}
					if(p2.x > xmax)
					{
						//move p1 to minx;
						LSMVector2 dir = (p2-p1).Normalize();
						float units = std::fabs(xmax - p2.x)/std::max(1e-20f,std::fabs(dir.x));
						p2.x = xmax;
						p2.y = p2.y - units * dir.y;
					}

					if(p2.x < xmin)
					{
						//move p1 to minx;
						LSMVector2 dir = (p1-p2).Normalize();
						float units = std::fabs(xmin - p2.x)/std::max(1e-20f,std::fabs(dir.x));
						p2.x = xmin;
						p2.y = p2.y + units * dir.y;
					}
					if(p1.x > xmax)
					{
						//move p1 to minx;
						LSMVector2 dir = (p1-p2).Normalize();
						float units = std::fabs(xmax - p1.x)/std::max(1e-20f,std::fabs(dir.x));
						p1.x = xmax;
						p1.y = p1.y - units * dir.y;
					}



					if(p1.y < ymin)
					{
						//move p1 to miny;
						LSMVector2 dir = (p2-p1).Normalize();
						float units = std::fabs(ymin - p1.y)/std::max(1e-20f,std::fabs(dir.y));
						p1.y = ymin;
						p1.x = p1.x + units * dir.x;
					}
					if(p2.y > ymax)
					{
						//move p1 to miny;
						LSMVector2 dir = (p2-p1).Normalize();
						float units = std::fabs(ymax - p2.y)/std::max(1e-20f,std::fabs(dir.y));
						p2.y = ymax;
						p2.x = p2.x - units * dir.x;
					}

					if(p2.y < ymin)
					{
						//move p1 to minx;
						LSMVector2 dir = (p1-p2).Normalize();
						float units = std::fabs(ymin - p2.y)/std::max(1e-20f,std::fabs(dir.y));
						p2.y = ymin;
						p2.x = p2.x + units * dir.x;
					}
					if(p1.y > ymax)
					{
						//move p1 to minx;
						LSMVector2 dir = (p1-p2).Normalize();
						float units = std::fabs(ymax - p1.y)/std::max(1e-20f,std::fabs(dir.y));
						p1.y = ymax;
						p1.x = p1.x - units * dir.x;
					}
					//use bresenhams line algorithm, as it produces single-width lines that work better for flux counting

					{
						int r0 = (p1.y - DEM->north())/DEM->cellSizeY();
						int c0 = (p1.x - DEM->west())/DEM->cellSizeX();
						int r1 = (p2.y - DEM->north())/DEM->cellSizeY();
						int c1 = (p2.x - DEM->west())/DEM->cellSizeX();
						
						
						printf("line segment: %i %i %i %i  ", r0,c0,r1,c1);
		

						float celldist = std::sqrt(((float)(r1)-(float)(r0)) *((float)(r1)-(float)(r0)) + ((float)(c1)-(float)(c0))*((float)(c1)-(float)(c0)));
						r0 = std::max(0, std::min(DEM->nrRows()-1,r0));
						r1 = std::max(0, std::min(DEM->nrRows()-1,r1));
						c0 = std::max(0, std::min(DEM->nrCols()-1,c0));
						c1 = std::max(0, std::min(DEM->nrCols()-1,c1));

						Bresenham_Drawline(c0,r0,c1,r1,[DEM, celldist,val1,val0,r0,c0,c1,r1](int c, int r, int cl0, int rl0){

							r = std::max(0, std::min(DEM->nrRows()-1,r));
							c = std::max(0, std::min(DEM->nrCols()-1,c));
							
							float dist0 = std::sqrt(((float)(r)-(float)(r0)) *((float)(r)-(float)(r0)) + ((float)(c)-(float)(c0))*((float)(c)-(float)(c0)));
							
							double valfinal = val1 * (dist0/std::max(0.00001f,celldist)) + val0 * (1.0- (dist0/std::max(0.00001f,celldist)));
							DEM->data[r][c] += valfinal;
                            return true;
						});
					}
				}
		
		
				
			}
			//polygon
			if(type > 0.5 && type < 1.5&& px.size() > 2 && py.size() > 2 && val.size() > 0)
			{

				float rmin = 0;
				float rmax = 0;
				float cmin = 0;
				float cmax = 0;
				
				bool is_first = true;
				for(int i = 0; i < point_count; i++)
				{
					if(is_first)
					{
						is_first=false;
						rmin = py.at(i);
						rmax = py.at(i);
						cmin = px.at(i);
						cmax = px.at(i);
						
					}else{
						rmin = std::min(rmin,py.at(i));
						rmax = std::max(rmax,py.at(i));
						cmin = std::min(cmin,px.at(i));
						cmax = std::max(cmax,px.at(i));
					}
					
				}

				rmin = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmin));
				rmax = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmax));
				cmin = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmin));
				cmax = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmax));
				
				
				float valfinal = val.at(0);
				
				float ptargetx = rmax + 1.0;
				float ptargety = cmax + 1.0;
				
				for(int r = rmin; r < rmax; r++)
				{
					for(int c = cmin; c < cmax; c++)
					{
						int intersections = 0;
						float pxh = c;
						float pyh = r;
						
						for(int i = 0; i < point_count; i++)
						{
							int ip = i+1;
							if(ip > point_count -1)
							{
								ip = 0;
							}
							
							float lsx1 = px.at(i);
							float lsx2 = px.at(ip);
							float lsy1 = py.at(i);
							float lsy2 = py.at(ip);
							
							//is there an intersection
							bool intersect = segmentIntersect(LSMVector2(pxh,pyh),LSMVector2(ptargetx,ptargety),LSMVector2(lsx1,lsy1),LSMVector2(lsx2,lsy2));
							if(intersect)
							{
								intersections ++;
							}
						}
					
						bool pixel_is_in = (intersections % 2 != 0);
						
						if(pixel_is_in)
						{
							DEM->data[r][c] += valfinal;
						}
						
					}
					
				}

			
				
			}
			
			//circle
			if(type > 1.5 && type < 2.5 && px.size() > 1 && py.size() > 1 && val.size() > 0)
			{
				LSMVector2 p1 = LSMVector2(px.at(0),py.at(0));
				LSMVector2 p2 = LSMVector2(px.at(1),py.at(1));
				
				float ptargetx = p1.x;
				float ptargety = p1.y;
				
				float valfinal = val.at(0);
				float radius = std::sqrt((p1.x - p2.x)*(p1.x-p2.x) +(p1.y - p2.y)*(p1.y-p2.y)) ;
				float radiussq = radius * radius;
				
				float rmin = p1.y - radius;
				float rmax = p1.y + radius;
				float cmin = p1.x - radius;
				float cmax = p1.x + radius;
				
				rmin = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmin));
				rmax = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmax));
				cmin = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmin));
				cmax = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmax));
						
				for(int r = rmin; r < rmax; r++)
				{
					for(int c = cmin; c < cmax; c++)
					{
						float px = c ;
						float py = r;
						
						float dist_orgsq = (px - ptargetx)*(px - ptargetx)  + (py - ptargety) *(py - ptargety) ;
						
						if(radiussq >= dist_orgsq)
						{
							DEM->data[r][c] += valfinal;
						}
						
					}
				}
			}
			
			
		}	

	}else
	{
		
	
		for(int k=0; k< shapes; k++)
		{
			
			int point_count = lengths[k];
			float type = types[k];

			std::vector<float> px;
			std::vector<float> py;
			std::vector<float> val;
			
			for(int j = 0;j < point_count; j++)
			{
				float pxj = point[index_point*2];
				float pyj = point[index_point*2 + 1];
				float valj = values[index_values];
				
				px.push_back(pxj);
				py.push_back(pyj);
				val.push_back(valj);
				
				index_values ++;
				index_point ++;
				
			}
			
			//polyline 
			if(type > -0.5 && type < 0.5)
			{
				//for each line
				
				//make a series of induvidual line segments
				for(int i = 0; i < point_count-1; i++)
				{
					LSMVector2 p1 = LSMVector2(px.at(i),py.at(i));
					LSMVector2 p2 = LSMVector2(px.at(i+1),py.at(i+1));
					float val0 = val.at(i);
					float val1 = val.at(i+1);

					float ulx = Mask->West();
					float uly = Mask->North();
					float brx=  ulx + ((float)(Mask->nrCols()) * Mask->cellSizeX());
					float bry=  uly + ((float)(Mask->nrRows()) * Mask->cellSizeY());

					float xmin = ulx;
					float xmax = brx;
					float ymin = uly;
					float ymax = bry;
					if(xmax < xmin)
					{
						float temp = xmax;
						xmax = xmin; xmin = temp;
					}
					if(ymax < ymin)
					{
						float temp = ymax;
						ymax = ymin; ymin = temp;
					}

					//see if the points are outside of the bounds of the map
					if((p1.x < xmin && p2.x < xmin) || (p1.x > xmax && p2.x > xmax))
					{
						continue;
					}
					if((p1.y < ymin && p2.y < ymin) || (p1.y > ymax && p2.y > ymax))
					{
						continue;
					}

					//if so, cut the line by the edge of the map
					if(p1.x < xmin)
					{
						//move p1 to minx;
						LSMVector2 dir = (p2-p1).Normalize();
						float units = std::fabs(xmin - p1.x)/std::max(1e-20f,std::fabs(dir.x));
						p1.x = xmin;
						p1.y = p1.y + units * dir.y;
					}
					if(p2.x > xmax)
					{
						//move p1 to minx;
						LSMVector2 dir = (p2-p1).Normalize();
						float units = std::fabs(xmax - p2.x)/std::max(1e-20f,std::fabs(dir.x));
						p2.x = xmax;
						p2.y = p2.y - units * dir.y;
					}

					if(p2.x < xmin)
					{
						//move p1 to minx;
						LSMVector2 dir = (p1-p2).Normalize();
						float units = std::fabs(xmin - p2.x)/std::max(1e-20f,std::fabs(dir.x));
						p2.x = xmin;
						p2.y = p2.y + units * dir.y;
					}
					if(p1.x > xmax)
					{
						//move p1 to minx;
						LSMVector2 dir = (p1-p2).Normalize();
						float units = std::fabs(xmax - p1.x)/std::max(1e-20f,std::fabs(dir.x));
						p1.x = xmax;
						p1.y = p1.y - units * dir.y;
					}



					if(p1.y < ymin)
					{
						//move p1 to miny;
						LSMVector2 dir = (p2-p1).Normalize();
						float units = std::fabs(ymin - p1.y)/std::max(1e-20f,std::fabs(dir.y));
						p1.y = ymin;
						p1.x = p1.x + units * dir.x;
					}
					if(p2.y > ymax)
					{
						//move p1 to miny;
						LSMVector2 dir = (p2-p1).Normalize();
						float units = std::fabs(ymax - p2.y)/std::max(1e-20f,std::fabs(dir.y));
						p2.y = ymax;
						p2.x = p2.x - units * dir.x;
					}

					if(p2.y < ymin)
					{
						//move p1 to minx;
						LSMVector2 dir = (p1-p2).Normalize();
						float units = std::fabs(ymin - p2.y)/std::max(1e-20f,std::fabs(dir.y));
						p2.y = ymin;
						p2.x = p2.x + units * dir.x;
					}
					if(p1.y > ymax)
					{
						//move p1 to minx;
						LSMVector2 dir = (p1-p2).Normalize();
						float units = std::fabs(ymax - p1.y)/std::max(1e-20f,std::fabs(dir.y));
						p1.y = ymax;
						p1.x = p1.x - units * dir.x;
					}
					//use bresenhams line algorithm, as it produces single-width lines that work better for flux counting

					{
						int r0 = (p1.y - DEM->north())/DEM->cellSizeY();
						int c0 = (p1.x - DEM->west())/DEM->cellSizeX();
						int r1 = (p2.y - DEM->north())/DEM->cellSizeY();
						int c1 = (p2.x - DEM->west())/DEM->cellSizeX();


						float celldist = std::sqrt(((float)(r1)-(float)(r0)) *((float)(r1)-(float)(r0)) + ((float)(c1)-(float)(c0))*((float)(c1)-(float)(c0)));
						r0 = std::max(0, std::min(DEM->nrRows()-1,r0));
						r1 = std::max(0, std::min(DEM->nrRows()-1,r1));
						c0 = std::max(0, std::min(DEM->nrCols()-1,c0));
						c1 = std::max(0, std::min(DEM->nrCols()-1,c1));

						Bresenham_Drawline(c0,r0,c1,r1,[DEM, celldist,val1,val0,r0,c0,c1,r1](int c, int r, int cl0, int rl0){

							r = std::max(0, std::min(DEM->nrRows()-1,r));
							c = std::max(0, std::min(DEM->nrCols()-1,c));
							
							float dist0 = std::sqrt(((float)(r)-(float)(r0)) *((float)(r)-(float)(r0)) + ((float)(c)-(float)(c0))*((float)(c)-(float)(c0)));
							
							double valfinal = val1 * (dist0/std::max(0.00001f,celldist)) + val0 * (1.0- (dist0/std::max(0.00001f,celldist)));
							DEM->data[r][c] = valfinal;
                            return true;
						});
					}
				}
		
		
				
			}
			//polygon
			if(type > 0.5 && type < 1.5&& px.size() > 2 && py.size() > 2 && val.size() > 0)
            {
				float rmin = 0;
				float rmax = 0;
				float cmin = 0;
				float cmax = 0;
				
				bool is_first = true;
				for(int i = 0; i < point_count; i++)
				{
					if(is_first)
					{
						is_first=false;
						rmin = py.at(i);
						rmax = py.at(i);
						cmin = px.at(i);
						cmax = px.at(i);
						
					}else{
						rmin = std::min(rmin,py.at(i));
						rmax = std::max(rmax,py.at(i));
						cmin = std::min(cmin,px.at(i));
						cmax = std::max(cmax,px.at(i));
					}
					
                }
				
				rmin = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmin));
				rmax = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmax));
				cmin = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmin));
				cmax = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmax));
				
				

				float valfinal = val.at(0);
				
				float ptargetx = rmax + 1.0;
				float ptargety = cmax + 1.0;
				
				for(int r = rmin; r < rmax; r++)
				{
					for(int c = cmin; c < cmax; c++)
					{
						int intersections = 0;
						float pxh = c;
						float pyh = r;
						
						for(int i = 0; i < point_count; i++)
						{
							int ip = i+1;
							if(ip > point_count -1)
							{
								ip = 0;
							}
							
							float lsx1 = px.at(i);
							float lsx2 = px.at(ip);
							float lsy1 = py.at(i);
							float lsy2 = py.at(ip);
							
							//is there an intersection
							bool intersect = segmentIntersect(LSMVector2(pxh,pyh),LSMVector2(ptargetx,ptargety),LSMVector2(lsx1,lsy1),LSMVector2(lsx2,lsy2));
							if(intersect)
							{
								intersections ++;
							}
						}
					
						bool pixel_is_in = (intersections % 2 != 0);
						
						if(pixel_is_in)
						{
							DEM->data[r][c] = valfinal;
						}
						
					}
					
				}

			
				
			}
			
			//circle
			if(type > 1.5 && type < 2.5 && px.size() > 1 && py.size() > 1 && val.size() > 0)
			{
				LSMVector2 p1 = LSMVector2(px.at(0),py.at(0));
				LSMVector2 p2 = LSMVector2(px.at(1),py.at(1));
				
				float ptargetx = p1.x;
				float ptargety = p1.y;
				
				float valfinal = val.at(0);
				float radius = std::sqrt((p1.x - p2.x)*(p1.x-p2.x) +(p1.y - p2.y)*(p1.y-p2.y)) ;
				float radiussq = radius * radius;
				
				float rmin = p1.y - radius;
				float rmax = p1.y + radius;
				float cmin = p1.x - radius;
				float cmax = p1.x + radius;
				
				rmin = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmin));
				rmax = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmax));
				cmin = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmin));
				cmax = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmax));
						
				for(int r = rmin; r < rmax; r++)
				{
					for(int c = cmin; c < cmax; c++)
					{
						float px = c ;
						float py = r;
						
						float dist_orgsq = (px - ptargetx)*(px - ptargetx)  + (py - ptargety) *(py - ptargety) ;
						
						if(radiussq >= dist_orgsq)
						{
							DEM->data[r][c] = valfinal;
						}
						
					}
				}
			}
			
			
		}	
	}
	
	for(int r = 0; r < DEM->Rows(); r++) {
            for(int c = 0; c < DEM->Cols(); c++)
            {
					int index = r* DEM->Cols() + c;
                if(!pcr::isMV(DEM->data[r][c]))
                {
					
					ret[index] = DEM->data[r][c];
				}
			}
	}

	
}


	
inline void EMSCRIPTEN_KEEPALIVE do_raster_shape_props(float*data_dem,int w, int h, float * point,
float * values, float * lengths, float * types, float in_dx, int shapes)
{
	
	printf("rasterize shapes %i \n", shapes);
	
	//go over all shapes 
	GeoMapf * DEM = new GeoMapf(data_dem,w,h,0.0,0.0, 1.0,1.0);
	GeoMapf * Mask = DEM;
	int index_values = 0;
	int index_point = 0;
	for(int k=0; k< shapes; k++)
	{
		
		int point_count = lengths[k];
		float type = types[k];
		
		//printf("shape %i number of points: %i type %f \n",k,point_count, type);
		
		std::vector<float> px;
		std::vector<float> py;
		std::vector<float> val;
		
		for(int j = 0;j < point_count; j++)
		{
			float pxj = point[index_point*2];
			float pyj = point[index_point*2 + 1];
			
			px.push_back(pxj);
			py.push_back(pyj);
			
			index_values ++;
			index_point ++;
			
		}
		
		FF::cout << ((type > 0.5 && type < 1.5&& px.size() > 2 && py.size() > 2) ? 1:0)<<"  " <<  px.size()<< "  " << py.size() << std::endl;
		//polyline 
		if(type > -0.5 && type < 0.5)
		{
			//for each line

			
			float avg = 0.0;

			
			  //make a series of induvidual line segments
			for(int i = 0; i < point_count-1; i++)
			{
				LSMVector2 p1 = LSMVector2(px.at(i),py.at(i));
				LSMVector2 p2 = LSMVector2(px.at(i+1),py.at(i+1));

				float ulx = Mask->West();
				float uly = Mask->North();
				float brx=  ulx + ((float)(Mask->nrCols()) * Mask->cellSizeX());
				float bry=  uly + ((float)(Mask->nrRows()) * Mask->cellSizeY());

				float xmin = ulx;
				float xmax = brx;
				float ymin = uly;
				float ymax = bry;
				if(xmax < xmin)
				{
					float temp = xmax;
					xmax = xmin; xmin = temp;
				}
				if(ymax < ymin)
				{
					float temp = ymax;
					ymax = ymin; ymin = temp;
				}
				
				//printf("point %f %f %f %f ",p1.x,p1.y,p2.x,p2.y);
				//printf("map %f %f %f %f ",ulx,uly,brx,bry);
				//see if the points are outside of the bounds of the map
				if((p1.x < xmin && p2.x < xmin) || (p1.x > xmax && p2.x > xmax))
				{
					continue;
				}
				if((p1.y < ymin && p2.y < ymin) || (p1.y > ymax && p2.y > ymax))
				{
					continue;
				}

				//if so, cut the line by the edge of the map
				if(p1.x < xmin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(xmin - p1.x)/std::max(1e-20f,std::fabs(dir.x));
					p1.x = xmin;
					p1.y = p1.y + units * dir.y;
				}
				if(p2.x > xmax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(xmax - p2.x)/std::max(1e-20f,std::fabs(dir.x));
					p2.x = xmax;
					p2.y = p2.y - units * dir.y;
				}

				if(p2.x < xmin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(xmin - p2.x)/std::max(1e-20f,std::fabs(dir.x));
					p2.x = xmin;
					p2.y = p2.y + units * dir.y;
				}
				if(p1.x > xmax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(xmax - p1.x)/std::max(1e-20f,std::fabs(dir.x));
					p1.x = xmax;
					p1.y = p1.y - units * dir.y;
				}



				if(p1.y < ymin)
				{
					//move p1 to miny;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(ymin - p1.y)/std::max(1e-20f,std::fabs(dir.y));
					p1.y = ymin;
					p1.x = p1.x + units * dir.x;
				}
				if(p2.y > ymax)
				{
					//move p1 to miny;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(ymax - p2.y)/std::max(1e-20f,std::fabs(dir.y));
					p2.y = ymax;
					p2.x = p2.x - units * dir.x;
				}

				if(p2.y < ymin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(ymin - p2.y)/std::max(1e-20f,std::fabs(dir.y));
					p2.y = ymin;
					p2.x = p2.x + units * dir.x;
				}
				if(p1.y > ymax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(ymax - p1.y)/std::max(1e-20f,std::fabs(dir.y));
					p1.y = ymax;
					p1.x = p1.x - units * dir.x;
				}
				//use bresenhams line algorithm, as it produces single-width lines that work better for flux counting

				{
					int r0 = (p1.y - DEM->north())/DEM->cellSizeY();
					int c0 = (p1.x - DEM->west())/DEM->cellSizeX();
					int r1 = (p2.y - DEM->north())/DEM->cellSizeY();
					int c1 = (p2.x - DEM->west())/DEM->cellSizeX();
					
					
					//printf("line segment: %i %i %i %i  ", r0,c0,r1,c1);
	

					float celldist = std::sqrt(((float)(r1)-(float)(r0)) *((float)(r1)-(float)(r0)) + ((float)(c1)-(float)(c0))*((float)(c1)-(float)(c0)));
					r0 = std::max(0, std::min(DEM->nrRows()-1,r0));
					r1 = std::max(0, std::min(DEM->nrRows()-1,r1));
					c0 = std::max(0, std::min(DEM->nrCols()-1,c0));
					c1 = std::max(0, std::min(DEM->nrCols()-1,c1));

					double count = 0.0;

					Bresenham_Drawline(c0,r0,c1,r1,[DEM, celldist,&avg,count,r0,c0,c1,r1](int c, int r, int cl0, int rl0){

						r = std::max(0, std::min(DEM->nrRows()-1,r));
						c = std::max(0, std::min(DEM->nrCols()-1,c));
						
						float dist0 = std::sqrt(((float)(r)-(float)(r0)) *((float)(r)-(float)(r0)) + ((float)(c)-(float)(c0))*((float)(c)-(float)(c0)));
						
						avg = std::max(avg,DEM->data[r][c]);
                        return true;
					});

					
				}
			}
	
			values[k] = avg;
			
		}
		//polygon
		if(type > 0.5 && type < 1.5&& px.size() > 2 && py.size() > 2)
		{
			float rmin = 0;
			float rmax = 0;
			float cmin = 0;
			float cmax = 0;
			
			float avg = 0.0;

			bool is_first = true;
			for(int i = 0; i < point_count; i++)
			{
				//FF::cout << "p " << px.at(i) << " " << py.at(i) << std::endl;


				if(is_first)
				{
					is_first=false;
					rmin = py.at(i);
					rmax = py.at(i);
					cmin = px.at(i);
					cmax = px.at(i);
					
				}else{
					rmin = std::min(rmin,py.at(i));
					rmax = std::max(rmax,py.at(i));
					cmin = std::min(cmin,px.at(i));
					cmax = std::max(cmax,px.at(i));
				}
				
			}

			rmin = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmin));
			rmax = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmax));
			cmin = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmin));
			cmax = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmax));

			float ptargetx = rmax + 1.0;
			float ptargety = cmax + 1.0;
			
			for(int r = rmin; r < rmax; r++)
			{
				for(int c = cmin; c < cmax; c++)
				{
					int intersections = 0;
					float pxh = c;
					float pyh = r;
					
					for(int i = 0; i < point_count; i++)
					{
						int ip = i+1;
						if(ip > point_count -1)
						{
							ip = 0;
						}
						
						float lsx1 = px.at(i);
						float lsx2 = px.at(ip);
						float lsy1 = py.at(i);
						float lsy2 = py.at(ip);
						
						//is there an intersection
						bool intersect = segmentIntersect(LSMVector2(pxh,pyh),LSMVector2(ptargetx,ptargety),LSMVector2(lsx1,lsy1),LSMVector2(lsx2,lsy2));
						if(intersect)
						{
							intersections ++;
						}
					}
				
					bool pixel_is_in = (intersections % 2 != 0);
					
					if(pixel_is_in)
					{
						avg = std::max(avg,DEM->data[r][c]);
					}
					
				}
				
			}

			for(int j = 0; j < point_count; j++)
			{
				int intersections = 0;
				int c = px.at(j);
				int r = py.at(j);
				float pxh = c;
				float pyh = r;
				
				/*for(int i = 0; i < point_count; i++)
				{
					int ip = i+1;
					if(ip > point_count -1)
					{
						ip = 0;
					}
					
					float lsx1 = px.at(i);
					float lsx2 = px.at(ip);
					float lsy1 = py.at(i);
					float lsy2 = py.at(ip);
					
					//is there an intersection
					bool intersect = segmentIntersect(LSMVector2(pxh,pyh),LSMVector2(ptargetx,ptargety),LSMVector2(lsx1,lsy1),LSMVector2(lsx2,lsy2));
					if(intersect)
					{
						intersections ++;
					}
				}
			
				bool pixel_is_in = (intersections % 2 != 0);
				
				if(pixel_is_in)*/
                if(r >0 && c >0 && r < DEM->nrRows() && c < DEM->nrCols()){
					avg = std::max(avg,DEM->data[r][c]);
				}
			}
					

			values[k] = avg;
		
			
		}
		
		//circle
		if(type > 1.5 && type < 2.5 && px.size() > 1 && py.size() > 1 && val.size() > 0)
		{
			float avg = 0.0;

			LSMVector2 p1 = LSMVector2(px.at(0),py.at(0));
			LSMVector2 p2 = LSMVector2(px.at(1),py.at(1));
			
			float ptargetx = p1.x;
			float ptargety = p1.y;
			
			float radius = std::sqrt((p1.x - p2.x)*(p1.x-p2.x) +(p1.y - p2.y)*(p1.y-p2.y)) ;
			float radiussq = radius * radius;
			
			float rmin = p1.y - radius;
			float rmax = p1.y + radius;
			float cmin = p1.x - radius;
			float cmax = p1.x + radius;
			
			rmin = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmin));
			rmax = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmax));
			cmin = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmin));
			cmax = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmax));
					
			for(int r = rmin; r < rmax; r++)
			{
				for(int c = cmin; c < cmax; c++)
				{
					float px = c ;
					float py = r;
					
					float dist_orgsq = (px - ptargetx)*(px - ptargetx)  + (py - ptargety) *(py - ptargety) ;
					
					if(radiussq >= dist_orgsq)
					{
						avg = std::max(avg,DEM->data[r][c]);
					}
					
				}
			}
			
			values[k] = avg;
		}
		
		
		
	}	

}

inline void EMSCRIPTEN_KEEPALIVE do_raster_shape_props_tot(float*data_dem,int w, int h, float * point,
float * values, float * lengths, float * types, float in_dx, int shapes, float mult = 1.0)
{

	printf("rasterize shapes %i \n", shapes);

	//go over all shapes
	GeoMapf * DEM = new GeoMapf(data_dem,w,h,0.0,0.0, 1.0,1.0);
	GeoMapf * Mask = DEM;
	int index_values = 0;
	int index_point = 0;
	for(int k=0; k< shapes; k++)
	{

		int point_count = lengths[k];
		float type = types[k];

		//printf("shape %i number of points: %i type %f \n",k,point_count, type);

		std::vector<float> px;
		std::vector<float> py;
		std::vector<float> val;

		for(int j = 0;j < point_count; j++)
		{
			float pxj = point[index_point*2];
			float pyj = point[index_point*2 + 1];

			px.push_back(pxj);
			py.push_back(pyj);

			index_values ++;
			index_point ++;

		}

		FF::cout << ((type > 0.5 && type < 1.5&& px.size() > 2 && py.size() > 2) ? 1:0)<<"  " <<  px.size()<< "  " << py.size() << std::endl;
		//polyline
		if(type > -0.5 && type < 0.5)
		{
			//for each line
			float avg = 0.0;


			  //make a series of induvidual line segments
			for(int i = 0; i < point_count-1; i++)
			{
				LSMVector2 p1 = LSMVector2(px.at(i),py.at(i));
				LSMVector2 p2 = LSMVector2(px.at(i+1),py.at(i+1));

				float ulx = Mask->West();
				float uly = Mask->North();
				float brx=  ulx + ((float)(Mask->nrCols()) * Mask->cellSizeX());
				float bry=  uly + ((float)(Mask->nrRows()) * Mask->cellSizeY());

				float xmin = ulx;
				float xmax = brx;
				float ymin = uly;
				float ymax = bry;
				if(xmax < xmin)
				{
					float temp = xmax;
					xmax = xmin; xmin = temp;
				}
				if(ymax < ymin)
				{
					float temp = ymax;
					ymax = ymin; ymin = temp;
				}

				//printf("point %f %f %f %f ",p1.x,p1.y,p2.x,p2.y);
				//printf("map %f %f %f %f ",ulx,uly,brx,bry);
				//see if the points are outside of the bounds of the map
				if((p1.x < xmin && p2.x < xmin) || (p1.x > xmax && p2.x > xmax))
				{
					continue;
				}
				if((p1.y < ymin && p2.y < ymin) || (p1.y > ymax && p2.y > ymax))
				{
					continue;
				}

				//if so, cut the line by the edge of the map
				if(p1.x < xmin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(xmin - p1.x)/std::max(1e-20f,std::fabs(dir.x));
					p1.x = xmin;
					p1.y = p1.y + units * dir.y;
				}
				if(p2.x > xmax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(xmax - p2.x)/std::max(1e-20f,std::fabs(dir.x));
					p2.x = xmax;
					p2.y = p2.y - units * dir.y;
				}

				if(p2.x < xmin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(xmin - p2.x)/std::max(1e-20f,std::fabs(dir.x));
					p2.x = xmin;
					p2.y = p2.y + units * dir.y;
				}
				if(p1.x > xmax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(xmax - p1.x)/std::max(1e-20f,std::fabs(dir.x));
					p1.x = xmax;
					p1.y = p1.y - units * dir.y;
				}



				if(p1.y < ymin)
				{
					//move p1 to miny;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(ymin - p1.y)/std::max(1e-20f,std::fabs(dir.y));
					p1.y = ymin;
					p1.x = p1.x + units * dir.x;
				}
				if(p2.y > ymax)
				{
					//move p1 to miny;
					LSMVector2 dir = (p2-p1).Normalize();
					float units = std::fabs(ymax - p2.y)/std::max(1e-20f,std::fabs(dir.y));
					p2.y = ymax;
					p2.x = p2.x - units * dir.x;
				}

				if(p2.y < ymin)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(ymin - p2.y)/std::max(1e-20f,std::fabs(dir.y));
					p2.y = ymin;
					p2.x = p2.x + units * dir.x;
				}
				if(p1.y > ymax)
				{
					//move p1 to minx;
					LSMVector2 dir = (p1-p2).Normalize();
					float units = std::fabs(ymax - p1.y)/std::max(1e-20f,std::fabs(dir.y));
					p1.y = ymax;
					p1.x = p1.x - units * dir.x;
				}
				//use bresenhams line algorithm, as it produces single-width lines that work better for flux counting

				{
					int r0 = (p1.y - DEM->north())/DEM->cellSizeY();
					int c0 = (p1.x - DEM->west())/DEM->cellSizeX();
					int r1 = (p2.y - DEM->north())/DEM->cellSizeY();
					int c1 = (p2.x - DEM->west())/DEM->cellSizeX();


					//printf("line segment: %i %i %i %i  ", r0,c0,r1,c1);


					float celldist = std::sqrt(((float)(r1)-(float)(r0)) *((float)(r1)-(float)(r0)) + ((float)(c1)-(float)(c0))*((float)(c1)-(float)(c0)));
					r0 = std::max(0, std::min(DEM->nrRows()-1,r0));
					r1 = std::max(0, std::min(DEM->nrRows()-1,r1));
					c0 = std::max(0, std::min(DEM->nrCols()-1,c0));
					c1 = std::max(0, std::min(DEM->nrCols()-1,c1));

					double count = 0.0;

					Bresenham_Drawline(c0,r0,c1,r1,[DEM, celldist,&avg,count,r0,c0,c1,r1](int c, int r, int cl0, int rl0){

						r = std::max(0, std::min(DEM->nrRows()-1,r));
						c = std::max(0, std::min(DEM->nrCols()-1,c));

						float dist0 = std::sqrt(((float)(r)-(float)(r0)) *((float)(r)-(float)(r0)) + ((float)(c)-(float)(c0))*((float)(c)-(float)(c0)));

						avg +=DEM->data[r][c];
                        return true;
					});


				}
			}

			values[k] = avg;

		}
		//polygon
		if(type > 0.5 && type < 1.5&& px.size() > 2 && py.size() > 2)
		{
			float rmin = 0;
			float rmax = 0;
			float cmin = 0;
			float cmax = 0;

			float avg = 0.0;

			bool is_first = true;
			for(int i = 0; i < point_count; i++)
			{
				//FF::cout << "p " << px.at(i) << " " << py.at(i) << std::endl;


				if(is_first)
				{
					is_first=false;
					rmin = py.at(i);
					rmax = py.at(i);
					cmin = px.at(i);
					cmax = px.at(i);

				}else{
					rmin = std::min(rmin,py.at(i));
					rmax = std::max(rmax,py.at(i));
					cmin = std::min(cmin,px.at(i));
					cmax = std::max(cmax,px.at(i));
				}

			}

			rmin = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmin));
			rmax = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmax));
			cmin = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmin));
			cmax = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmax));

			float ptargetx = rmax + 1.0;
			float ptargety = cmax + 1.0;

			for(int r = rmin; r < rmax; r++)
			{
				for(int c = cmin; c < cmax; c++)
				{
					int intersections = 0;
					float pxh = c;
					float pyh = r;

					for(int i = 0; i < point_count; i++)
					{
						int ip = i+1;
						if(ip > point_count -1)
						{
							ip = 0;
						}

						float lsx1 = px.at(i);
						float lsx2 = px.at(ip);
						float lsy1 = py.at(i);
						float lsy2 = py.at(ip);

						//is there an intersection
						bool intersect = segmentIntersect(LSMVector2(pxh,pyh),LSMVector2(ptargetx,ptargety),LSMVector2(lsx1,lsy1),LSMVector2(lsx2,lsy2));
						if(intersect)
						{
							intersections ++;
						}
					}

					bool pixel_is_in = (intersections % 2 != 0);

					if(pixel_is_in)
					{
						avg += DEM->data[r][c];
					}

				}

			}

			for(int j = 0; j < point_count; j++)
			{
				int intersections = 0;
				int c = px.at(j);
				int r = py.at(j);
				float pxh = c;
				float pyh = r;

				/*for(int i = 0; i < point_count; i++)
				{
					int ip = i+1;
					if(ip > point_count -1)
					{
						ip = 0;
					}

					float lsx1 = px.at(i);
					float lsx2 = px.at(ip);
					float lsy1 = py.at(i);
					float lsy2 = py.at(ip);

					//is there an intersection
					bool intersect = segmentIntersect(LSMVector2(pxh,pyh),LSMVector2(ptargetx,ptargety),LSMVector2(lsx1,lsy1),LSMVector2(lsx2,lsy2));
					if(intersect)
					{
						intersections ++;
					}
				}

				bool pixel_is_in = (intersections % 2 != 0);

				if(pixel_is_in)*/
                if(r >0 && c >0 && r < DEM->nrRows() && c < DEM->nrCols()){
					avg +=DEM->data[r][c];
				}
			}


			values[k] = avg;


		}

		//circle
		if(type > 1.5 && type < 2.5 && px.size() > 1 && py.size() > 1 && val.size() > 0)
		{
			float avg = 0.0;

			LSMVector2 p1 = LSMVector2(px.at(0),py.at(0));
			LSMVector2 p2 = LSMVector2(px.at(1),py.at(1));

			float ptargetx = p1.x;
			float ptargety = p1.y;

			float radius = std::sqrt((p1.x - p2.x)*(p1.x-p2.x) +(p1.y - p2.y)*(p1.y-p2.y)) ;
			float radiussq = radius * radius;

			float rmin = p1.y - radius;
			float rmax = p1.y + radius;
			float cmin = p1.x - radius;
			float cmax = p1.x + radius;

			rmin = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmin));
			rmax = std::max(0.0f, std::min((float)(DEM->nrRows()-1.0f),rmax));
			cmin = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmin));
			cmax = std::max(0.0f, std::min((float)(DEM->nrCols()-1.0f),cmax));

			for(int r = rmin; r < rmax; r++)
			{
				for(int c = cmin; c < cmax; c++)
				{
					float px = c ;
					float py = r;

					float dist_orgsq = (px - ptargetx)*(px - ptargetx)  + (py - ptargety) *(py - ptargety) ;

					if(radiussq >= dist_orgsq)
					{
						avg +=DEM->data[r][c];
					}

				}
			}

			values[k] = avg;
		}



	}

}


}
#endif
