#ifndef FLOODPROCESSGRIDFEED_H
#define FLOODPROCESSGRIDFEED_H


#include "inputprepare/autorefine.h"
#include "inputprepare/rainfallprocess.h"
#include "inputprepare/forecastprocess.h"
#include "inputprepare/rainfallprocess.h"


#include "map/map.h"
#include "cl/clargparser.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../algorithms/rasteralgorithms/gridboundary.h"
#include "../geospatial/shape/shapefile.h"
#include "../util/datetime.h"
#include "projtools.h"
#include "../math/quantile.h"
#include "rasteralgorithms/datafill.h"
#include "rasteralgorithms/rasterblend.h"




//based on autohazard and autoforecast
//we want to model a larger area grid to captuer channel/ocean/dam
//but keep all other things the same
inline int GenerateProcessFeedingInput(ArgParser &g_parser,FFInputs &g_input, std::string process,FFInputs & g_inputmain, std::vector<GeoMapf*> &data_lr_globals)
{

    //get current domain based on g_inputmain.DEM

    float ulx_org = g_inputmain.DEM->west();
    float uly_org = g_inputmain.DEM->north();
    float brx_org = g_inputmain.DEM->west() + ((float)(g_inputmain.DEM->nrCols()))*g_inputmain.DEM->cellSizeX();
    float bry_org = g_inputmain.DEM->north() + ((float)(g_inputmain.DEM->nrRows()))*g_inputmain.DEM->cellSizeY();


    g_parser.Parse("-rainregion",{std::to_string(ulx_org),std::to_string(uly_org),std::to_string(brx_org),std::to_string(bry_org),"0"},true);

    GeoProjection p = GeoProjection::FromString(g_inputmain.DEM->projectionstring());
    GeoProjection pto = GeoProjection::GetFromEPSG(3857);//to pseudo mercator

    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(p,pto);

    if(tr)
    {
        BoundingBox bbn = tr->Transform(BoundingBox(ulx_org, brx_org, uly_org, bry_org));

        ulx_org = bbn.GetMinX();
        uly_org = bbn.GetMaxY();
        brx_org = bbn.GetMaxX();
        bry_org = bbn.GetMinY();

    }else{
        FF_ERROR("Projection issue for process grid feed");
        return -1;
    }
    float requiredsize = 100.0;
    float size_original = std::min(std::fabs(brx_org-ulx_org),std::fabs(bry_org-uly_org));


    if(process == "fluvialflood")
    {
        float max_riverdistance = MapMaximumRed(data_lr_globals[2]);
        FF_INFO("Maximum larger river distance is: " + to_string<float>(max_riverdistance));
        requiredsize = std::max(2.0,(10.0 + max_riverdistance) * 2.0);
    }else if(process == "dambreak")
    {
        requiredsize = 500.0;

    }else if(process == "coastal")
    {
        float max_coastdistance = MapMaximumRed(data_lr_globals[1]);
        FF_INFO("Maximum coast distance is: " + to_string<float>(max_coastdistance));
        requiredsize = std::max(2.0,(5.0 + max_coastdistance) * 1.5);
    }

    requiredsize = requiredsize * 1000.0;//convert to m
    //get currently active process
    FF_INFO("Required size: "+ to_string<float>(requiredsize) + " km");

    if(requiredsize > 1.2 * size_original)
    {

        float cx = 0.5 * (brx_org + ulx_org);
        float cy = 0.5 * (bry_org + uly_org);

        float ratio = requiredsize/std::max(size_original,0.01f);
        brx_org = cx + ratio * (brx_org-cx);
        ulx_org = cx + ratio * (ulx_org-cx);
        bry_org = cy + ratio * (bry_org-cy);
        uly_org = cy + ratio * (uly_org-cy);
    }
    if(g_parser.IsArgSet("autohazard"))
    {
        g_parser.Parse("-autohazard",{
                        std::to_string(ulx_org),//g_parser.GetValue("autohazard",0),
                        std::to_string(uly_org),//g_parser.GetValue("autohazard",1),
                        std::to_string(brx_org),//g_parser.GetValue("autohazard",2),
                        std::to_string(bry_org),//g_parser.GetValue("autohazard",3),
                        process,
                           g_parser.GetValue("autohazard",5),
                           g_parser.GetValue("autohazard",6)

                       },true);
    }

    if(g_parser.IsArgSet("autoforecast"))
    {
        g_parser.Parse("-autoforecast",{
                        std::to_string(ulx_org),//g_parser.GetValue("autoforecast",0),
                        std::to_string(uly_org),//g_parser.GetValue("autoforecast",1),
                        std::to_string(brx_org),//g_parser.GetValue("autoforecast",2),
                        std::to_string(bry_org),//g_parser.GetValue("autoforecast",3),
                        process,
                           g_parser.GetValue("autoforecast",5),
                           g_parser.GetValue("autoforecast",6),
                           g_parser.GetValue("autoforecast",7),
                           g_parser.GetValue("autoforecast",8)
                       },true);
    }

    //we want to prevent rain according to the original domain
    g_parser.Parse("-rain",{"0"});

    g_parser.RemoveArg("noautobcond");

    return LoadInputPrepareOutput(g_parser,g_input);

}
#endif // FLOODPROCESSGRIDFEED_H
