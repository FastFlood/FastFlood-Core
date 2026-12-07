#ifndef EXTENSIONPROVIDER_H
#define EXTENSIONPROVIDER_H

#include "vector"
#include <string>


// does a file name end with an extension, in capitals or not (.TIF, .Jpg)
inline static bool FFEndsWithNoCase(const std::string & file, const std::string & ext)
{
    if(file.size() < ext.size()) return false;
    for(size_t i = 0; i < ext.size(); i++)
    {
        char a = file[file.size() - ext.size() + i], b = ext[i];
        if(a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if(b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if(a != b) return false;
    }
    return true;
}

enum class FF_FILE_TYPE
{
    UNKNOWN =0,
    MAP =1,
    RUN =2,
    SCRIPT =3,
    VECTOR =4,
    TABLE =5,
    POINTCLOUD =6,
    FIELD =7,
    MODEL =8,
    RIGIDWORLD =9
};

inline static std::vector<std::string> GetImageAndMapExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".map");
    ret.push_back(".tif");
    ret.push_back(".jp2");
    ret.push_back(".tiff");
    ret.push_back(".asc");
    ret.push_back(".jpg");
    ret.push_back(".jpeg");
    ret.push_back(".png");
    ret.push_back(".bmp");
    ret.push_back(".cdf"); //netCDF
    ret.push_back(".webp");
    ret.push_back(".gif");
    ret.push_back(".jxl");
    return ret;
}

inline static std::vector<std::string> GetMapExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".map");
    ret.push_back(".tif");
    ret.push_back(".jp2");
    ret.push_back(".tiff");
    ret.push_back(".asc");
    ret.push_back(".jpg");
    ret.push_back(".jpeg");
    ret.push_back(".png");
    ret.push_back(".bmp");
    ret.push_back(".cdf"); //netCDF
    ret.push_back(".webp");
    ret.push_back(".gif");
    ret.push_back(".jxl");
    return ret;
}
inline static std::vector<std::string> GetMapExtensionGDALDriver()
{
    std::vector<std::string> ret;
    ret.push_back("PCRaster");
    ret.push_back("GTIFF");
    ret.push_back("JP2OpenJPEG");
    ret.push_back("GTIFF");
    ret.push_back("AAIGRID");
    ret.push_back("JPEG");
    ret.push_back("JPEG");
    ret.push_back("PNG");
    ret.push_back("BMP");
    ret.push_back("netCDF");
    ret.push_back("WEBP");
    ret.push_back("GIF");
    ret.push_back("JPEGXL");
    ret.push_back("SAFE");

    return ret;
}

inline static bool IsMapFile(std::string file)
{
    std::vector<std::string> extensions = GetMapExtensions();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return true;
        }
    }

    return false;
}


inline static std::vector<bool> GetMapExtensionGDALDriverMultiLayerSupport()
{
    std::vector<bool> ret;
    ret.push_back(false);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(false);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(false);
    ret.push_back(true);

    return ret;
}
inline static std::vector<bool> GetMapExtensionGDALDriverMultiLayerSupport3or1Only()
{
    std::vector<bool> ret;
    ret.push_back(false);
    ret.push_back(false);
    ret.push_back(false);
    ret.push_back(false);
    ret.push_back(false);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(true);
    ret.push_back(false);
    ret.push_back(false);
    ret.push_back(false);
    ret.push_back(false);
    return ret;
}

inline static bool GetGDALDriverForRasterFileBandCountRSupport(std::string file, int bands)
{
    if(bands == 1)
    {
        return true;
    }
    if(bands == 0)
    {
        return false;
    }
    std::vector<std::string> drivers = GetMapExtensionGDALDriver();
    std::vector<std::string> extensions = GetMapExtensions();
    std::vector<bool> mlsup =GetMapExtensionGDALDriverMultiLayerSupport();
    std::vector<bool> mlsup31 =GetMapExtensionGDALDriverMultiLayerSupport3or1Only();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            if(bands > 2)
            {
                return mlsup.at(i) && !mlsup31.at(i);
            }else {
                return mlsup.at(i);
            }

        }
    }

    return false;

}


inline static bool GetGDALDriverForRasterFileBandCountSupport(std::string file, int bands)
{
    if(bands == 1)
    {
        return true;
    }
    if(bands == 0)
    {
        return false;
    }
    std::vector<std::string> drivers = GetMapExtensionGDALDriver();
    std::vector<std::string> extensions = GetMapExtensions();
    std::vector<bool> mlsup =GetMapExtensionGDALDriverMultiLayerSupport();
    std::vector<bool> mlsup31 =GetMapExtensionGDALDriverMultiLayerSupport3or1Only();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            if(bands != 3 && bands != 1)   //(drivers that take only 3 or 1 bands can not write other band counts)
            {
                return mlsup.at(i) && !mlsup31.at(i);
            }else {
                return mlsup.at(i);
            }

        }
    }

    return false;

}


