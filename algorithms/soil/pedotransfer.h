

extern "C"
{

    void EMSCRIPTEN_KEEPALIVE soil_to_properties(float * ret_theta, float * ret_coh, float * ret_ifa, float * ret_d50, float * data_clay, float * data_sand, float * data_dens, float * data_grav, float * data_soc , int w, int h, float in_dx)
    {
        float densityfactor = 0.95;

        //to get porosity
        GeoMapf * CLAY = new GeoMapf(data_clay,w,h,0.0,0.0, in_dx,- in_dx); //range 0 to 1
        GeoMapf * SAND = new GeoMapf(data_sand,w,h,0.0,0.0, in_dx,- in_dx); //range 0 to 1
        GeoMapf * DENS = new GeoMapf(data_dens,w,h,0.0,0.0, in_dx,- in_dx); //kg/m3
        GeoMapf * SOC = new GeoMapf(data_soc,w,h,0.0,0.0, in_dx,- in_dx); //ton/ha
        GeoMapf * GRAVEL = new GeoMapf(data_grav,w,h,0.0,0.0, in_dx,- in_dx); //0 to 1

        for (int r = 0; r < CLAY->Rows(); r++) { 
            for (int c = 0; c < CLAY->Cols(); c++) {

                int index = r* CLAY->Cols() + c;

                if(!pcr::isMV(CLAY->data[r][c]))
                {
                    

                    float sand = std::min(0.99f,std::max(0.01f,SAND->data[r][c]/1000.0f));
                    float clay = std::min(0.99f - sand,std::max(0.01f,CLAY->data[r][c]/1000.0f));
                    float silt = (1.0 - sand - clay);
                    float gravel = std::min(1.0f,std::max(0.0001f,GRAVEL->data[r][c]/1000.0f));

                    silt += std::max(0.0f,(1.0f - sand - clay - silt));
                    
                    float S = sand;
                    float C = clay;
                    float OM = std::min(1000.0f,std::max(0.01f,SOC->data[r][c]/100.0f));
                    float Gravel = std::min(1000.0f,std::max(0.01f, GRAVEL->data[r][c]));

                    float M1500 =-0.024*S+0.487*C+0.006*OM+0.005*S*OM-0.013*C*OM+0.068*S*C+0.031;
                    float M1500adj =M1500+0.14*M1500-0.02;
                    float M33  =-0.251*S+0.195*C+0.011*OM+0.006*S*OM-0.027*C*OM+0.452*S*C+0.299;
                    float M33adj = M33+(1.283*M33*M33-0.374*M33-0.015);
                    float PM33    = 0.278*S+0.034*C+0.022*OM-0.018*S*OM-0.027*C*OM-0.584*S*C+0.078;
                    float PM33adj = PM33+(0.636*PM33-0.107);
                    float SatPM33 = M33adj + PM33adj;
                    float SatSadj = -0.097*S+0.043;
                    float SadjSat = SatPM33  + SatSadj;
                    float Dens_om = (1-SadjSat)*2.65;
                    float Dens_comp = Dens_om * densityfactor;
                    float PORE_comp =(1-Dens_om/2.65)-(1.0-Dens_comp/2.65);
                    float M33comp = M33adj - 0.2*PORE_comp;
                    float thetast = 1.0-(Dens_comp/2.65);
                    float PoreMcomp = thetast-M33comp;
                    float LAMBDA = (std::log(M33comp)-std::log(M1500adj))/(std::log(1500.0)-std::log(33));
                    float GravelRedKsat =(1.0-Gravel)/(1.0-Gravel*(1.0-1.5*(Dens_comp/2.65)));

                    float Ksat1 =(1930.0*std::pow((PoreMcomp),(3.0-LAMBDA))*GravelRedKsat);

                    float BD1 = Gravel*2.65+(1.0f-Gravel)*Dens_comp;
                    float WP1 = M1500adj;
                    float FC1 = M33adj;
                    float PAW1 = (M33adj - M1500adj)*(1.0f-Gravel);

                    float bB = (std::log(1500.0f)-std::log(33.0f))/((std::log(FC1)-std::log(WP1)));
                    float aA = exp(std::log(33.0f) + bB*std::log(FC1));

                    float B = bB;
                    float A = aA;

                    float psi1 = std::max(10.0f,(float) std::pow(aA*(FC1 + 0.7 * (thetast - FC1)),-bB));
                    float thetai1 = (FC1 + 0.7 * (thetast - FC1));
                    
                    //cohesion
                    float cohesion = 38.4 - 36.7 * ((1.0-clay)*(1.0-clay)*(1.0-clay));
                    //internal friction angle

                    float ifa = ((1.0-gravel)*(22.1 * clay + 26.7 * silt + 36.8 * sand) + 41.0 * gravel) * 3.14159f/180.0f;

                    //d50
                    //volume scales with third power of grain size
                    float w_clay = clay *1.0/( 0.01 * 0.01 * 0.01);
                    float w_silt = silt * 1.0/(0.1 * 0.1 * 0.1);
                    float w_sand = sand ;
                    float w_gravel = gravel * 1.0/(10.0 * 10 * 10);
                 
                    float d50 = (0.001 * w_clay + 0.01 * w_silt + 0.1 * w_sand + 10 * w_gravel)/1000.0;

                    ret_theta[index] = thetast;
                    ret_coh[index] = cohesion;
                    ret_ifa[index] = ifa;
                    ret_d50[index] = d50;

                }else
                {
                    //very little soil, based on our experience, these values might give some good results still.
                    ret_theta[index] = 0.5;
                    ret_coh[index] = 20.0;
                    ret_ifa[index] = 0.4;
                    ret_d50[index] = 0.001;
                }
           

            }
        }


    }



}