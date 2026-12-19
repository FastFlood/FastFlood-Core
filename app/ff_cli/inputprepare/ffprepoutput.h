#include <fstream>
#ifndef FFPREPOUTPUT_H
#define FFPREPOUTPUT_H

//export of the prepared model input (channel dimensions, observations, and other maps) after the simulation setup
inline int OutputInput(ArgParser &g_parser,FFInputs &g_input)
{
    bool do_proj = false;
    GeoProjection p = GeoProjection::GetGeneric();
    if(g_parser.IsArgSet("pseudomercator"))
    {
        do_proj =true;
        p = GeoProjection::GetFromEPSG(3857);
    }
    std::string format = g_parser.IsArgSet("cog")? "COG":"GTIFF";

    if(g_parser.IsArgSet("floodobsout"))
    {
        writeRasterProjected(*g_input.ff_cal_FE,g_input.ff_input_out_dir + g_parser.GetValue("floodobsout",0),format,-1,true,do_proj,p);
    }

    if(g_parser.IsArgSet("chwout") && g_parser.IsArgSet("channel"))
    {
        writeRasterProjected(*g_input.ff_ret_CHW,g_input.ff_input_out_dir + g_parser.GetValue("chwout",0),format,-1,true,do_proj,p);
    }else if(g_parser.IsArgSet("chwout"))
    {
        FF::coutI << "Can not export channel width, as channel was not activated" <<std::endl;
    }
    if(g_parser.IsArgSet("chhout") && g_parser.IsArgSet("channel"))
    {
        writeRasterProjected(*g_input.ff_ret_CHH,g_input.ff_input_out_dir + g_parser.GetValue("chhout",0),format,-1,true,do_proj,p);
    }else if(g_parser.IsArgSet("chhout"))
    {
        FF::coutI << "Can not export channel depth, as channel was not activated" <<std::endl;
    }
    if(g_parser.IsArgSet("ksatout"))
    {
        if(g_input.INFILTRATION != nullptr)
        {
            writeRasterProjected(*g_input.INFILTRATION, g_parser.GetValue("ksatout",0),format,-1,true,do_proj,p);
        }
    }
    if(g_parser.IsArgSet("fplout"))
    {
        if(g_input.FPL != nullptr)
        {
            writeRasterProjected(*g_input.FPL, g_parser.GetValue("fplout",0),format,-1,true,do_proj,p);
        }else
        {
            FF::coutI << "No flood protection levels to write (use -d_protectionlevels or -protectionlevels)" << std::endl;
        }
    }
    if(g_parser.IsArgSet("soilclayout"))
    {
        if(g_input.SOILCLAY != nullptr)
        {
            writeRasterProjected(*g_input.SOILCLAY, g_parser.GetValue("soilclayout",0),format,-1,true,do_proj,p);
        }
    }
    if(g_parser.IsArgSet("soilsiltout"))
    {
        if(g_input.SOILSILT != nullptr)
        {
            writeRasterProjected(*g_input.SOILSILT, g_parser.GetValue("soilsiltout",0),format,-1,true,do_proj,p);
        }
    }
    if(g_parser.IsArgSet("soilsandout"))
    {
        if(g_input.SOILSAND != nullptr)
        {
            writeRasterProjected(*g_input.SOILSAND, g_parser.GetValue("soilsandout",0),format,-1,true,do_proj,p);
        }
    }
    if(g_parser.IsArgSet("soilorganicout"))
    {
        if(g_input.SOILORGANIC != nullptr)
        {
            writeRasterProjected(*g_input.SOILORGANIC, g_parser.GetValue("soilorganicout",0),format,-1,true,do_proj,p);
        }
    }
    if(g_parser.IsArgSet("soilgravelout"))
    {
        if(g_input.SOILGRAVEL != nullptr)
        {
            writeRasterProjected(*g_input.SOILGRAVEL, g_parser.GetValue("soilgravelout",0),format,-1,true,do_proj,p);
        }
    }
    if(g_parser.IsArgSet("thetasout"))
    {
        if(g_input.THETAS != nullptr)
        {
            writeRasterProjected(*g_input.THETAS, g_parser.GetValue("thetasout",0),format,-1,true,do_proj,p);
        }
    }
    if(g_parser.IsArgSet("luout"))
    {
        if(g_input.LU != nullptr)
        {
            writeRasterProjected(*g_input.LU, g_parser.GetValue("luout",0),format,-1,true,do_proj,p);
        }
    }
    if(g_parser.IsArgSet("manout"))
    {
        if(g_input.MANNING != nullptr)
        {
            writeRasterProjected(*g_input.MANNING, g_parser.GetValue("manout",0),format,-1,true,do_proj,p);
        }

    }
    if(g_parser.IsArgSet("dout"))
    {
        if(g_input.DEMREFINE != nullptr)
        {
            writeRasterProjected(*g_input.DEMREFINE, g_parser.GetValue("dout",0),format,-1,true,do_proj,p);

        } else if(g_input.DEM != nullptr)
        {
            writeRasterProjected(*g_input.DEM, g_parser.GetValue("dout",0),format,-1,true,do_proj,p);
        }

    }
    if(g_parser.IsArgSet("dlrout"))
    {
        if(g_input.DEM != nullptr)
        {
            writeRasterProjected(*g_input.DEM, g_parser.GetValue("dlrout",0),format,-1,true,do_proj,p);
        }

    }
    if(g_parser.IsArgSet("dchout"))
    {
        if(g_input.CHDEM != nullptr)
        {
            writeRasterProjected(*g_input.CHDEM, g_parser.GetValue("dchout",0),format,-1,true,do_proj,p);
        }

    }
    if(g_parser.IsArgSet("rainout"))
    {
        if(g_input.RAIN != nullptr)
        {
            //the rain alone: the discharge boundary conditions that FFPrepFinalize added as rain in their cells are left
            //out (they are written with -bcondout), so a model that takes both, such as the dynamic model of the
            //interface, gets every discharge once
            std::unique_ptr<GeoMapf> rain_only(g_input.RAIN->GetCopy());
            for(const BoundaryCondition & bc : g_input.list_bcond)
            {
                if(bc.rain_added <= 0.0 || bc.r < 0 || bc.c < 0 || bc.r >= rain_only->nrRows() || bc.c >= rain_only->nrCols()) continue;
                float & v = rain_only->data[bc.r][bc.c];
                if(!pcr::isMV(v)) v = (float)(std::max(0.0,(double)(v) - bc.rain_added));
            }
            writeRasterProjected(*rain_only, g_parser.GetValue("rainout",0),format,-1,true,do_proj,p);
            //the duration of the rainfall (h) next to it (the map is an intensity over this duration), for models that
            //take the rainfall over, such as the dynamic model of the interface
            std::ofstream df(g_parser.GetValue("rainout",0) + ".duration");
            if(df)
            {
                df << g_input.duration << std::endl;
            }
            //and the level of the sea at the coast (m), with -d_ocean or -ocean
            if(g_input.do_ocean_boundary)
            {
                std::ofstream of(g_parser.GetValue("rainout",0) + ".ocean");
                if(of)
                {
                    of << g_input.ocean_boundary_value << std::endl;
                }
            }

        }

    }




    return 0;
}

#endif // FFPREPOUTPUT_H
