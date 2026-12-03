#ifndef GLLISTENER_H
#define GLLISTENER_H

#include <string>

class GLListener
{
public:
    virtual void OnMouseScroll(double,double) = 0;
    virtual void OnMouseMove(double,double) = 0;
    virtual void OnMouseInOut(bool) = 0;
    virtual void OnMouseKey(int,int,int) = 0;
    virtual void OnFrameBufferSize(int,int) = 0;
    virtual void OnFrame() = 0;
    virtual void OnKey(int,int,int) = 0;
    virtual void OnFileDrop(std::string) = 0;
};


#endif // GLLISTENER_H

