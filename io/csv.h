#ifndef CSV_H
#define CSV_H

#include <iostream>
#include <fstream>
#include <vector>
#include <string>

#include "math.h"
#include "../geospatial/map/map.h"
inline static double getHydrographB(double ratio)
{
    //integral is b^(-1 - b) E^(1. b) Gamma[1 + b]
    //this should equal eulers constant multiplied by the ratio
    //solve for b

    //starting guess is b->1
    double b_initial = 1.0;
    double b_initial2 = 0.5;
    double b_initial3 = 2.0;
    double y_initial = (1.0/2.7172) *std::pow(b_initial,(-1-b_initial)) * std::exp(b_initial) * std::tgamma(1.0 + b_initial);
    double y_initial2 = (1.0/2.7172) *std::pow(b_initial2,(-1-b_initial2)) * std::exp(b_initial2) * std::tgamma(1.0 + b_initial2);
    double y_initial3 = (1.0/2.7172) *std::pow(b_initial3,(-1-b_initial3)) * std::exp(b_initial3) * std::tgamma(1.0 + b_initial3);

    double factor = ratio < y_initial3? 2.0 : 0.5;
    double lower = ratio < y_initial3? false:true;

    if(ratio <= y_initial3 || ratio >= y_initial)
    {
        for(int i = 0; i < 30; i++)
        {

            if(i == 29)
            {
                return NAN;
            }

            if(lower)
            {
                b_initial3 = b_initial;
                b_initial = b_initial * factor;
                double total = (1.0/2.7172) *std::pow(b_initial,(-1.0-b_initial)) * std::exp(b_initial) * std::tgamma(1.0 + b_initial);

                if(total > ratio)
                {
                    break;
                }
            }else{
                b_initial = b_initial3;
                b_initial3 = b_initial3 * factor;
                double total = (1.0/2.7172) *std::pow(b_initial3,(-1.0-b_initial3)) * std::exp(b_initial3) * std::tgamma(1.0 + b_initial3);

                if(total < ratio)
                {
                    break;
                }
            }
        }
    }

    y_initial = (1.0/2.7172) *std::pow(b_initial,(-1-b_initial)) * std::exp(b_initial) * std::tgamma(1.0 + b_initial);
    y_initial2 = (1.0/2.7172) *std::pow(b_initial2,(-1-b_initial2)) * std::exp(b_initial2) * std::tgamma(1.0 + b_initial2);
    y_initial3 = (1.0/2.7172) *std::pow(b_initial3,(-1-b_initial3)) * std::exp(b_initial3) * std::tgamma(1.0 + b_initial3);


    //okey, we got our min/max, now employ the halving strategy
    for(int i = 0; i < 30; i++)
    {
        if(i == 29)
        {
            return NAN;
        }

        double b_half = 0.5 * (b_initial + b_initial3);

        if(std::abs(b_half - b_initial) < 0.0000001)
        {
            return b_half;
        }

        double total_half = (1.0/2.7172) *std::pow(b_half,(-1.0-b_half)) * std::exp(b_half) * std::tgamma(1.0 + b_half);

        if(std::abs(total_half - ratio) < 0.0001)
        {
            return b_half;
        }

        if(total_half > ratio)
        {
            b_initial = b_half;
        }else{
            b_initial3 = b_half;
        }
    }


    return NAN;
}

//the shape of the hydrograph of a cell (GetDischargeCurveAtTime): what does not depend on the time, so a caller that
//evaluates many times of one cell (FFEstimateArrivalTime) finds the shape parameter b (a bisection with tgamma) once
struct FFDischargeCurve
{
    double h_qb = 0.0;
    double h_qpeak = 0.0;
    double h_tpeak = 0.0;
    double h_tevent = 0.0;
    double hydro_b = 0.0;
};

inline static FFDischargeCurve GetDischargeCurveShape(float MapQ, float MapSS, float MapL, float MapVAVG, float MapB, float MapQB, float duration_event)
{
    FFDischargeCurve hc;
    double h_L = MapL;
    double h_vavg = MapVAVG;
    double h_tevent = duration_event;
    double h_tpeak = (h_L/h_vavg)/3600.0;
    double h_ss = MapSS;
    double h_qpeak = MapQ;
    double h_qss = h_qpeak/h_ss;
    double h_qtotal = h_qss*h_tevent* 3600.0;
    double h_qssdur = std::max(0.0,h_tevent - h_tpeak) * 3600.0 * h_qss; //(the duration was in hours and the volume in seconds, which gave a near-flat hydrograph for longer events)
    double qtot_hydro_nonscale = 2.7172 * h_tpeak * 3600.0 * h_qpeak;
    double qtot_hydro_ratio =std::max(0.01* h_qtotal,(h_qtotal - h_qssdur))/qtot_hydro_nonscale;
    hc.h_qb = MapQB;
    hc.h_qpeak = h_qpeak;
    hc.h_tpeak = h_tpeak;
    hc.h_tevent = h_tevent;
    hc.hydro_b = getHydrographB(qtot_hydro_ratio);
    return hc;
}

