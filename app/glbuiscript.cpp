


//#include "glbuiaccess.h"
//#include "glbappaccess.h"
#include "scriptengine.h"
#include "string"
#include "fh/app.h"
#include "uiscripthost.h"

std::vector<std::string> g_MapTargetNames;
std::vector<std::weak_ptr<MapWidget*>> g_MapTargets;

size_t AddFileLayer(std::string &name,std::string &file)
{
    if(g_App)
    {
        Ref<FFUIWindow> ffw = g_App->GetPrimaryUIWindow();
        size_t ret = ffw->OpenFile(file);
        return ret;
    }else{

    }
    return 0;
}

size_t AddOrUpdateMapLayer(std::string name, ShapeFile * data)
{
    if(g_App)
    {
        Ref<FFUIWindow> ffw = g_App->GetPrimaryUIWindow();
        //ffw->
    }
    return 0;
}

size_t AddOrUpdateMapLayer(size_t lin, GeoMapf * data )
{
    if(g_App)
    {
        Ref<FFUIWindow> ffw = g_App->GetPrimaryUIWindow();
        if(ffw)
        {
            std::shared_ptr<UILayer> rl = ffw->GetLayerByUID(lin);
            if(rl)
            {
                bool do_replace_generic =true;
                if(rl->HasDirectReplace())
                {

                    MapRasterLayer * mrl = dynamic_cast<MapRasterLayer*>(rl.get());
                    if(mrl)
                    {
                        ffw->LockLayers();
                        if(mrl->DirectReplace({data}))
                        {
                            do_replace_generic=false;

                        }else
                        {

                        }
                        ffw->UnLockLayers();
                    }
                }


                if(do_replace_generic){
                    //first remove this layer,
                    std::shared_ptr<UILayer> rl2;
                    rl2 = std::make_shared<MapRasterLayer>(*data);
                    //then add new one
                    ffw->ReplaceLayer(rl,rl2);
                }
            }
        }
    }
    return 0;
}
size_t AddOrUpdateMapLayer(std::string &name, GeoMapf * data )
{
    if(g_App)
    {
        Ref<FFUIWindow> ffw = g_App->GetPrimaryUIWindow();
        if(ffw)
        {
            size_t lin = ffw->GetLayerUIDByName(name);
            if(lin > 0)
            {
                AddOrUpdateMapLayer(lin, data );
                return lin;

            }else
            {
                std::shared_ptr<UILayer> rl;
                rl = std::make_shared<MapRasterLayer>(*data);
                rl->SetName(name);
                return ffw->AddLayer(rl);
            }
        }
    }
    return 0;
}
std::map<std::string,std::string> GetLayerStyle(std::string l)
{
    return {};
}
std::map<std::string,std::string> GetLayerStyle(size_t l)
{
    return {};
}
void SetMapLayerStyle(size_t l, std::map<std::string, std::string> style)
{

}

void SetMapLayerStyle(std::string l, std::map<std::string, std::string> style)
{

}


void SetMapCRS(GeoProjection &P)
{
    if(g_App)
    {
        Ref<FFUIWindow> ffw = g_App->GetPrimaryUIWindow();
        ffw->GetMapWidget()->SetProjection(P);
    }

}


void SetMapRegion(BoundingBox b)
{
    if(g_App)
    {
        Ref<FFUIWindow> ffw = g_App->GetPrimaryUIWindow();
        ffw->GetMapWidget()->Set2DView(b);
    }

}

size_t GetLayerByName()
{
    return 0;
}


bool MenuCreate(std::string name, std::string json_templ)
{
    if(g_App)
    {
        Ref<FFUIWindow> ffw = g_App->GetPrimaryUIWindow();
        return ffw->AddLeftMenu(name,json_templ);
    }
    return false;
}
void MenuDestroy(std::string name)
{

}
void AddAction(std::string name, std::vector<std::string> options,
                         void * lambda)
{

}
void AddVariableListener(std::string name,
                         void * lambda)
{

}
void MenuAddVariable(std::string name,
                     std::string type,
                     std::string def,
                     bool required)
{

}
std::string GetMenuValues(std::string name)
{

    return "";
}
void SetMenuValue(std::string name, std::string var, GeoMapf*value)
{

}
void SetMenuValue(std::string name, std::string var, ShapeFile*value)
{

}
void SetMenuValue(std::string name, std::string var, BoundingBox value)
{

}
void SetMenuValue(std::string name, std::string var, GeoProjection*value)
{

}
void SetMenuValue(std::string name, std::string var, double value)
{

}
void SetMenuValue(std::string name, std::string var, bool value)
{

}
void SetMenuValue(std::string name, std::string var, std::string value)
{

}

GeoMapf* GetMenuValueMap(std::string name, std::string var)
{

    return nullptr;
}

ShapeFile* GetMenuValueShapes(std::string name, std::string var)
{

    return nullptr;
}

BoundingBox GetMenuValueRegion(std::string name, std::string var)
{

    return BoundingBox();
}

GeoProjection GetMenuValueProjection(std::string name, std::string var)
{

    return GeoProjection();
}

bool GetMenuValueBool(std::string name, std::string var)
{

    return false;
}
double GetMenuValueDouble(std::string name, std::string var)
{

    return 0.0;
}
std::string GetMenuValueString(std::string name, std::string var)
{
    return "";
}
void RegisterUIToScriptEngine(ScriptEngine *engine)
{
    //engine->RegisterGlobalFunction();
    int r = engine->RegisterGlobalFunction("uint64 ShowFile(const string &in layername,const string &in filepath)", asFUNCTION( AddFileLayer), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("uint64 ShowMap(const string &in layername,const Map &in map)", asFUNCTIONPR( AddOrUpdateMapLayer,(std::string&,GeoMapf*),size_t), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("void SetMapRegion(Region extent)", asFUNCTION( SetMapRegion), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("void SetMapCRS(GeoProjection  &in p)", asFUNCTION( SetMapCRS), asCALL_CDECL); assert(r >= 0);

    r =engine->RegisterGlobalFunction("bool AddMenu(string name, string string_templat)", asFUNCTION( MenuCreate), asCALL_CDECL); assert(r >= 0);

    //the map, the panels, the runs and the simulations of the interface
    RegisterUIScriptAPI(engine);

}
