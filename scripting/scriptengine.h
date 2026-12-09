#ifndef SCRIPTENGINE_H
#define SCRIPTENGINE_H


#if FF_HAS_SCRIPT


#include "../external/angelscript/angelscript.h"
#include <vector>
#include <string>
#include "../common/defines.h"
#include <unordered_map>
#include "iostream"
#include "../external/angelscript/as_scriptengine.h"
#include "fhscriptcall.h"

// Base class for all functions so that we can store all functions
// in a single container.
struct ASSTDFunction {
  virtual ~ASSTDFunction() { }
};

// Derived class template for functions with a particular signature.
template<typename R, typename... Args>
struct ASSTDBasicFunction : ASSTDFunction {
  std::function<R(Args...)> function;
  ASSTDBasicFunction(std::function<R(Args...)> function) : function(function) { }
};


typedef struct ScriptFunctionInfo
{
    bool is_basetypeoperator = false;
    std::string basetypeoperatorname;
    std::string basetypeoperatorparametertype;
    std::string basetypeoperatorreturntype;
    bool is_member = false;
    bool is_constructor = false;
    bool is_valueobjectconstructor = false;
    asITypeInfo * ObjectType = nullptr;
    std::string ObjectName = "";
    asIScriptFunction * Function;
    std::string Description;
    std::vector<std::string> ParameterTypes;
    std::vector<std::string> Parameters;
    std::vector<std::string> ParameterDescription;
    std::string ReturnName;
    std::string ReturnDescription;

} ScriptFunctionInfo;

//===============================================
//Our custom script engine class,
//mostly just aws portible as the angelscript engine
//with some needed utilities for our purposes
//we pass through all the relevant functions
//except we do our own error handling internally
//furthermore, we keep track of all the functions
//so we can later use them in the toolbox
//================================================
class ScriptEngine : public asCScriptEngine
{

private:
    //asIScriptEngine * this = nullptr;

    std::vector<ASSTDFunction*> m_ASSTDFuncs;

    std::unordered_map<std::string, int> m_DescriptionMap;

    //function descriptions
    std::vector<std::string> m_FunctionNames;
    std::vector<std::string> m_FunctionDescriptions;
    std::vector<std::string> m_ReturnNames;
    std::vector<std::string> m_ReturnDescriptions;
    std::vector<std::vector<std::string>> m_ParameterTypes;
    std::vector<std::vector<std::string>> m_ParameterNames;
    std::vector<std::vector<std::string>> m_ParameterDescriptions;

    std::unordered_map<std::string,std::string> m_Operators;
    std::unordered_map<std::string,std::string> m_OperatorNames;
public:

    ScriptEngine();
    ~ScriptEngine();
public:

    //////////////////
    ///this is specific functionality for our scripting needs
    //////////////////


    void RegisterFunctionDescriptions(std::vector<std::string> file);

    void RegisterBaseTypeDebugFunctions();

    inline std::string GetUITypeName(int in_typeid)
    {
        if(in_typeid == asTYPEID_VOID)
        {
            return "";
        }
        //The type id for void.

        if(in_typeid == asTYPEID_BOOL)
        {
            return "bool";
        }
        //The type id for bool.

        if(in_typeid == asTYPEID_INT8)
        {
            return "int";
        }
        //The type id for int8.

        if(in_typeid == asTYPEID_INT16)
        {
            return "int";
        }
        //The type id for int16.

        if(in_typeid == asTYPEID_INT32)
        {
            return "int";
        }
        //The type id for int.

        if(in_typeid == asTYPEID_INT64)
        {
            return "int";
        }
        //The type id for int64.

        if(in_typeid == asTYPEID_UINT8)
        {
            return "int";
        }
        //The type id for size_t8.

        if(in_typeid == asTYPEID_UINT16)
        {
            return "int";
        }
        //The type id for size_t16.

        if(in_typeid == asTYPEID_UINT32)
        {
            return "int";
        }
        //The type id for size_t.

        if(in_typeid == asTYPEID_UINT64)
        {
            return "int";
        }
        //The type id for size_t64.

        if(in_typeid == asTYPEID_FLOAT)
        {
            return "float";
        }
        //The type id for float.

        if(in_typeid == asTYPEID_DOUBLE)
        {
            return "double";
        }

        asITypeInfo * ti = GetTypeInfoById(in_typeid);
        std::string type;
        if(ti != nullptr)
        {
            type += ti->GetName();
        }

        if(type == "Map")
        {

            return "Map";
        }

        if(type == "GeoProjection")
        {

            return "GeoProjection";
        }


        if(type == "Shapes")
        {

            return "Shapes";
        }

        if(type == "Table")
        {

            return "Table";
        }

        if(type == "PointCloud")
        {

            return "PointCloud";
        }

        if(type == "array<Map>")
        {

            return "MapArray";
        }

        if(type == "BoundingBox")
        {

            return "BoundingBox";
        }

        if(type == "Point")
        {

            return "BoundingBox";
        }


        if(type == "string")
        {
            return "string";
        }
        return type;

    }

