#ifndef COREUPDATEABLE_H
#define COREUPDATEABLE_H


class CoreUpdateAble
{
public:
    inline virtual bool Update(double dt, double t)
    {

        return true;
    };

};

#endif //COREUPDATEABLE
