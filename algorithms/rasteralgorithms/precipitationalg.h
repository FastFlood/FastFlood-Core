#ifndef PRECIPITATIONALG_H
#define PRECIPITATIONALG_H

#include <tuple>
#include <vector>

inline std::tuple<float,float,float> GetRainShapeDur(std::vector<float> time_hour, std::vector<float> rain_mm_h, float criteria, float duration)
{

    //first get the time window for the actually relevant data
    float totalrain = 0.0;
    for(int i = 0; i < time_hour.size(); i++)
    {
        float dur = time_hour[std::min(i+1,(int)(time_hour.size()-1))] - time_hour[i];
        totalrain += dur * rain_mm_h[i];
    }
    float total_oneside_skip = totalrain * (0.5 * (1.0-criteria)) ;
    float total_musthave = totalrain * criteria ;

    int i_start = 0;
    bool i_start_set = false;
    int i_end = 1;

    int i_start2 = 0;
    float totalrain_temp_max = 0.0;
    int i_end2 = 1;
    for(int i = 0; i < time_hour.size(); i++)
    {
        i_start2=i;
        i_end2 = std::max(i_start2 + 1,i_end2);
        while(time_hour[i_end2] - time_hour[i_start2] < duration && i_end2 < time_hour.size() -1)
        {
            i_end2 ++;
        }
        if(i_end2 == time_hour.size() - 1)
        {
            break;
        }

        float totalrain_temp = 0;
        for(int j = i_start2; j < i_end2; j++)
        {
            float dur = time_hour[std::min(j+1,(int)(time_hour.size()-1))] - time_hour[j];
            totalrain_temp += dur * rain_mm_h[j];
        }
        if(totalrain_temp > totalrain_temp_max)
        {
            totalrain_temp_max = totalrain_temp;
            i_start = i_start2;
            i_end = i_end2;
        }

    }

    std::cout << " time range for duration max: "  << time_hour[i_start] << "  "  << time_hour[i_end] << std::endl;

    //now get the standard deviation and the mean within this

    float std_dev = 0.0;
    float std_dev_t = 0.0;
    float std_dev_b = 0.0;
    float mean = 0.0;
    float w = 0;
    float n = 0.0;

    for(int i = i_start; i < i_end +1; i++)
    {
        float dur = time_hour[std::min(i+1,(int)(time_hour.size()-1))] - time_hour[i];
        mean += dur * rain_mm_h[i];
        w += dur;
        n = n + 1.0;
    }
    mean = mean / std::max(1e-12f,w);

    for(int i = i_start; i < i_end +1; i++)
    {
        float dur = time_hour[std::min(i+1,(int)(time_hour.size()-1))] - time_hour[i];
        std_dev_t += dur*(rain_mm_h[i] - mean)*(rain_mm_h[i] - mean);
    }
    std_dev = std::sqrt(std_dev_t/std::max(1e-12f,n*w/(n+1.0f)));
    //estimate shape
    float lin =(std_dev/std::max(1e-12f,mean)/(0.5779));
    float dur = time_hour[i_end] - time_hour[i_start];

    return std::make_tuple(mean,dur,lin);

}


inline std::tuple<float,float,float> GetRainShape(std::vector<float> time_hour, std::vector<float> rain_mm_h, float criteria)
{

    //first get the time window for the actually relevant data
    float totalrain = 0.0;
    for(int i = 0; i < time_hour.size(); i++)
    {
        float dur = time_hour[std::min(i+1,(int)(time_hour.size()-1))] - time_hour[i];
        totalrain += dur * rain_mm_h[i];
    }
    float total_oneside_skip = totalrain * (0.5 * (1.0-criteria)) ;
    float total_musthave = totalrain * criteria ;

    int i_start = 0;
    bool i_start_set = false;

    int i_end = std::max(0,(int)(time_hour.size()-1));

    float totalrain2 = 0.0;
    for(int i = 0; i < time_hour.size(); i++)
    {
        float dur = time_hour[std::min(i+1,(int)(time_hour.size()-1))] - time_hour[i];
        totalrain2 += dur * rain_mm_h[i];
        if(totalrain2 > total_oneside_skip && !i_start_set)
        {
            i_start_set = true;
            i_start = std::max(0,i-1);
        }
        if((totalrain2 - total_oneside_skip) > total_musthave)
        {
            i_end = std::min((int)(time_hour.size()-1),std::max(i_start+1,i));
            break;
        }
    }

    //now get the standard deviation and the mean within this

    float std_dev = 0.0;
    float std_dev_t = 0.0;
    float std_dev_b = 0.0;
    float mean = 0.0;
    float w = 0;
    float n = 0.0;

    for(int i = i_start; i < i_end +1; i++)
    {
        float dur = time_hour[std::min(i+1,(int)(time_hour.size()-1))] - time_hour[i];
        mean += dur * rain_mm_h[i];
        w += dur;
        n = n + 1.0;
    }
    mean = mean / std::max(1e-12f,w);

    for(int i = i_start; i < i_end +1; i++)
    {
        float dur = time_hour[std::min(i+1,(int)(time_hour.size()-1))] - time_hour[i];
        std_dev_t += dur*(rain_mm_h[i] - mean)*(rain_mm_h[i] - mean);
    }
    std_dev = std::sqrt(std_dev_t/std::max(1e-12f,n*w/(n+1.0f)));
    //estimate shape
    float lin =(std_dev/std::max(1e-12f,mean)/(0.5779));
    float dur = time_hour[i_end] - time_hour[i_start];

    return std::make_tuple(mean,dur,lin);

}



#endif // PRECIPITATIONALG_H