    inline std::string GetTypeNameFromUIName(std::string name)
    {
        std::string type;

        if(name == "Map")
        {
            return "Map";
        }else if(name == "GeoProjection")
        {
            return "GeoProjection";
        }else if(name == "Point")
        {
            return "Point";
        }else if(name == "Shapes")
        {
            return "Shapes";
        }else if(name == "Table")
        {
            return "Table";
        }else if(name == "PointCloud")
        {
            return "PointCloud";
        }else if(name == "MapArray")
        {
            return "array<Map>";
        }else if(name == "BoundingBox")
        {
            return "BoundingBox";
        }else if(name == "bool")
        {
            return "bool";
        }else if(name == "double")
        {
            return "double";
        }else if(name == "float")
        {
            return "float";
        }else if(name == "int")
        {
            return "int";
        }else if(name == "string")
        {
            return "string";
        }
        return type;
    }


    inline std::string GetTypeName(int in_typeid)
    {

        asITypeInfo * ti = GetTypeInfoById(in_typeid);
        std::string type;
        if(ti != nullptr)
        {
            type += ti->GetName();
        }else
        {
            type += GetBaseCodeTypeName(in_typeid);
        }

        return type;
    }

    inline std::string GetBaseTypeName(int in_typeid)
    {
        if(in_typeid == asTYPEID_VOID)
        {
            return "void";
        }
        //The type id for void.

        if(in_typeid == asTYPEID_BOOL)
        {
            return "bool";
        }
        //The type id for bool.

        if(in_typeid == asTYPEID_INT8)
        {
            return "integer (8)";
        }
        //The type id for int8.

        if(in_typeid == asTYPEID_INT16)
        {
            return "integer (16)";
        }
        //The type id for int16.

        if(in_typeid == asTYPEID_INT32)
        {
            return "integer (32)";
        }
        //The type id for int.

        if(in_typeid == asTYPEID_INT64)
        {
            return "integer (64)";
        }
        //The type id for int64.

        if(in_typeid == asTYPEID_UINT8)
        {
            return "unsigned integer (8)";
        }
        //The type id for size_t8.

        if(in_typeid == asTYPEID_UINT16)
        {
            return "unsigned integer (16)";
        }
        //The type id for size_t16.

        if(in_typeid == asTYPEID_UINT32)
        {
            return "unsigned integer (32)";
        }
        //The type id for size_t.

        if(in_typeid == asTYPEID_UINT64)
        {
            return "unsigned integer (64)";
        }
        //The type id for size_t64.

        if(in_typeid == asTYPEID_FLOAT)
        {
            return "float (32)";
        }
        //The type id for float.

        if(in_typeid == asTYPEID_DOUBLE)
        {
            return "double (64)";
        }
        //The type id for double.

        return "void";

    }

    inline std::string GetBaseCodeTypeName(int in_typeid)
    {
        if(in_typeid == asTYPEID_VOID)
        {
            return "void";
        }
        //The type id for void.

        if(in_typeid == asTYPEID_BOOL)
        {
            return "bool";
        }
        //The type id for bool.

        if(in_typeid == asTYPEID_INT8)
        {
            return "int";
        }
        //The type id for int8.

        if(in_typeid == asTYPEID_INT16)
        {
            return "int";
        }
        //The type id for int16.

        if(in_typeid == asTYPEID_INT32)
        {
            return "int";
        }
        //The type id for int.

        if(in_typeid == asTYPEID_INT64)
        {
            return "int";
        }
        //The type id for int64.

        if(in_typeid == asTYPEID_UINT8)
        {
            return "size_t";
        }
        //The type id for size_t8.

        if(in_typeid == asTYPEID_UINT16)
        {
            return "size_t";
        }
        //The type id for size_t16.

        if(in_typeid == asTYPEID_UINT32)
        {
            return "size_t";
        }
        //The type id for size_t.

        if(in_typeid == asTYPEID_UINT64)
        {
            return "size_t";
        }
        //The type id for size_t64.

        if(in_typeid == asTYPEID_FLOAT)
        {
            return "float";
        }
        //The type id for float.

        if(in_typeid == asTYPEID_DOUBLE)
        {
            return "double";
        }
        //The type id for double.

        return "void";

    }

