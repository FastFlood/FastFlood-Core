#pragma once

// how the water in the soil is given: its content (m of water in the soil column: soil depth times moisture; the density of the
// soil is then the dry one, and with a porosity of 0.5 the water table stands twice as high) or the height of the water table
// (m above the base of the soil; the density of the soil includes its water)
enum class SoilWater { Content, Table };

// the forces on the base of a column of soil on an infinite slope (Pa): their ratio is the factor of safety. slope: its tangent;
// depth and water in m, density in kg/m3, cohesion in Pa, pga in m/s2
struct SlopeForces { float resisting, driving; };

inline static SlopeForces InfiniteSlopeForces(float slope, float depth, float density, float water, SoilWater kind, float cohesion, float tanphi, float pga = 0.0f)
{
    const float g = 9.81f, k = pga / g;
    float angle = std::atan(slope), sins = std::sin(angle), coss = std::cos(angle);
    float soil = density * depth, wet = 1000.0f * water;                    // kg/m2
    float weight = kind == SoilWater::Content? soil + wet : soil;
    SlopeForces f;
    // the friction works on the weight less the pore pressure: soil - wet for both kinds of water
    f.resisting = cohesion + g * (tanphi * (soil - wet) * coss * coss - k * sins * coss * (density * (depth - water) + wet));
    f.driving = g * (weight * sins * coss + k * coss * coss * weight);
    return f;
}

// cohesion in Pa (coh times coh_mult), friction angle in radians
inline static std::vector<GeoMapf*> AS_SlopeStabilityISS(GeoMapf * DEM, GeoMapf * soildepth, GeoMapf * coh, GeoMapf * ifa, GeoMapf * dens, GeoMapf * WH, SoilWater water, GeoMapf * PGA, float sfmax, bool do_failure, float coh_mult, float ifa_mult)
{

    GeoMapf * SF = DEM->GetCopy0();
    GeoMapf * FD = DEM->GetCopy0();

    float dx = DEM->cellSize();
    #pragma omp parallel for collapse(2)
    for(int r = 0; r < DEM->data.nr_rows();r++)
    {
        for(int c = 0; c < DEM->data.nr_cols();c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {
                GeoMapf * Other = DEM;

                float x_11 = GetMapValue_OUTORMV3x3Av(Other,r-1,c-1);
                float x_12 = GetMapValue_OUTORMV3x3Av(Other,r-1,c);
                float x_13 = GetMapValue_OUTORMV3x3Av(Other,r-1,c+1);
                float x_21 = GetMapValue_OUTORMV3x3Av(Other,r,c-1);
                float x_22 = GetMapValue_OUTORMV3x3Av(Other,r,c);
                float x_23 = GetMapValue_OUTORMV3x3Av(Other,r,c+1);
                float x_31 = GetMapValue_OUTORMV3x3Av(Other,r+1,c-1);
                float x_32 = GetMapValue_OUTORMV3x3Av(Other,r+1,c);
                float x_33 = GetMapValue_OUTORMV3x3Av(Other,r+1,c+1);

                float dzdx = (x_13 + 2.0f * x_23 + x_33 - x_11 - 2.0f* x_21 - x_31)/(8.0f*dx);
                float dzdy = (x_31 + 2.0f * x_32 + x_33 - x_11 - 2.0f * x_12 - x_13)/(8.0f*dx);

                SlopeForces f = InfiniteSlopeForces(std::sqrt(dzdx*dzdx + dzdy*dzdy),soildepth->data[r][c],dens->data[r][c],WH->data[r][c],water,
                                                    coh_mult * coh->data[r][c],ifa_mult * tan(ifa->data[r][c]),PGA->data[r][c]);

                FD->data[r][c] = 0.0;
                if(f.driving > 1e-12)
                {
                    SF->data[r][c] = f.resisting / f.driving;

                    if(SF->data[r][c] < 1.0)
                    {
                        //a shallow landslide slides on the contact of soil and bedrock: the whole soil column fails (not only
                        //the part that would have to go for the rest to be stable)
                        FD->data[r][c] = std::max(0.0f,soildepth->data[r][c]);
                    }

                }else {
                    pcr::setMV(SF->data[r][c]);
                }
            }


        }
    }

    return {SF,FD};
}




