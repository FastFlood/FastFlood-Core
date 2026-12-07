
#ifdef FASTFLOOD_WASM

#if FF_HAS_OPENCV

#include "opencv2/opencv.hpp"

void EMSCRIPTEN_KEEPALIVE  BilateralFilter(float * res, float * in_map, int w, int h, float in_dx, int size,  float sigma_space, float sigma_val)
{

	GeoMapf * Map = new GeoMapf(in_map,w,h,0.0,0.0, in_dx,- in_dx);
    cv::Mat original_ = cv::Mat(Map->nrRows(),Map->nrCols(), CV_32F,0.0);

    for(int r = 0; r < Map->nrRows(); r++)
    {
        for(int c = 0; c < Map->nrCols(); c++)
        {
            if(!pcr::isMV(Map->data[r][c]))
            {
                original_.at<float>(r,c) = Map->data[r][c];
            }else
            {
                original_.at<float>(r,c) = 0.0;
            }
        }
    }


    cv::Mat result_;
    bilateralFilter(original_,result_,size,sigma_val,sigma_space);



    for(int r = 0; r < Map->nrRows(); r++)
    {
        for(int c = 0; c < Map->nrCols(); c++)
        {
            float val = result_.at<float>(r,c);
			
			int index = r* Map->Cols() + c;
			if(!pcr::isMV(val))
			{
				
				res[index] = val;
			}else{
				//take the missing value from the input data (pcr::setMV doesnt seem to work in emscripten)
				res[index] = in_map[index];
			}
		
        }
    }


}
#endif
#endif