    inline std::vector<std::string> GetNumberUnaryOperators()
    {
        std::vector<std::string> s;
        s.push_back("opNeg");
        return s;
    }

    inline std::vector<std::string> GetBoolUnaryOperators()
    {
        std::vector<std::string> s;

        s.push_back("opCom");

        return s;
    }

    inline std::vector<std::string> GetNumberBinaryOperators()
    {
        std::vector<std::string> s;

        s.push_back("opAdd");
        s.push_back("opSub");
        s.push_back("opMul");
        s.push_back("opDiv");
        s.push_back("opMod");
        s.push_back("opPow");

        return s;
    }

    inline std::vector<std::string> GetNumberCompareOperators()
    {
        std::vector<std::string> s;

        s.push_back("opCmp");
        s.push_back("opCmp2");
        s.push_back("opCmp3");
        s.push_back("opCmp4");
        s.push_back("opEquals");
        s.push_back("opEqualsnot");
        return s;
    }

    inline std::vector<std::string> GetBoolBinaryOperators()
    {
        std::vector<std::string> s;
        s.push_back("opAnd");
        s.push_back("opXor");
        s.push_back("opOr");
        s.push_back("opEquals");
        s.push_back("opEqualsnot");
        return s;
    }
    inline bool GetOperatorIsReverseFromMemberFunctionName(std::string name)
    {
        if(name.ends_with("_r"))
        {
            return true;
        }else {
            return false;
        }
    }
    inline std::string GetOperatorFromMemberFunctionName(std::string name)
    {

        if(m_Operators.contains(name))
        {
            return m_Operators[name];
        }else {

            return std::string();
        }

    }

    inline std::string GetOperatorNameFromMemberFunctionName(std::string name)
    {

        if(m_OperatorNames.contains(name))
        {
            return m_OperatorNames[name];
        }else {

            return std::string();
        }

    }

    ////Get the information on the currently registered stuff
    inline std::vector<std::string> GetGlobalFunctionStringList()
    {
        std::vector<std::string> ret;
        for( int n = 0; n < (asUINT)this->GetGlobalFunctionCount(); n++ )
        {
            asIScriptFunction *func = this->GetGlobalFunctionByIndex(n);

            // Skip the functions that start with _ as these are not meant to be called explicitly by the user
            if( func->GetName()[0] != '_' )
            {
                ret.push_back(std::string(" ")+func->GetDeclaration());
            }

        }

        return ret;
    }

    inline std::vector<ScriptFunctionInfo> GetConstructorFunctionList()
    {
        std::vector<ScriptFunctionInfo> ret;

        size_t count = GetObjectTypeCount();
        for(size_t i = 0; i < count; i++)
        {
            asITypeInfo * ti = GetObjectTypeByIndex(i);
            std::string name = std::string(ti->GetName());
            for(size_t j = 0; j < ti->GetFactoryCount(); j++)
            {
                ScriptFunctionInfo fi;
                asIScriptFunction *func = ti->GetFactoryByIndex(j);
                fi.Function = func;
                fi.is_member = false;
                fi.is_constructor = true;
                fi.ObjectName = name;
                fi.ObjectType = ti;

                ret.push_back(fi);
            }
            for(size_t j = 0; j < ti->GetBehaviourCount(); j++)
            {

                ScriptFunctionInfo fi;
                asEBehaviours b;
                asIScriptFunction *func = ti->GetBehaviourByIndex(j,&b);
                if(b == asBEHAVE_CONSTRUCT)
                {
                    fi.Function = func;
                    fi.is_member = false;
                    fi.is_constructor = true;
                    fi.is_valueobjectconstructor = true;
                    fi.ObjectName = name;
                    fi.ObjectType = ti;

                    ret.push_back(fi);
                }

            }
        }

        return ret;
    }

    inline std::vector<std::string> GetObjectNameList()
    {
        std::vector<std::string> ret;

        size_t count = GetObjectTypeCount();
        for(size_t i = 0; i < count; i++)
        {
            asITypeInfo * ti = GetObjectTypeByIndex(i);
            std::string name = std::string(ti->GetName());
            ret.push_back(name);
        }
        return ret;
    }