//the discharge of the hydrograph at a time (s): the same values as GetDischargeCurveAtTime
inline static float GetDischargeCurveShapeAt(const FFDischargeCurve & hc, float timeslice)
{
    float data_q;
    double t =(timeslice/3600.0);
    double xh = (timeslice/3600.0)/hc.h_tpeak;
    if(t > hc.h_tpeak && t <= hc.h_tevent)
    {
        data_q = (hc.h_qb + hc.h_qpeak);
    }else if(t >= hc.h_tevent)
    {
        xh =  (t - std::max(0.0,hc.h_tevent-hc.h_tpeak) )/hc.h_tpeak;
        data_q= (hc.h_qb + hc.h_qpeak *std::pow(xh * std::exp(1.0-xh),hc.hydro_b));
    }else{
        data_q= (hc.h_qb + hc.h_qpeak * std::pow(xh * std::exp(1.0-xh),hc.hydro_b));
    }
    return data_q;
}

inline static float GetDischargeCurveAtTime(float MapQ, float MapSS, float MapL, float MapVAVG, float MapB, float MapQB, float duration_event, float timeslice)
{
    float data_q = MapQ;

    //estimate discharge curve here
    //create hydrograph from local data
    double h_b = MapB;
    double h_L = MapL;
    double h_vavg = MapVAVG;
    double h_tevent = duration_event;
    double h_tpeak = (h_L/h_vavg)/3600.0;
    double h_ss = MapSS;
    double h_qpeak = MapQ;
    double h_qss = h_qpeak/h_ss;
    double h_qtotal = h_qss*h_tevent* 3600.0;
    double h_qssdur = std::max(0.0,h_tevent - h_tpeak) * 3600.0 * h_qss; //(the duration was in hours and the volume in seconds, which gave a near-flat hydrograph for longer events)

    //get baseflow
    double h_qb = MapQB;

    double h_wb_u = 1.0;
    double h_wb_s = 1.0;

    double h_rain_tot = 1.0;
    double h_runoff_tot = 1.0;

    double qtot_hydro_nonscale = 2.7172 * h_tpeak * 3600.0 * h_qpeak;
    //do we have a steady-state duration?
    //substract from real discharge, sinc we are going to add it ourselfs manually

    //get ratio
    double qtot_hydro_ratio =std::max(0.01* h_qtotal,(h_qtotal - h_qssdur))/qtot_hydro_nonscale;

    //Rayleigh distribution has good shape, but can not be adapted in wide-ness
    //positive-only, single-peak?
    //we need a clear relationship between peak moment and the distribution parameters
    //peak is never allowed to be at 0

    //Integrate[(x *Exp[1.0 - x])^b, {x, 0, Infinity}]
    //ConditionalExpression[1. b^(-1 - b) E^(1. b) Gamma[1 + b], Re[b] > 0]
    //peak of 1 at x = 1

    //now get the b coefficient that results in the same total discharge
    //not sure how the constraints of peak, timing and total result in the right shape, as the catchment shape parameter is not used here

    double hydro_b = getHydrographB(qtot_hydro_ratio);
    double tot_test = (1.0/2.7172) *std::pow(hydro_b,(-1.0-hydro_b)) * std::exp(hydro_b) * std::tgamma(1.0 + hydro_b);

    double h_tgraph = std::max(h_tevent * 2.0,h_tpeak * 2.25);
    double h_dt = h_tgraph/200.0; //dt in hours for the graph

    double t =(timeslice/3600.0);
    double xh = (timeslice/3600.0)/h_tpeak;

    if(t > h_tpeak && t <= h_tevent)
    {
        data_q = (h_qb + h_qpeak);
    }else if(t >= h_tevent)
    {
        xh =  (t - std::max(0.0,h_tevent-h_tpeak) )/h_tpeak;
        data_q= (h_qb + h_qpeak *std::pow(xh * std::exp(1.0-xh),hydro_b));
    }else{
        data_q= (h_qb + h_qpeak * std::pow(xh * std::exp(1.0-xh),hydro_b));
    }

    return data_q;

}

