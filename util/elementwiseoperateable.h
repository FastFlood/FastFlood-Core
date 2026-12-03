#ifndef ELEMENTWISEOPERATEABLE_H
#define ELEMENTWISEOPERATEABLE_H


#define SIMPLE_FUNCTION_OPERATION_ELEMENTWISE(name, funcn) template<typename T, typename F>                               \
                                                                void (name)(ElementWiseOperateAble<T> &obj)                    \
                                                                { MapSimpleFunction(obj, (funcn));                          \
                                                                }
#include <memory>
#include <vector>

template<typename T>
class ElementWiseOperateAble
{

    inline virtual T& ElementAtFlattened(size_t index) = 0;
    virtual size_t ElementCountFlattened(){ return 0;}
};


template<typename T, typename F>
inline static void MapSimpleFunction(ElementWiseOperateAble<T> &obj, F && callable)
{
    for(size_t i = 0; i < obj->ElementCountFlattened(); i++)
    {
        obj.ElementAtFlattened(i) = callable(obj.ElementAtFlattened(i));
    }
}

SIMPLE_FUNCTION_OPERATION_ELEMENTWISE(sin,sin)


#endif // ELEMENTWISEOPERATEABLE_H