    inline std::vector<ScriptFunctionInfo> GetMemberFunctionList()
    {
        std::vector<ScriptFunctionInfo> ret;

        size_t count = GetObjectTypeCount();
        for(size_t i = 0; i < count; i++)
        {
            asITypeInfo * ti = GetObjectTypeByIndex(i);
            std::string name = std::string(ti->GetName());
            for(size_t j = 0; j < ti->GetMethodCount(); j++)
            {
                ScriptFunctionInfo fi;
                asIScriptFunction *func = ti->GetMethodByIndex(j);
                fi.Function = func;
                fi.is_member = true;
                fi.ObjectName = name;
                fi.ObjectType = ti;

                ret.push_back(fi);
            }
        }

        return ret;
    }

    std::vector<ScriptFunctionInfo> GetGlobalFunctionList();


    inline std::vector<std::string> GetTypeList()
    {

        std::vector<std::string> ret;

        return ret;
    }

    inline std::vector<std::string> GetTypeMethodList(std::string type)
    {
        std::vector<std::string> ret;

        return ret;
    }


    std::vector<std::pair<int,std::function<std::string(void*)>>> m_Functions_DebugText;
    std::vector<std::pair<int,std::pair<std::string,std::function<void(void*)>>>> m_Functions_DebugAction;
    std::vector<std::pair<int,std::function<void(void*)>>> m_Functions_DebugReplace;
    std::vector<std::pair<int,std::function<std::vector<int>(void*)>>> m_Functions_DebugListDims;
    std::vector<std::pair<int,std::function<int(void*)>>> m_Functions_DebugListType;
    std::vector<std::pair<int,std::function<void*(void*,std::vector<int>)>>> m_Functions_DebugListGet;

    template<typename A>
    inline bool int_vec_pair_containskey(A list, int key)
    {
        for(int i = 0; i < list.size(); i++)
        {
            if(list.at(i).first == key)
            {
                return true;
            }
        }

        return false;

    }
    inline void RegisterTypeDebugTextConversion(int typeId, std::function<std::string(void*)> convertf)
    {
        m_Functions_DebugText.push_back(std::pair<int,std::function<std::string(void*)>>(typeId,convertf));
    }
    inline void RegisterTypeDebugAction(int typeId, std::string action, std::function<void(void*)> actionf)
    {
        m_Functions_DebugAction.push_back(std::pair<int, std::pair<std::string,std::function<void(void*)>>>(typeId,std::pair<std::string,std::function<void(void*)>>(std::string(action),std::move(actionf))));
    }
    inline void RegisterTypeDebugReplace(int typeId, std::function<void* (void*)> replacef)
    {
        m_Functions_DebugReplace.push_back(std::pair<int,std::function<void*(void*)>>(typeId,replacef));
    }
    inline void RegisterTypeDebugList(int typeId, std::function<std::vector<int>(void*)> dimsf, std::function<int(void*)> typef,std::function<void*(void*,std::vector<int>)> getf)
    {
        m_Functions_DebugListDims.push_back(std::pair<int,std::function<std::vector<int>(void*)>>(typeId,dimsf));
        m_Functions_DebugListType.push_back(std::pair<int,std::function<int(void*)>>(typeId,typef));
        m_Functions_DebugListGet.push_back(std::pair<int,std::function<void*(void*,std::vector<int>)>>(typeId,getf));
    }

    inline std::vector<std::pair<std::string,std::function<void(void*)>>> GetTypeDebugActions(int typeId)
    {
        std::vector<std::pair<std::string,std::function<void(void*)>>> ret;

        for(int i = 0; i < m_Functions_DebugAction.size(); i++)
        {
            if(m_Functions_DebugAction.at(i).first == typeId)
            {
                ret.push_back(m_Functions_DebugAction.at(i).second);
            }
        }
        return ret;
    }

    inline bool GetTypeIsDebugList(int typeId)
    {
        return int_vec_pair_containskey(m_Functions_DebugListDims,typeId);
    }

    inline std::vector<int> GetTypeDebugListDims(int typeId, void * var)
    {
        for(int i = 0; i < m_Functions_DebugListDims.size(); i++)
        {
            if(m_Functions_DebugListDims.at(i).first == typeId)
            {
                return m_Functions_DebugListDims.at(i).second(var);
            }
        }

        return {0};

    }

    inline void* GetTypeDebugListGet(int typeId, void * var, std::vector<int> n)
    {

        for(int i = 0; i < m_Functions_DebugListGet.size(); i++)
        {
            if(m_Functions_DebugListGet.at(i).first == typeId)
            {
                return m_Functions_DebugListGet.at(i).second(var,n);
            }
        }

        return nullptr;

    }

