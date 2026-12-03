#ifndef IMAGE_H
#define IMAGE_H

#include "../external/nanovg/stb_image.h"
#include "../external/nanovg/stb_image_write.h"
#include <vector>

class Image
{
private:

    unsigned int n = 1;
    unsigned int width = 0;
    unsigned int height = 0;
    unsigned char * data= nullptr;
public:
    Image()
    {

    }
    Image(std::vector<unsigned char> image)
    {
        //try another format, probably png or jpeg
        int w = 0;
        int h = 0;
        int ns = 0;
        unsigned char *in_data = stbi_load_from_memory(image.data(),image.size(), &w, &h, &ns, 0);

        width = std::max(0,w);
        height = std::max(0,h);
        n = std::max(ns,0);
        data = in_data;
    }
    Image(unsigned char * in_data, unsigned int in_n, unsigned int in_width, unsigned int in_height)
    {
        data = in_data;
        n = in_n;
        width = in_width;
        height = in_height;
    }
    Image(std::string file)
    {
        LoadFromFile(file);
    }
    inline unsigned int GetWidth() const
    {
        return width;
    }
    inline unsigned int GetHeight() const
    {
        return height;
    }
    inline unsigned int GetComponents() const
    {
        return n;
    }

    //returns a rgba8 data ptr in opengl structure (at least, if there are 4 cdomponents)
    inline unsigned char * GetDataPtr()
    {
        return data;
    }
    operator bool() const
    {
        return data != nullptr;
    }
    inline void LoadFromFile(std::string file)
    {
        if(data != nullptr)
        {
            stbi_image_free(data);
        }
        int w = 0;
        int h = 0;
        int ns = 0;
        unsigned char *in_data = stbi_load(file.c_str(), &w, &h, &ns, 0);
        width = std::max(0,w);
        height = std::max(0,h);
        n = std::max(ns,0);
        data = in_data;
    }
    ~Image()
    {
        stbi_image_free(data);
    }

};
#endif // IMAGE_H