inline static std::string GetGDALDriverForRasterFile(std::string file)
{
    std::vector<std::string> drivers = GetMapExtensionGDALDriver();
    std::vector<std::string> extensions = GetMapExtensions();
    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return drivers.at(i);
            break;
        }
    }

    return std::string();

}


inline static std::vector<std::string> GetShapeExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".shp");
    ret.push_back(".gpkg");
    ret.push_back(".kml");
    ret.push_back(".osm");
    ret.push_back(".geojson");

    return ret;
}
inline static std::vector<std::string> GetShapeExtensionsGDALDriver()
{
    std::vector<std::string> ret;
    ret.push_back("ESRI ShapeFile");
    ret.push_back("GPKG");
    ret.push_back("LIBKML");
    ret.push_back("OSM");
    ret.push_back("GeoJSON");
    return ret;
}

inline static bool IsShapeFile(std::string file)
{
    std::vector<std::string> extensions = GetShapeExtensions();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return true;
        }
    }

    return false;
}


inline static std::string GetGDALDriverForShapeFile(std::string file)
{
    std::vector<std::string> drivers = GetShapeExtensionsGDALDriver();
    std::vector<std::string> extensions = GetShapeExtensions();
    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return drivers.at(i);
            break;
        }
    }

    return std::string();

}
inline static std::vector<std::string> GetTableExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".csv");
    ret.push_back(".tbl");
    return ret;
}

inline static bool IsTableFile(std::string file)
{
    std::vector<std::string> extensions = GetTableExtensions();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return true;
        }
    }

    return false;
}

inline static std::vector<std::string> GetScriptExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".script");
    ret.push_back(".cl");
    ret.push_back(".c");
    ret.push_back(".glsl");
    ret.push_back(".txt");
    ret.push_back(".json");
    ret.push_back(".ini");
    ret.push_back(".cpp");
    ret.push_back(".h");
    ret.push_back(".hpp");
    ret.push_back(".cxx");
    return ret;
}

inline static bool IsScriptFile(std::string file)
{
    std::vector<std::string> extensions = GetScriptExtensions();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return true;
        }
    }

    return false;
}

inline static std::vector<std::string> GetModelExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".obj");
    ret.push_back(".ply");
    ret.push_back(".blend");
    ret.push_back(".stl");
    ret.push_back(".3ds");
    ret.push_back(".dae");
    return ret;
}
inline static std::vector<std::string> GetModelExtensionsFormat()
{
    std::vector<std::string> ret;
    ret.push_back("obj");
    ret.push_back("ply");
    ret.push_back("");
    ret.push_back("stl");
    ret.push_back("3ds");
    ret.push_back("collada");
    return ret;
}


inline static bool IsModelFile(std::string file)
{
    std::vector<std::string> extensions = GetModelExtensions();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return true;
        }
    }

    return false;
}

inline static std::vector<std::string> GetPointCloudExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".las");
    ret.push_back(".ply");
    ret.push_back(".npy");
    ret.push_back(".mat");
    return ret;
}

inline static std::vector<std::string> GetFieldExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".fld");
    ret.push_back(".nc"); //netcdf - version 4, could also be a raster
    return ret;
}


inline static bool IsFieldFile(std::string file)
{
    std::vector<std::string> extensions = GetFieldExtensions();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return true;
        }
    }

    return false;
}

inline static bool IsPointCloudFile(std::string file)
{
    std::vector<std::string> extensions = GetPointCloudExtensions();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return true;
        }
    }

    return false;
}


inline static std::vector<std::string> GetRigidWorldExtensions()
{
    std::vector<std::string> ret;
    ret.push_back(".rgw");//netcdf - version 4, could also be a raster
    return ret;
}


inline static bool IsRigidWorldFile(std::string file)
{
    std::vector<std::string> extensions = GetRigidWorldExtensions();

    for(int i = 0; i < extensions.size(); i++)
    {
        if(FFEndsWithNoCase(file,extensions.at(i)))
        {
            return true;
        }
    }

    return false;
}