    inline int GetTypeDebugListType(int typeId, void * var)
    {
        for(int i = 0; i < m_Functions_DebugListType.size(); i++)
        {
            if(m_Functions_DebugListType.at(i).first == typeId)
            {
                return m_Functions_DebugListType.at(i).second(var);
            }
        }

        return 0;
    }


    inline std::vector<std::string> GetTypeDebugActionNames(int typeId)
    {
        std::vector<std::string> ret;

        for(int i = 0; i < m_Functions_DebugAction.size(); i++)
        {
            if(m_Functions_DebugAction.at(i).first == typeId)
            {
                ret.push_back(m_Functions_DebugAction.at(i).second.first);
            }
        }

        return ret;
    }

    inline std::string GetTypeDebugValue(int typeId, void * var)
    {
        for(int i = 0; i < m_Functions_DebugText.size(); i++)
        {
            if(m_Functions_DebugText.at(i).first == typeId)
            {
                return m_Functions_DebugText.at(i).second(var);
            }
        }

        return "{...}";
    }

    inline bool GetTypeDebugAction(int typeId, void * var, std::string action)
    {
        for(int i = 0; i < m_Functions_DebugAction.size(); i++)
        {
            if(m_Functions_DebugAction.at(i).first == typeId)
            {
                if(m_Functions_DebugAction.at(i).second.first == action)
                {
                    m_Functions_DebugAction.at(i).second.second(var);
                    return true;
                }
            }
        }

        return false;

    }



    template<typename R, typename... Args>
    inline int RegisterGlobalSTDFunction(const char *declaration, std::function<R(Args...)> funcPointer)
    {
         ASSTDBasicFunction<R,Args...> *f = new ASSTDBasicFunction<R,Args...>(funcPointer);
         m_ASSTDFuncs.push_back(f);
         int r =this->RegisterGlobalFunction(declaration, FH_SCRIPT_METHOD_ASGLOBAL(decltype(funcPointer), operator()), &f->function);
         if(r < 0)
         {
             FF_DEBUG("Error in registering global function: " + std::string(declaration));
         }
         return r;


    }


    template<typename R, typename... Args>
    inline int RegisterGlobalSTDFunction(const char *declaration, std::function<R(Args...)> funcPointer, asDWORD callConv)
    {
         ASSTDBasicFunction<R,Args...> *f = new ASSTDBasicFunction<R,Args...>(funcPointer);
         m_ASSTDFuncs.push_back(f);
         int r =this->RegisterGlobalFunction(declaration, FH_SCRIPT_METHOD_ASGLOBAL(decltype(funcPointer), operator()), &f->function);
         if(r < 0)
         {
             FF_DEBUG("Error in registering global function: " + std::string(declaration));
         }
         return r;


    }

