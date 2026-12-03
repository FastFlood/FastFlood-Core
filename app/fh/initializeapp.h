#ifndef INITIALIZEAPP_H
#define INITIALIZEAPP_H

#include "../common/defines.h"

#ifdef FF_HAS_VISUAL

#include "graphicsmanager.h"
#include "windowmanager.h"
#include "app.h"
#include <memory>
#include <thread>

#include <chrono>
#include <thread>
#include <iostream>
#include <mutex>
#include "graphicsresourcemanager.h"
#include "scriptmanager.h"

#include "glbuiscript.h"
#include "hazardmodels.h"
#include "../../util/session.h"
#include "../../io/datasetio.h"
#if FF_HAS_MODEL
#include "../../model/fullflood/fullfloodsimulation.h"
#endif

inline int InitializeApp()
{
    //data types, hazard models and simulations, available in the toolbox and the scripting language
    RegisterDefaultDataTypes();
    RegisterHazardModelTools();
#if FF_HAS_MODEL
    RegisterFullFloodSimulation();
#endif

    g_App = Ref<FFApp>(new FFApp());

    RegisterUIToScriptEngine(GetorInitGlobalScriptEngine().get());
    //yes this is dangerous,
    //but the g_App shared ptr will be valid for the entire lifetime of the code
    g_EventDispatcher = g_App.Get();

    if(!g_App->IsInitialized())
    {
        return -1;
    }
    return 0;

}

inline int MainAppLoop()
{


    if(g_App)
    {
        g_App->MainLoop();
    }

    return 0;

}

inline bool CloseAndJoinAppOnUserQuit()
{
    if(g_App)
    {
        g_App->AwaitUserQuit();
    }

    return true;
}



#endif //FF_HAS_VISUAL
#endif // INITIALIZEAPP_H