inline static std::string GetExtensionsFileFilter(std::vector<std::string> exts)
{
    std::string ret;


    for(int i = 0; i < exts.size(); i++)
    {
        ret += "*" + exts.at(i);
        ret += ";";
    }

    ret += ";*.*";

    return ret;

}

inline static std::vector<std::string> GetExtensionsFileFilters(std::vector<std::string> exts)
{
    std::vector<std::string> ret;

    std::string filt1;

    for(int i = 0; i < exts.size(); i++)
    {
        filt1+= "*" + exts.at(i);
        filt1 += ";";
    }

    std::string filt2 = "All files (*.*)";

    ret.push_back(filt2);
    ret.push_back(filt1);

    return ret;

}


inline static std::vector<std::string> GetAllExtensions()
{

    std::vector<std::string> ext1 = GetMapExtensions();
    std::vector<std::string> ext2 = GetShapeExtensions();
    std::vector<std::string> ext3 = GetTableExtensions();
    std::vector<std::string> ext4 = GetModelExtensions();
    std::vector<std::string> ext5 = GetPointCloudExtensions();
    std::vector<std::string> ext6 = GetFieldExtensions();
    std::vector<std::string> ext7 = GetRigidWorldExtensions();
    std::vector<std::string> ext8 = GetScriptExtensions();

    std::vector<std::vector<std::string>> exts = {ext1,ext2,ext3,ext4,ext5,ext6,ext7,ext8};

    std::vector<std::string> ret;


    for(int i = 0; i < exts.size(); i++)
    {
        for(int j = 0; j < exts.at(i).size(); j++)
        {
            ret.push_back(exts.at(i).at(j));
        }
    }


    return ret;
}

inline static bool CheckIfSupportedFileName(std::string fname)
{
    std::vector<std::string> exts = GetAllExtensions();

    for(int i = 0; i < exts.size(); i++)
    {
        if(fname.ends_with(exts.at(i)))
        {
            return true;
        }

    }
    return false;


}

inline static std::vector<std::string> GetAllExtensionsFilter()
{

    std::vector<std::string> ext1 = GetMapExtensions();
    std::vector<std::string> ext2 = GetShapeExtensions();
    std::vector<std::string> ext3 = GetTableExtensions();
    std::vector<std::string> ext4 = GetModelExtensions();
    std::vector<std::string> ext5 = GetPointCloudExtensions();
    std::vector<std::string> ext6 = GetFieldExtensions();
    std::vector<std::string> ext7 = GetRigidWorldExtensions();
    std::vector<std::string> ext8 = GetScriptExtensions();
    std::vector<std::vector<std::string>> exts = {ext1,ext2,ext3,ext4,ext5,ext6,ext7};

    std::vector<std::string> ret;


    for(int i = 0; i < exts.size(); i++)
    {
        for(int j = 0; j < exts.at(i).size(); j++)
        {
            ret.push_back("*"+exts.at(i).at(j));
        }
    }


    return ret;
}


inline FF_FILE_TYPE GetFileTypeFromExtension(std::string filepath)
{
    if(IsPointCloudFile(filepath))
    {
        return FF_FILE_TYPE::POINTCLOUD;

    }else if(IsMapFile(filepath))
    {
        return FF_FILE_TYPE::MAP;

    }else if(IsShapeFile((filepath)))
    {

        return FF_FILE_TYPE::VECTOR;

    }else if(IsModelFile((filepath)))
    {
        return FF_FILE_TYPE::MODEL;
    }else if(IsFieldFile((filepath)))
    {
        return FF_FILE_TYPE::FIELD;
    }else if(IsScriptFile((filepath)))
    {
        return FF_FILE_TYPE::SCRIPT;
    }else if(IsTableFile((filepath)))
    {
        return FF_FILE_TYPE::TABLE;
    }else if(IsRigidWorldFile((filepath)))
    {
        return FF_FILE_TYPE::RIGIDWORLD;
    }else if(filepath.ends_with(".run"))
    {
        return FF_FILE_TYPE::RUN;
    }else
    {
        return FF_FILE_TYPE::UNKNOWN;
    }

/*
#define FF_FILE_TYPE::UNKNOWN 0
#define FF_FILE_TYPE::MAP 1
#define FF_FILE_TYPE::RUN 2
#define FF_FILE_TYPE::SCRIPT 3
#define FF_FILE_TYPE::VECTOR 4
#define FF_FILE_TYPE::TABLE 5
#define FF_FILE_TYPE::POINTCLOUD 6
#define FF_FILE_TYPE::FIELD 7
#define FF_FILE_TYPE::MODEL 8
*/


}
#endif // EXTENSIONPROVIDER_H
