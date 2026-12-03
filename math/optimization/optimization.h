#ifndef OPTIMIZATION_H
#define OPTIMIZATION_H

#include "bruteforceminimization.h"
#include "leastsquares.h"
#include "nelder-mead.h"
#include "bfgs/bfgs.h"




template<typename F>
inline int MinimizeFunction(std::vector<double> factor, F && fin, int iters = 20)
{


    //depending on the method
    std::function<double(std::vector<double>)> f = [fin](std::vector<double> params){

        return fin(params);
    };

    std::vector<double> result;
    std::vector<bool> positive;
    int ret = MinimizeFunctionGradientDescent(factor, positive, f, result, 0.001, 1.0, iters );


    return 0;
}




#endif // OPTIMIZATION_H
