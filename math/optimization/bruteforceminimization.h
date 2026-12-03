#ifndef BRUTEFORCEMINIMiZATION_H
#define BRUTEFORCEMINIMiZATION_H

#include <vector>
#include <mutex>

inline void WaitForThreadsInListIfNLargerThen(std::vector<std::thread> & tlist, unsigned int n)
{
    FF::cout << "wait for running calibration models to finish " << tlist.size() << " " << n << std::endl;
    if(tlist.size() >= std::max((unsigned int)1,n))
    {
        std::for_each(tlist.begin(), tlist.end(), [](std::thread &t)
        {
            t.join();
        });

        tlist.clear();
    }
}

//a simple brute force minimization scheme, with some small nexted cascading approach
//normally brute force is quite slow (x^n sims required), so make sure to keep the number
//of variations per parameter low, perhaps 3 parameters with 4 variations (3^4 = 27 sims), or 2 with 6 (2^6=36 sims)
//second attempts takes a +/- half detail step around the last optimal parameter values.
//not trying all combinations, but just n*2
//this function does simulations simultaneously, with a tmost n_threaded at the same time
//watch out for memory usage
template<typename F>
inline int MinimizeFunctionBruteForce(std::vector<double> params,  F && fin , std::vector<double> params_min, std::vector<double> params_max, std::vector<int> iters, bool do_final_step,std::vector<double> &params_ret, std::vector<double> &out_errors, std::vector<std::vector<double>> &out_params,unsigned int n_threaded = 4)
{
    int n_params = params.size();

    std::vector<int> iterindex;
    for(int i = 0; i < n_params; i++)
    {
        iterindex.push_back(0);
    }

    bool end = false;

    std::mutex outputmutex;
    std::vector<std::vector<double>> inputs;
    std::vector<double> errors;

    std::vector<std::thread> modelthreads;

    while(!end){

        bool endall = true;
        for(int i = 0; i < n_params; i++)
        {
            if(iterindex[i] != iters[i]-1)
            {
                endall = false;
            }
        }
        if(endall)
        {
            break;
        }
        //get parameter values
        std::vector<double> parvals = {};
        for(int i = 0; i < n_params; i++)
        {
            int par_i_cur= iterindex[i];
            int par_niter = std::max(1,iters[i]);
            double vali = par_niter <= 1? 1.0: params_min[i]  + static_cast<double>(par_i_cur) * (params_max[i] - params_min[i])/(static_cast<double>(par_niter-1));
            parvals.push_back(vali);
        }

        iterindex[0] += 1;
        for(int i = 0; i < n_params; i++)
        {
            if(iterindex[i] > iters[i]-1)
            {
                iterindex[i] = 0;
                if(i < n_params-1)
                {
                    iterindex[i+1] += 1;
                }
            }
        }


    }

    int n_sims = inputs.size();
    FF::cout << "Calibrating cascading regular gridded parameter space, starting with " << n_sims << " simulations " << std::endl;

    for(int i = 0; i < n_params; i++)
    {
        iterindex[i] = 0;
    }
    end = false;
    while(!end){

        //get parameter values
        std::vector<double> parvals = {};
        for(int i = 0; i < n_params; i++)
        {
            int par_i_cur= iterindex[i];
            int par_niter = std::max(1,iters[i]);
            double vali = par_niter <= 1? 1.0: params_min[i]  + static_cast<double>(par_i_cur) * (params_max[i] - params_min[i])/(static_cast<double>(par_niter-1));
            parvals.push_back(vali);
        }

        WaitForThreadsInListIfNLargerThen(modelthreads,n_threaded);

        //call f
        try
        {
            if(n_threaded > 1)
            {
                modelthreads.push_back(std::thread([&,parvals]()
                {
                    double err = fin(parvals);
                    outputmutex.lock();
                    errors.push_back(err);
                    inputs.push_back(parvals);
                    outputmutex.unlock();
                }));
            }else
            {
                double err = fin(parvals);
                outputmutex.lock();
                errors.push_back(err);
                inputs.push_back(parvals);
                outputmutex.unlock();
            }
        }catch(...)
        {
            FF::cout << "Error while running model for calibration procedure " << std::endl;
            return -1;
        }

        bool all_end = true;
        for(int i = 0; i < n_params; i++)
        {
            if(iterindex[i] < iters[i]-1)
            {
                all_end = false;
                break;
            }
        }
        if(all_end)
        {
            FF::cout << "All simulations initiated" <<std::endl;
            end = true;
            break;
        }

        iterindex[0] += 1;
        for(int i = 0; i < n_params; i++)
        {
            if(iterindex[i] > iters[i]-1)
            {
                iterindex[i] = 0;
                if(i < n_params-1)
                {
                    iterindex[i+1] += 1;
                }
            }
        }
    }

    FF::cout << "Done with initiating primary brute-force simulations  "<< std::endl;

    WaitForThreadsInListIfNLargerThen(modelthreads,0);

    //finally, get our closest score, and do one final attempt
    //for each parameter with variation, add 2 variations (+/-) with half the distance used in the normal calibration
    if(do_final_step && n_sims > 0 )
    {
        std::vector<double> parvals_best = {};
        std::vector<double> err_best = {};

        double error_min = 0.0;
        for(int i = 0; i < inputs.size(); i++)
        {
            if(i == 0)
            {
                parvals_best = inputs[i];
                error_min = errors[i];
            }else
            {
                if(error_min > errors[i])
                {
                    parvals_best = inputs[i];
                    error_min = errors[i];
                }
            }
        }


        for(int i = 0; i < n_params; i++)
        {
            std::vector<double> parvals_best_temp = parvals_best;

            int par_niter = std::max(1,iters[i]);
            double delta = 0.5 * (params_max[i] - params_min[i])/(static_cast<double>(par_niter-1));
            if(par_niter > 1)
            {
                parvals_best_temp[i] -= delta;

                WaitForThreadsInListIfNLargerThen(modelthreads,n_threaded);
                //call f
                try
                {
                    if(n_threaded > 1)
                    {
                        modelthreads.push_back(std::thread([&,parvals_best_temp]()
                        {
                            double err = fin(parvals_best_temp);
                            outputmutex.lock();
                            errors.push_back(err);
                            inputs.push_back(parvals_best_temp);
                            outputmutex.unlock();
                        }));
                    }else
                    {
                        double err = fin(parvals_best_temp);
                        outputmutex.lock();
                        errors.push_back(err);
                        inputs.push_back(parvals_best_temp);
                        outputmutex.unlock();
                    }
                }catch(...)
                {
                    return -1;
                }

                parvals_best_temp[i] += 2.0*delta;

                WaitForThreadsInListIfNLargerThen(modelthreads,n_threaded);

                //call f
                try
                {
                    if(n_threaded > 1)
                    {
                        modelthreads.push_back(std::thread([&, parvals_best_temp]()
                        {
                            double err = fin(parvals_best_temp);
                            outputmutex.lock();
                            errors.push_back(err);
                            inputs.push_back(parvals_best_temp);
                            outputmutex.unlock();
                        }));
                    }else
                    {
                        double err = fin(parvals_best_temp);
                        outputmutex.lock();
                        errors.push_back(err);
                        inputs.push_back(parvals_best_temp);
                        outputmutex.unlock();
                    }
                }catch(...)
                {
                    return -1;
                }

            }
        }


    }


    WaitForThreadsInListIfNLargerThen(modelthreads,0);


    //now finally get the real best simulation
    std::vector<double> parvals_best = {};
    std::vector<double> err_best = {};

    double error_min = 0.0;
    for(int i = 0; i < inputs.size(); i++)
    {
        if(i == 0)
        {
            parvals_best = inputs[i];
            error_min = errors[i];
        }else
        {
            if(error_min > errors[i])
            {
                parvals_best = inputs[i];
                error_min = errors[i];
            }
        }
    }
    //set return parameters
    params_ret = parvals_best;

    out_errors = errors;
    out_params = inputs;

    return 0;
}

#endif
