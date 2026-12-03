#ifndef CUSTOMURL_H
#define CUSTOMURL_H

#include <string>
#include <utility>
#include "../util/stringutil.h"

inline std::pair<std::string,std::string> GetCustomUrlAndPost(const std::string &urltemplate,
                                                              const std::vector<std::string> &parnames,
                                                              const std::vector<std::string> &parvalues,
                                                              const std::vector<std::string> &add_pars = {},
                                                              const std::vector<std::string> &add_vals = {})
{

    std::string url = urltemplate;
    std::string post = ""; //remains empty if all params are in the url template


    for(size_t i = 0; i < parnames.size(); i++)
    {
        if(url.find_first_of("{"+parnames[i]+"}") != std::string::npos)
        {
            url = string_replace(url,"{"+parnames[i]+"}",parvalues[i]);
        }else
        {
            post = "\""+parnames[i]+"\"" + ": \"" +parvalues[i]+ "\" ,\n"+ post;
        }

    }

    for(size_t i = 0; i < add_pars.size(); i++)
    {
        if(add_vals.size() > i)
        {
            if(url.find_first_of("{"+add_pars[i]+"}") != std::string::npos)
            {
                url = string_replace(url,"{"+add_pars[i]+"}",add_vals[i]);
            }else
            {
                post = "\""+add_pars[i]+"\"" + ":\"" +add_vals[i]+ "\",\n"+ post;
            }

        }else
        {
            FF_ERROR("Invalid call to GetCustomUrlAndPost, check function call config for additional parameters");
            break;
        }
    }
    if(post.size() > 0)
    {
        post = "{ \n" + post + " \n}";
    }

    return std::pair<std::string,std::string>(url,post);
}

#endif // CUSTOMURL_H
