#ifndef HILLSHADE_H
#define HILLSHADE_H

class GeoMapfFV
{
	float * m_datav;
	int m_width;
	int m_height;
	double m_dx;
	double m_north;
	double m_west;
	std::string m_CRS;
	
	public:
	
	inline GeoMapfFV(float * data, int w, int h, double dx, double north, double west, std::string CRS)
	{
		m_datav = data;
		m_width = w;
		m_height = h;
		m_dx = dx;
		m_north = north;
		m_west = west;
		m_CRS =CRS;
		
		
	}
	
	float* operator[](int index)
	{
		return &(m_datav[index * m_width]);
	}
	
	inline int nrCols()
	{
		return m_width;
	}
	inline int nrRows()
	{
		return m_height;
	}
	
	int nr_rows()
	{
		return m_height;
	}
	
	int nr_cols()
	{
		return m_width;
	}
	
};






extern "C"
{

inline bool isfnormal(float val)
{

	return (!(val < -1e30f) && !std::isnan(val) && std::isfinite(val));
}

#define RC_INDEX(r,c) ((r)*(w) + (c))
inline void EMSCRIPTEN_KEEPALIVE do_algo_hillshade(float*ret,float*data, int w, int h, float dx, float scale)
{
	GeoMapfFV RES(ret,w,h,dx,0.0,0.0,"");
	GeoMapfFV DEM(data,w,h,dx,0.0,0.0,"");
	
	
    float _dx =dx;
    float _dy =dx;

    float maxDem = -1e31;
    float minDem = 1e31;

    int n_cells = 0;

    for(int r = 0; r < h; r++)
	{
		for(int c = 0; c < w; c++)
		{
			if(!(DEM[r][c]<-1e30f) && !std::isnan(DEM[r][c]) && std::isfinite(DEM[r][c]))
			{
			
				n_cells++;

				float mat0 = DEM[r][c];
				float mat1 = mat0;
				float mat2 = mat0;
				float mat3 = mat0;
				float mat4 = mat0;
				float mat5 = mat0;
				float mat6 = mat0;
				float mat7 = mat0;
				float mat8 = mat0;
				float mat9 = mat0;
				float dx, dy;//, aspect;
				float factor = 1.0;

				minDem = std::min(DEM[r][c], minDem);
				maxDem = std::max(DEM[r][c], maxDem);

				if (r > 0 && r < DEM.nrRows()-1 && c > 0 && c < DEM.nrCols()-1)
				{
                    if(isfnormal(DEM[r-1][c-1]))
					{
						mat0 = DEM[r-1][c-1];
					}
                    if(isfnormal(DEM[r-1][c  ]))
					{
						mat1 = DEM[r-1][c  ];
					}
                    if(isfnormal(DEM[r-1][c+1]))
					{
						mat2 = DEM[r-1][c+1];
					}
                    if(isfnormal(DEM[r  ][c-1]))
					{
						mat3 = DEM[r  ][c-1];
					}
                    if(isfnormal(DEM[r  ][c+1]))
					{
						mat5 = DEM[r  ][c+1];
					}
                    if(isfnormal(DEM[r+1][c-1]))
					{
						mat6 = DEM[r+1][c-1];
					}
                    if(isfnormal(DEM[r+1][c  ]))
					{
						mat7 = DEM[r+1][c  ];
					}
                    if(isfnormal(DEM[r+1][c+1]))
					{
						mat8 = DEM[r+1][c+1];
					}
				}

				dx = (mat2 + 2*mat5 + mat8 - mat0 -2*mat3 - mat6)/(8*_dx);
				dy = (mat0 + 2*mat1 + mat2 - mat6 -2*mat7 - mat8)/(8*_dx);

				//http://edndoc.esri.com/arcobjects/9.2/net/shared/geoprocessing/spatial_analyst_tools/how_hillshade_works.htm
				//Burrough, P. A. and McDonell, R.A., 1998. Principles of Geographical Information Systems (Oxford University Press, New York), p. 190.
				float z_factor = 2.0;
				float Slope_rad = atan( z_factor * sqrt ( dx*dx+dy*dy) );
				float Aspect_rad = 0;
				if( dx != 0)
				{
					Aspect_rad = atan2(dy, -dx);
					if (Aspect_rad < 0)
						Aspect_rad = 2.0f*MAPMATH_PI + Aspect_rad;
				}
				else
				{
					if(dy > 0)
					{
						Aspect_rad = MAPMATH_PI/2.0f;
					}
					else
					{
						Aspect_rad = 2.0f*MAPMATH_PI - MAPMATH_PI/2.0f;
					}
				}
				float Zenith_rad = 70.0f * MAPMATH_PI / 180.0f;
				float Azimuth_rad = 130.0f * MAPMATH_PI / 180.0f;
				RES[r][c] = 255.0f * ( ( cos(Zenith_rad) * cos(Slope_rad) ) + ( sin(Zenith_rad) * sin(Slope_rad) * cos(Azimuth_rad - Aspect_rad) ) );
			}

		}
	}
	float MaxV = 0.0;
	float MinV = 0.0;
	bool valfound = false;
	for(int r = 0; r < DEM.nr_rows();r++)
	{
		for(int c = 0; c < DEM.nr_cols();c++)
		{
			if(!(DEM[r][c]<-1e30f) && !std::isnan(RES[r][c]) && std::isfinite(RES[r][c]))
			{
				if(!valfound)
				{
					MinV = RES[r][c];
					MaxV = RES[r][c];
					valfound = true;
				}else{
					MinV = std::min(MinV,RES[r][c]);
					MaxV = std::max(MaxV,RES[r][c]);
				}
				
			}
		}
	}
	
	FF_PRINTF("Hillshade cal min: %f  \n", MinV);
	FF_PRINTF("Hillshade cal max: %f  \n", MaxV);

	for(int r = 0; r < h; r++)
	{
		for(int c = 0; c < w; c++)
		{
			RES[r][c] = (RES[r][c]-MinV)/(MaxV-MinV);
			RES[r][c] = 0.8f*RES[r][c]+0.2f*(DEM[r][c] - minDem)/(maxDem-minDem);
		}
	}

	for(int r = 0; r < DEM.nr_rows();r++)
	{
		for(int c = 0; c < DEM.nr_cols();c++)
		{
			if((DEM[r][c]<-1e30f))
			{
				pcr::setMV(RES[r][c]);
			}
			
		}
	}

}

}

#endif
