#pragma once
extern "C"
{


inline static std::vector<GeoMapf *> AS_GreenAndAmpt(GeoMapf * WFH, GeoMapf * water, GeoMapf * SD, GeoMapf * ksat, GeoMapf * ThetaS, GeoMapf * Theta, GeoMapf * psi, float dt)
{
    GeoMapf * wfhn = WFH->GetCopy();
    GeoMapf * watern = water->GetCopy();

    #pragma omp parallel for collapse(2)
    for(int r = 0; r < WFH->data.nr_rows();r++)
    {
        for(int c = 0; c < WFH->data.nr_cols();c++)
        {
            if(!pcr::isMV(WFH->data[r][c]))
            {
                float space_infil = std::max((float) (0.0),(float)(SD->data[r][c] - WFH->data[r][c]));

                float GA_PSI = psi->data[r][c];
                float KSattop = ksat->data[r][c];
                //Green-Ampt: f = K (1 + psi / L), L the depth of the wetting front (as GreenAndAmpt below)
                float ksat_wfcomp = KSattop * (1.0f + GA_PSI/(std::max(0.01f,(float)(WFH->data[r][c]))));

                float infil_pot = std::min((float)(water->data[r][c] * 0.95),std::min((float)(space_infil * 0.95),(float)(ksat_wfcomp * dt)));

                watern->data[r][c] = water->data[r][c] - infil_pot;
                wfhn->data[r][c] =  WFH->data[r][c] + infil_pot/std::max(0.00001f,(ThetaS->data[r][c] - Theta->data[r][c]));
            }
        }
    }

    return {wfhn,watern};

}

inline static std::pair<float,float> GreenAndAmpt(float WFH, float water, float SD, float ksat, float ThetaS, float Theta, float psi, float dt)
{
    float wfhn = WFH;
    float watern = water;

    if(!pcr::isMV(WFH))
    {
        float space_infil = std::max((float) (0.0),(float)(SD - WFH));

        float GA_PSI = psi;
        float KSattop = ksat;
        //Green-Ampt: f = K (1 + psi / L), L the depth of the wetting front (= K (1 + psi dtheta / F), F = L dtheta);
        //previously psi dtheta / L, which made the suction term dtheta times too small
        float ksat_wfcomp = KSattop * (1.0f + GA_PSI/(std::max(0.01f,(float)(WFH))));

        float infil_pot = std::min((float)(water),std::min((float)(space_infil * 0.5),(float)(ksat_wfcomp * dt)));

        watern = water - infil_pot;
        wfhn =  WFH + infil_pot/std::max(0.00001f,(ThetaS - Theta));
    }

    return std::pair<float,float>(wfhn,watern);

}

inline void EMSCRIPTEN_KEEPALIVE do_algo_infil(
    float*ret,
    int w, int h, 
    float*data_rain,
    float*data_ksat,
    float*data_dtheta,
    float*data_psi, //get from soil params?
    float shape,
    float duration)
{

    shape = std::max(0.0f,shape);

    //unavailable rain
    float n_av = std::pow(0.5,shape);
    
    float in_dx = 1.0;
    
    GeoMapf * rain = new GeoMapf(data_rain,w,h,0.0,0.0, in_dx,- in_dx);
	GeoMapf * ksat = new GeoMapf(data_ksat,w,h,0.0,0.0, in_dx,- in_dx);
	GeoMapf * dtheta = new GeoMapf(data_rain,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * psi = new GeoMapf(data_rain,w,h,0.0,0.0, in_dx,- in_dx);

    for(int r = 0; r < rain->nrCols(); r++)
    {
        for(int c = 0; c < rain->nrCols(); c++)
        {
            if(!pcr::isMV(rain->data[r][c]))
            {

                //get potential infiltration



                float rainh = std::max(0.000f,rain->data[r][c]);
                float ksath = std::max(0.000f,ksat->data[r][c]);
                float dthetah = std::max(0.000001f,dtheta->data[r][c]);
                float psih =std::max(0.000001f, psi->data[r][c]);


                //iterative solution for green and ampt cumulative infiltration
                //F = K t + psi dtheta * ln(1+F/(psi dtheta))

                //initial guess = K t
                //then trial and error untill convergence (typically in fewer than 10 iterations anyway)
                float F = ksath * duration;
                int iter = 0;
                while(iter <6)
                {
                    float Fn = ksath*duration + psih*dthetah * std::log(1.0f + F/(psih*dthetah));
                    if(F -Fn < 1e-12)
                    {
                        break;
                    }
                    iter++;
                }

                if(!std::isnormal(F))
                {
                    F = 0.0;
                }

                F =std::min(rainh * duration,F);
                float Frate = F/duration;
                //effective infilrtaiton is found



                //if ksat is higher then the rainfall rate, 
                //all might infiltrate in a steady state.
                //In reality the rainfall might be guessed as triangular more accurately,
                //this would lead to peaks with twice the average height
                //we approximate with a quadratic fraction (most of the rain is in lower intensities )
                //rain_runoffdirect = ((rain * (1+shape))/ksat)^2
                if(Frate < rainh* (1.0 + shape))
                {
                    float fraction = shape;
                    float perc = std::min(1.0f,Frate/std::max(1e-12f, (2.0f) * rainh));

                    F = F* (1.0f-fraction) + F*(1.0-perc)*(fraction);

                }else{


                }


                int index = r* rain->Cols() + c;
                if(!pcr::isMV(rain->data[r][c]))
                {
                    float Frate_final = F/duration;
                    ret[index] = Frate_final;
                }

            }
        }
    }
}
}