inline static std::vector<GeoMapf*> AS_SlopeStabilityIFM(GeoMapf * DEMORG, GeoMapf * soildepthorg, GeoMapf * coh, GeoMapf * ifa, GeoMapf * dens, GeoMapf * WH, SoilWater water, float sfmax,int iter, bool do_failure, float coh_mult, float ifa_mult)
{

    GeoMapf * soildepth = soildepthorg->GetCopy();
    GeoMapf * DEM = DEMORG->GetCopy();
    GeoMapf * SF = DEM->GetCopy0();
    GeoMapf * FD = DEM->GetCopy0();
    GeoMapf * FDT = DEM->GetCopy0();

    for(int i = 0; i < iter; i++)
    {
        float dx = DEM->cellSize();
        #pragma omp parallel for collapse(2)
        for(int r = 0; r < DEM->data.nr_rows();r++)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    GeoMapf * Other = DEM;

                    float x_11 = GetMapValue_OUTORMV3x3Av(Other,r-1,c-1);
                    float x_12 = GetMapValue_OUTORMV3x3Av(Other,r-1,c);
                    float x_13 = GetMapValue_OUTORMV3x3Av(Other,r-1,c+1);
                    float x_21 = GetMapValue_OUTORMV3x3Av(Other,r,c-1);
                    float x_22 = GetMapValue_OUTORMV3x3Av(Other,r,c);
                    float x_23 = GetMapValue_OUTORMV3x3Av(Other,r,c+1);
                    float x_31 = GetMapValue_OUTORMV3x3Av(Other,r+1,c-1);
                    float x_32 = GetMapValue_OUTORMV3x3Av(Other,r+1,c);
                    float x_33 = GetMapValue_OUTORMV3x3Av(Other,r+1,c+1);

                    float dzdx = (x_13 + 2.0f * x_23 + x_33 - x_11 - 2.0f* x_21 - x_31)/(8.0f*dx);
                    float dzdy = (x_31 + 2.0f * x_32 + x_33 - x_11 - 2.0f * x_12 - x_13)/(8.0f*dx);

                    SlopeForces f = InfiniteSlopeForces(std::sqrt(dzdx*dzdx + dzdy*dzdy),soildepth->data[r][c],dens->data[r][c],WH->data[r][c],water,
                                                        coh_mult * coh->data[r][c],ifa_mult * tan(ifa->data[r][c]));
                    float safety = f.resisting / f.driving;

                    FD->data[r][c] = 0.0;
                    //(a cell whose soil failed in an earlier iteration keeps its factor of safety: no soil is left there)
                    if(f.driving > 1e-12 && (i == 0 || soildepth->data[r][c] > 1e-3))
                    {
                        if(i == 0)
                        {
                            SF->data[r][c] = safety;
                        }else
                        {

                            SF->data[r][c] = std::min(SF->data[r][c],safety);
                        }

                        if(safety < 1.0)
                        {
                            //the whole soil column fails (on the contact of soil and bedrock), also without cohesion
                            FD->data[r][c] = std::max(0.0f,soildepth->data[r][c]);
                        }else
                        {

                            FD->data[r][c] = 0.0;
                        }

                    }else {
                        FD->data[r][c] = 0.0;
                    }
                }


            }
        }

        bool has_failure= false;

        //#pragma omp parallel for collapse(2)
        for(int r = 0; r < DEM->data.nr_rows();r++)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    if(FD->data[r][c] > 0.01)
                    {
                        has_failure = true;

                        DEM->data[r][c] -= FD->data[r][c];
                        soildepth->data[r][c] -= FD->data[r][c];
                        FDT->data[r][c] += FD->data[r][c];
                        
                    }
                }
            }
        }
        if(!has_failure)
        {
            break;
        }
    }

    delete soildepth;
    delete DEM;
    delete FD;

    return {SF,FDT};

}