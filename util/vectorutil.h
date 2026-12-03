#ifndef VECTORUTIL_H
#define VECTORUTIL_H


#include <vector>

template<typename T>
bool vector_contains(std::vector<T> &vec, T check)
{
    unsigned size = vec.size();
    for( unsigned i = 0; i < size; ++i )
    {
        if(vec[i] == check)
        {
            return true;
        }
    }
    return false;
}

template<typename T>
void vector_keepuniques(std::vector<T> &vec)
{
    std::vector<T> s;
    unsigned size = vec.size();
    for( unsigned i = 0; i < size; ++i )
    {
        if(!vector_contains(s,vec[i]))
        {
            s.push_back(vec[i]);
        }
    }
}

template<typename T>
bool AnyNullPtr(std::vector<T*> &vec)
{
    for(size_t i = 0; i < vec.size(); i++)
    {
        if(vec[i] == nullptr){
            return true;
        }
    }
}

#endif // VECTORUTIL_H