    template<typename R, typename... Args>
    inline  int            RegisterObjectSTDMethod(const char *obj, const char *declaration, std::function<R(Args...)> funcPointer)
    {
        ASSTDBasicFunction<R,Args...> *f = new ASSTDBasicFunction<R,Args...>(funcPointer);
        m_ASSTDFuncs.push_back(f);
        //(not used: the std::function is not the object of the method, so this is not portable; generic it is refused)
#if FH_SCRIPT_GENERIC_CALLS
        (void)(f);
        int r = asNOT_SUPPORTED;
#else
        int r = this->RegisterObjectMethod(obj,declaration, asMETHOD(decltype(funcPointer), operator()),  asCALL_CDECL_OBJFIRST); // fhscriptcall: native only
#endif
        if( r < 0)
        {
            FF_DEBUG("Error in registering object method: " + std::string(obj) + " " + std::string(declaration));
        }
        return r;
    }



/*
    //////////////////
    ///this is the normal engine functionality
    //////////////////
    ///

    // Memory management
    inline int AddRef() const { return this->AddRef();}
    inline int Release() const { return this->Release();}
    inline int ShutDownAndRelease(){ return this->ShutDownAndRelease();}

    // Engine properties
    inline  int     SetEngineProperty(asEEngineProp property, asPWORD value){ return this->SetEngineProperty(property, value);}
    inline  asPWORD GetEngineProperty(asEEngineProp property)const { return this->GetEngineProperty(property);}

    // Compiler messages
    inline  int SetMessageCallback(const asSFuncPtr &callback, void *obj, asDWORD callConv){ return this->SetMessageCallback(callback, obj, callConv);}
    inline  int ClearMessageCallback(){ return this->ClearMessageCallback();}
    inline  int WriteMessage(const char *section, int row, int col, asEMsgType type, const char *message){ return this->WriteMessage(section, row, col, type, message);}

    // JIT Compiler
    inline  int SetJITCompiler(asIJITCompiler *compiler){ return asCScriptEngine::SetJITCompiler(compiler);}
    inline  asIJITCompilerAbstract *GetJITCompiler() const { return this->GetJITCompiler();}




    // Global functions
    inline  int RegisterGlobalFunction(const char *declaration, const asSFuncPtr &funcPointer, asDWORD callConv, void *auxiliary = 0)
    {
        int r =this->RegisterGlobalFunction(declaration, funcPointer, callConv, auxiliary);
        if(r < 0)
        {
            FF_DEBUG("Error in registering global function: " + std::string(declaration));
        }
        return r;
    }


    inline  asUINT             GetGlobalFunctionCount() const { return this->GetGlobalFunctionCount();}
    inline  asIScriptFunction *GetGlobalFunctionByIndex(asUINT index) const { return this->GetGlobalFunctionByIndex(index);}
    inline  asIScriptFunction *GetGlobalFunctionByDecl(const char *declaration) const { return this->GetGlobalFunctionByDecl(declaration) ;}

    // Global properties
    inline  int    RegisterGlobalProperty(const char *declaration, void *pointer)
    {

        return this->RegisterGlobalProperty( declaration, pointer);
    }
    inline  asUINT GetGlobalPropertyCount() const { return this->GetGlobalPropertyCount();}
    inline  int    GetGlobalPropertyByIndex(asUINT index, const char **name, const char **nameSpace = 0, int *typeId = 0, bool *isConst = 0, const char **configGroup = 0, void **pointer = 0, asDWORD *accessMask = 0) const { return this->GetGlobalPropertyByIndex(index, name, nameSpace , typeId , isConst, configGroup, pointer, accessMask) ;}
    inline  int    GetGlobalPropertyIndexByName(const char *name) const { return this->GetGlobalPropertyIndexByName(name);}
    inline  int    GetGlobalPropertyIndexByDecl(const char *decl) const { return this->GetGlobalPropertyIndexByDecl(decl);}

    // Object types
    inline  int            RegisterObjectType(const char *obj, int byteSize, asDWORD flags)
    {
        int r =  this->RegisterObjectType(obj,byteSize,flags);
        if(r < 0)
        {
            FF_DEBUG("Error in registering object type: " + std::string(obj));
        }
        return r;
    }
    inline  int            RegisterObjectProperty(const char *obj, const char *declaration, int byteOffset, int compositeOffset = 0, bool isCompositeIndirect = false) { return this->RegisterObjectProperty(obj,declaration, byteOffset,compositeOffset,isCompositeIndirect);}
    inline  int            RegisterObjectMethod(const char *obj, const char *declaration, const asSFuncPtr &funcPointer, asDWORD callConv, void *auxiliary = 0, int compositeOffset = 0, bool isCompositeIndirect = false)
    {
        int r = this->RegisterObjectMethod(obj,declaration, funcPointer,  callConv, auxiliary, compositeOffset , isCompositeIndirect);
        if( r < 0)
        {
            FF_DEBUG("Error in registering object method: " + std::string(obj) + " " + std::string(declaration));
        }
        return r;
    }
    inline  int            RegisterObjectBehaviour(const char *obj, asEBehaviours behaviour, const char *declaration, const asSFuncPtr &funcPointer, asDWORD callConv, void *auxiliary = 0, int compositeOffset = 0, bool isCompositeIndirect = false)
    {
        int r = this->RegisterObjectBehaviour(obj, behaviour, declaration,funcPointer, callConv,auxiliary , compositeOffset , isCompositeIndirect);
        if(r < 0)
        {
            FF_DEBUG("Error in registering object behavior: " + std::string(obj) + " declared as: " + std::string(declaration));
        }
        return r;
    }
    inline  int            RegisterInterface(const char *name) { return this->RegisterInterface(name);}
    inline  int            RegisterInterfaceMethod(const char *intf, const char *declaration) { return this->RegisterInterfaceMethod(intf, declaration);}
    inline  asUINT         GetObjectTypeCount() const { return this->GetObjectTypeCount();}
    inline  asITypeInfo   *GetObjectTypeByIndex(asUINT index) const { return this->GetObjectTypeByIndex(index);}

    // String factory
    inline  int RegisterStringFactory(const char *datatype, asIStringFactory *factory) { return this->RegisterStringFactory(datatype, factory);}
    inline  int GetStringFactoryReturnTypeId(asDWORD *flags = 0) const { return this->GetStringFactoryReturnTypeId(flags = 0);}

    // Default array type
    inline  int RegisterDefaultArrayType(const char *type) { return this->RegisterDefaultArrayType(type);}
    inline  int GetDefaultArrayTypeId() const { return this->GetDefaultArrayTypeId();}

    // Enums
    inline  int          RegisterEnum(const char *type) { return this->RegisterEnum(type);}
    inline  int          RegisterEnumValue(const char *type, const char *name, int value) { return this->RegisterEnumValue(type,name, value);}
    inline  asUINT       GetEnumCount() const { return this->GetEnumCount();}
    inline  asITypeInfo *GetEnumByIndex(asUINT index) const { return this->GetEnumByIndex(index);}

    // Funcdefs
    inline  int          RegisterFuncdef(const char *decl)
    {
        int r = this->RegisterFuncdef(decl);
        if(r < 0)
        {
            FF_DEBUG("Error in registering function type definition declared as: " + std::string(decl));
        }
        return r;
    }
    inline  asUINT       GetFuncdefCount() const { return this->GetFuncdefCount();}
    inline  asITypeInfo *GetFuncdefByIndex(asUINT index) const { return this->GetFuncdefByIndex(index);}

    // Typedefs
    inline  int          RegisterTypedef(const char *type, const char *decl) {
        int r = this->RegisterTypedef(type, decl) ;
       if(r < 0)
       {
           FF_DEBUG("Error in registering typedef: " + std::string(type) + " declared as: " + std::string(decl));
       }
     return r;}
    inline  asUINT       GetTypedefCount() const { return this->GetTypedefCount();}
    inline  asITypeInfo *GetTypedefByIndex(asUINT index) const { return this->GetTypedefByIndex(index);}

    // Configuration groups
    inline  int         BeginConfigGroup(const char *groupName) { return this->BeginConfigGroup(groupName);}
    inline  int         EndConfigGroup() { return this->EndConfigGroup();}
    inline  int         RemoveConfigGroup(const char *groupName) { return this->RemoveConfigGroup(groupName);}
    inline  asDWORD     SetDefaultAccessMask(asDWORD defaultMask) { return this->SetDefaultAccessMask(defaultMask);}
    inline  int         SetDefaultNamespace(const char *nameSpace) { return this->SetDefaultNamespace(nameSpace);}
    inline  const char *GetDefaultNamespace() const { return this->GetDefaultNamespace();}

    // Script modules
    inline  asIScriptModule *GetModule(const char *module, asEGMFlags flag = asGM_ONLY_IF_EXISTS) { return this->GetModule(module, flag);}
    inline  int              DiscardModule(const char *module) { return this->DiscardModule(module);}
    inline  asUINT           GetModuleCount() const { return this->GetModuleCount();}
    inline  asIScriptModule *GetModuleByIndex(asUINT index) const { return this->GetModuleByIndex(index);}

    // Script functions
    inline  asIScriptFunction *GetFunctionById(int funcId) const { return this->GetFunctionById(funcId);}

    // Type identification
    inline  int            GetTypeIdByDecl(const char *decl) const { return this->GetTypeIdByDecl(decl);}
    inline  const char    *GetTypeDeclaration(int typeId, bool includeNamespace = false) const { return this->GetTypeDeclaration(typeId, includeNamespace);}
    inline  int            GetSizeOfPrimitiveType(int typeId) const { return this->GetSizeOfPrimitiveType(typeId);}
    inline  asITypeInfo   *GetTypeInfoById(int typeId) const { return this->GetTypeInfoById(typeId);}
    inline  asITypeInfo   *GetTypeInfoByName(const char *name) const { return this->GetTypeInfoByName(name) ;}
    inline  asITypeInfo   *GetTypeInfoByDecl(const char *decl) const { return this->GetTypeInfoByDecl(decl);}

    // Script execution
    inline  asIScriptContext      *CreateContext() { return this->CreateContext();}
    inline  void                  *CreateScriptObject(const asITypeInfo *type) { return this->CreateScriptObject(type);}
    inline  void                  *CreateScriptObjectCopy(void *obj, const asITypeInfo *type) { return this->CreateScriptObjectCopy(obj, type);}
    inline  void                  *CreateUninitializedScriptObject(const asITypeInfo *type) { return this->CreateUninitializedScriptObject(type);}
    inline  asIScriptFunction     *CreateDelegate(asIScriptFunction *func, void *obj) { return this->CreateDelegate(func, obj);}
    inline  int                    AssignScriptObject(void *dstObj, void *srcObj, const asITypeInfo *type) { return this->AssignScriptObject(dstObj, srcObj, type);}
    inline  void                   ReleaseScriptObject(void *obj, const asITypeInfo *type) { return this->ReleaseScriptObject(obj, type);}
    inline  void                   AddRefScriptObject(void *obj, const asITypeInfo *type) { return this->AddRefScriptObject(obj, type);}
    inline  int                    RefCastObject(void *obj, asITypeInfo *fromType, asITypeInfo *toType, void **newPtr, bool useOnlyImplicitCast = false) { return this->RefCastObject(obj, fromType, toType,newPtr,useOnlyImplicitCast);}
    inline  asILockableSharedBool *GetWeakRefFlagOfScriptObject(void *obj, const asITypeInfo *type) const { return this->GetWeakRefFlagOfScriptObject(obj, type);}

    // Context pooling
    inline  asIScriptContext      *RequestContext() { return this->RequestContext();}
    inline  void                   ReturnContext(asIScriptContext *ctx) { return this->ReturnContext(ctx);}
    inline  int                    SetContextCallbacks(asREQUESTCONTEXTFUNC_t requestCtx, asRETURNCONTEXTFUNC_t returnCtx, void *param = 0) { return this->SetContextCallbacks(requestCtx, returnCtx, param);}

    // String interpretation
    inline  asETokenClass ParseToken(const char *string, size_t stringLength = 0, asUINT *tokenLength = 0) const { return this->ParseToken(string, stringLength, tokenLength);}

    // Garbage collection
    inline  int  GarbageCollect(asDWORD flags = asGC_FULL_CYCLE, asUINT numIterations = 1) { return this->GarbageCollect(flags, numIterations);}
    inline  void GetGCStatistics(asUINT *currentSize, asUINT *totalDestroyed = 0, asUINT *totalDetected = 0, asUINT *newObjects = 0, asUINT *totalNewDestroyed = 0) const { return this->GetGCStatistics(currentSize,totalDestroyed , totalDetected ,newObjects, totalNewDestroyed);}
    inline  int  NotifyGarbageCollectorOfNewObject(void *obj, asITypeInfo *type) { return this->NotifyGarbageCollectorOfNewObject(obj, type);}
    inline  int  GetObjectInGC(asUINT idx, asUINT *seqNbr = 0, void **obj = 0, asITypeInfo **type = 0) { return this->GetObjectInGC(idx,seqNbr, obj,type);}
    inline  void GCEnumCallback(void *reference) { return this->GCEnumCallback(reference);}
    inline  void ForwardGCEnumReferences(void *ref, asITypeInfo *type) { return this->ForwardGCEnumReferences(ref, type);}
    inline  void ForwardGCReleaseReferences(void *ref, asITypeInfo *type) { return this->ForwardGCReleaseReferences(ref, type);}
    inline  void SetCircularRefDetectedCallback(asCIRCULARREFFUNC_t callback, void *param = 0) { return this->SetCircularRefDetectedCallback(callback,param );}

    // User data
    inline  void *SetUserData(void *data, asPWORD type = 0) { return this->SetUserData(data, type);}
    inline  void *GetUserData(asPWORD type = 0) const { return this->GetUserData(type);}
    inline  void  SetEngineUserDataCleanupCallback(asCLEANENGINEFUNC_t callback, asPWORD type = 0) { return this->SetEngineUserDataCleanupCallback(callback,type);}
    inline  void  SetModuleUserDataCleanupCallback(asCLEANMODULEFUNC_t callback, asPWORD type = 0) { return this->SetModuleUserDataCleanupCallback(callback,type );}
    inline  void  SetContextUserDataCleanupCallback(asCLEANCONTEXTFUNC_t callback, asPWORD type = 0) { return this->SetContextUserDataCleanupCallback(callback,type) ;}
    inline  void  SetFunctionUserDataCleanupCallback(asCLEANFUNCTIONFUNC_t callback, asPWORD type = 0) { return this->SetFunctionUserDataCleanupCallback(callback, type);}
    inline  void  SetTypeInfoUserDataCleanupCallback(asCLEANTYPEINFOFUNC_t callback, asPWORD type = 0) { return this->SetTypeInfoUserDataCleanupCallback(callback, type);}
    inline  void  SetScriptObjectUserDataCleanupCallback(asCLEANSCRIPTOBJECTFUNC_t callback, asPWORD type = 0) { return this->SetScriptObjectUserDataCleanupCallback(callback, type);}

    // Exception handling
    inline  int SetTranslateAppExceptionCallback(asSFuncPtr callback, void *param, int callConv) { return this->SetTranslateAppExceptionCallback(callback, param,  callConv);}
*/
};

#endif

#endif // SCRIPTENGINE_H