inline static std::vector<std::vector<float>> GetDischargeCurve(std::shared_ptr<GeoMapf>MapQ, std::shared_ptr<GeoMapf>MapSS, std::shared_ptr<GeoMapf>MapL, std::shared_ptr<GeoMapf>MapVAVG, std::shared_ptr<GeoMapf>MapB, std::shared_ptr<GeoMapf> MapQB, float duration_event, int r, int c)
{
    std::vector<float> data_time = {};
    std::vector<float> data_q = {};

    //estimate discharge curve here
    //create hydrograph from local data
    double h_b = MapB->data[r][c];
    double h_L = MapL->data[r][c];
    double h_vavg = MapVAVG->data[r][c];
    double h_tevent = duration_event;
    double h_tpeak = (h_L/h_vavg)/3600.0;
    double h_ss = MapSS->data[r][c];
    double h_qpeak = MapQ->data[r][c];
    double h_qss = h_qpeak/h_ss;
    double h_qtotal = h_qss*h_tevent* 3600.0;
    double h_qssdur = std::max(0.0,h_tevent - h_tpeak) * 3600.0 * h_qss; //(the duration was in hours and the volume in seconds, which gave a near-flat hydrograph for longer events)

    //get baseflow
    double h_qb = 0.0;
    if(MapQB != nullptr)
    {
        h_qb = MapQB->data[r][c];
    }

    double h_wb_u = 1.0;
    double h_wb_s = 1.0;

    double h_rain_tot = 1.0;
    double h_runoff_tot = 1.0;

    double qtot_hydro_nonscale = 2.7172 * h_tpeak * 3600.0 * h_qpeak;
    //do we have a steady-state duration?
    //substract from real discharge, sinc we are going to add it ourselfs manually

    //get ratio
    double qtot_hydro_ratio =std::max(0.01* h_qtotal,(h_qtotal - h_qssdur))/qtot_hydro_nonscale;

    //Rayleigh distribution has good shape, but can not be adapted in wide-ness
    //positive-only, single-peak?
    //we need a clear relationship between peak moment and the distribution parameters
    //peak is never allowed to be at 0

    //Integrate[(x *Exp[1.0 - x])^b, {x, 0, Infinity}]
    //ConditionalExpression[1. b^(-1 - b) E^(1. b) Gamma[1 + b], Re[b] > 0]
    //peak of 1 at x = 1

    //now get the b coefficient that results in the same total discharge
    //not sure how the constraints of peak, timing and total result in the right shape, as the catchment shape parameter is not used here

    double hydro_b = getHydrographB(qtot_hydro_ratio);
    double tot_test = (1.0/2.7172) *std::pow(hydro_b,(-1.0-hydro_b)) * std::exp(hydro_b) * std::tgamma(1.0 + hydro_b);

    double h_tgraph = std::max(h_tevent * 2.0,h_tpeak * 2.25);
    double h_dt = h_tgraph/200.0; //dt in hours for the graph

    for(int i = 0; i < 200; i++)
    {
        double xh = (h_dt * ((float)(i)))/h_tpeak;

        if(h_dt * ((float)(i)) > h_tpeak && h_dt * ((float)(i)) <= h_tevent)
        {
            data_time.push_back(h_dt * ((float)(i)) );
            data_q.push_back(h_qb + h_qpeak);
        }else if(h_dt * i >= h_tevent)
        {
            xh =  (h_dt * i - std::max(0.0,h_tevent-h_tpeak) )/h_tpeak;
            data_time.push_back(h_dt * ((float)(i)) );
            data_q.push_back(h_qb + h_qpeak *std::pow(xh * std::exp(1.0-xh),hydro_b));
        }else{
            data_time.push_back(h_dt * ((float)(i)) );
            data_q.push_back(h_qb + h_qpeak * std::pow(xh * std::exp(1.0-xh),hydro_b));
        }

    }


    return {data_time, data_q};

}

inline static void ExportCSV(std::vector<std::vector<float>> & TimeSeries,std::string filename, std::vector<std::string> columns, std::vector<std::string> prefixes = {})
{

    std::ofstream file(filename);

    // Check if the file is open
    if (!file.is_open()) {
        std::cerr << "Error: Could not open the file " << filename << std::endl;
        return;
    }

    // Write the column headers
    for (size_t i = 0; i < columns.size(); ++i) {
        file << columns[i];
        if (i < columns.size() - 1) {
            file << ",";  // Add a comma after each column except the last one
        }
    }
    file << "\n";

    // Determine the number of rows based on the size of the first column
    size_t numRows = TimeSeries[0].size();

    // Write the data row by row
    for (size_t row = 0; row < numRows; ++row) {
        if(prefixes.size() > row)
        {
            file << prefixes[row];
        }
        for (size_t col = 0; col < TimeSeries.size(); ++col) {
            file << TimeSeries[col][row];  // Access each element in the column vector
            if (col < TimeSeries.size() - 1) {
                file << ",";  // Add a comma after each element except the last one
            }
        }
        file << "\n";
    }

    // Close the file
    file.close();
    FF::cout << "Data successfully exported to " << filename << std::endl;

    return;
}



#endif // CSV_H
