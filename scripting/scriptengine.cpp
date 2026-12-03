
#if FF_HAS_SCRIPT


#include "scriptengine.h"
#include <cstdlib>
// the JIT compiler of BlindMind Studios (external/angelscript/as_jit.cpp; x86 and x86-64 only), for testing: cmake
// -DFH_SCRIPT_JIT=ON, and the variable FH_SCRIPT_JIT=0 turns it off when the program runs
#if defined(FH_SCRIPT_JIT) && FH_SCRIPT_JIT && (defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86))
#define FH_SCRIPT_JIT_ACTIVE 1
#include "../external/angelscript/as_jit.h"
#endif
#include "../util/stringutil.h"


ScriptEngine::ScriptEngine()
{
    this->SetUserData(this,0);
#ifdef FH_SCRIPT_JIT_ACTIVE
    {
        const char * e = std::getenv("FH_SCRIPT_JIT");
        if(!(e && std::string(e) == "0"))
        {
            asCScriptEngine::SetEngineProperty(asEP_INCLUDE_JIT_INSTRUCTIONS,true);
            asCScriptEngine::SetJITCompiler(new asCJITCompiler(0));
        }
    }
#endif

    m_FunctionDescriptions.clear();
    m_ParameterDescriptions.clear();
    m_ReturnDescriptions.clear();
    m_FunctionNames.clear();
    m_ParameterNames.clear();
    m_ReturnNames.clear();

    m_Operators["opAdd"] = "+";
    m_Operators["opSub"] = "-";
    m_Operators["opMul"] = "*";
    m_Operators["opDiv"] = "/";
    m_Operators["opMod"] = "%";
    m_Operators["opPow"] = "**";
    m_Operators["opAnd"] = "&";
    m_Operators["opOr"] = "|";
    m_Operators["opXor"] = "^";
    m_Operators["opShl"] = "<<";
    m_Operators["opShr"] = ">>";
    m_Operators["opUShr"] = ">>>";

    m_Operators["opAdd_r"] = "+";
    m_Operators["opSub_r"] = "-";
    m_Operators["opMul_r"] = "*";
    m_Operators["opDiv_r"] = "/";
    m_Operators["opMod_r"] = "%";
    m_Operators["opPow_r"] = "**";
    m_Operators["opAnd_r"] = "&";
    m_Operators["opOr_r"] = "|";
    m_Operators["opXor_r"] = "^";
    m_Operators["opShl_r"] = "<<";
    m_Operators["opShr_r"] = ">>";
    m_Operators["opUShr_r"] = ">>>";

    m_Operators["opCmp"] = "<";
    m_Operators["opCmp2"] = ">";
    m_Operators["opCmp3"] = "<=";
    m_Operators["opCmp4"] = ">=";

    m_Operators["opNeg"] = "-";
    m_Operators["opCom"] = "~";
    m_Operators["opEquals"] = "==";
    m_Operators["opEqualsnot"] = "!=";
    m_Operators["opLt"] = "<";
    m_Operators["opLe"] = "<=";
    m_Operators["opGt"] = ">";
    m_Operators["opGe"] = ">=";
    m_Operators["opEq"] = "==";
    m_Operators["opNe"] = "!=";
    m_Operators["opNot"] = "!";
    m_Operators["opLt_r"] = "<";
    m_Operators["opLe_r"] = "<=";
    m_Operators["opGt_r"] = ">";
    m_Operators["opGe_r"] = ">=";
    m_Operators["opEq_r"] = "==";
    m_Operators["opNe_r"] = "!=";

    m_OperatorNames["opAdd"] = "Add";
    m_OperatorNames["opSub"] = "Subtract";
    m_OperatorNames["opMul"] = "Multiply";
    m_OperatorNames["opDiv"] = "Divide";
    m_OperatorNames["opMod"] = "Modulus";
    m_OperatorNames["opPow"] = "Power";
    m_OperatorNames["opAnd"] = "AND";
    m_OperatorNames["opOr"] = "OR";
    m_OperatorNames["opXor"] = "XOR";
    m_OperatorNames["opShl"] = "Smaller then";
    m_OperatorNames["opShr"] = "Larger then";
    m_OperatorNames["opUShr"] = "";

    m_OperatorNames["opAdd_r"] = "Add";
    m_OperatorNames["opSub_r"] = "Subtract";
    m_OperatorNames["opMul_r"] = "Multiply";
    m_OperatorNames["opDiv_r"] = "Divide";
    m_OperatorNames["opMod_r"] = "Modulus";
    m_OperatorNames["opPow_r"] = "Power";
    m_OperatorNames["opAnd_r"] = "AND";
    m_OperatorNames["opOr_r"] = "OR";
    m_OperatorNames["opXor_r"] = "XOR";
    m_OperatorNames["opShl_r"] = "Smaller then";
    m_OperatorNames["opShr_r"] = "Bigger then";
    m_OperatorNames["opUShr_r"] = "";

    m_OperatorNames["opCmp"] = "Smaller then";
    m_OperatorNames["opCmp2"] = "Greater then";
    m_OperatorNames["opCmp3"] = "Smaller then or equal to";
    m_OperatorNames["opCmp4"] = "Greater then or equal to";

    m_OperatorNames["opNeg"] = "Negate";
    m_OperatorNames["opCom"] = "Complement";
    m_OperatorNames["opEquals"] = "Equal to";
    m_OperatorNames["opEqualsnot"] = "Not equal to";
}

ScriptEngine::~ScriptEngine()
{
    this->ShutDownAndRelease();
}


void ScriptEngine::RegisterFunctionDescriptions(std::vector<std::string> file)
{
    std::vector<std::string> empty;
    std::vector<std::string> parameternames;
    std::vector<std::string> parameterdescriptions;
    std::string s_multi;
    bool first_found = false;
    bool element_is_function = false;
    bool element_is_return = false;
    bool element_old_is_function = false;
    bool element_old_is_return = false;
    bool first_function = true;
    bool had_return = false;
    for(int i = 0;i < file.size(); i++)
    {
        std::string s = trimc(file.at(i));
        bool new_element= false;



        if(s.starts_with("#")) //new function description
        {
            std::string name = s;
            int indexofpar = s.find('(');
            if(indexofpar != -1)
            {
                name = name.substr(0,indexofpar);
                int indexofparend = s.find(')',indexofpar+1);
                if(indexofparend > indexofpar)
                {
                    std::string parameters = s.substr(indexofpar+1,indexofparend-indexofpar-1);
                    std::vector<std::string> partypes = string_split(parameters,",");
                    m_ParameterTypes.push_back(partypes);
                }else {
                    m_ParameterTypes.push_back(empty);
                }
            }else {
                m_ParameterTypes.push_back(empty);
            }

            m_FunctionNames.push_back(tail(name,name.size()-1));
            m_DescriptionMap[tail(name,name.size()-1)] =m_FunctionNames.size()-1;

            new_element = true;
            element_old_is_return = element_is_return;
            element_old_is_function = element_is_function;
            element_is_function = true;
            element_is_return = false;
            had_return = false;

        }else if(s.starts_with("@")) //new parameter description
        {
            if(s.starts_with("@return")) //new parameter description
            {
                m_ReturnNames.push_back(tail(s,s.size()-7));

                new_element = true;

                element_old_is_return = element_is_return;
                element_old_is_function = element_is_function;
                element_is_function = false;
                element_is_return = true;

                had_return = true;

                first_found = true;
            }else if(s.starts_with("@param"))
            {
                parameternames.push_back(tail(s,s.size()-7));
                new_element = true;

                element_old_is_return = element_is_return;
                element_old_is_function = element_is_function;
                element_is_function = false;
                element_is_return = false;

                first_found = true;
            }

        }else //add to current object
        {
            s_multi = s_multi + s + " ";
        }

        if(new_element || i == file.size()-1)
        {
            //if( first_found )
            {
                if(element_old_is_return)
                {
                    m_ReturnDescriptions.push_back(s_multi);
                }else if(element_old_is_function)
                {
                    m_FunctionDescriptions.push_back(s_multi);
                }else {
                    parameterdescriptions.push_back(s_multi);
                }
            }

            s_multi.clear();
        }


        if((s.starts_with("#") && !first_function)|| i == file.size()-1)
        {
            //store parameter stuff
            m_ParameterNames.push_back(parameternames);
            m_ParameterDescriptions.push_back(parameterdescriptions);

            if(!had_return)
            {
                m_ReturnNames.push_back("Void");
                m_ReturnDescriptions.push_back("Void");
            }
            parameternames.clear();
            parameterdescriptions.clear();
        }

        if((s.starts_with("#") && first_function))
        {
            first_function = false;
        }
    }
}


void ScriptEngine::RegisterBaseTypeDebugFunctions()
{

    RegisterTypeDebugTextConversion(asTYPEID_BOOL,[](void*par){return (*((bool*)par) == false) ? std::string("false"):std::string("true");});
    RegisterTypeDebugTextConversion(asTYPEID_INT8,[](void*par){return to_string<int8_t>(*((int8_t*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_INT16,[](void*par){return to_string<int16_t>(*((int16_t*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_INT32,[](void*par){return to_string<int32_t>(*((int32_t*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_INT64,[](void*par){return to_string<int64_t>(*((int64_t*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_UINT8,[](void*par){return to_string<uint8_t>(*((uint8_t*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_UINT16,[](void*par){return to_string<uint16_t>(*((uint16_t*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_UINT32,[](void*par){return to_string<uint32_t>(*((uint32_t*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_UINT64,[](void*par){return to_string<uint64_t>(*((uint64_t*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_FLOAT,[](void*par){return to_string<float>(*((float*)par));});
    RegisterTypeDebugTextConversion(asTYPEID_DOUBLE,[](void*par){return to_string<double>(*((double*)par));});



}



std::vector<ScriptFunctionInfo> ScriptEngine::GetGlobalFunctionList()
{

    std::vector<ScriptFunctionInfo> ret;
    for( int n = 0; n < (asUINT)this->GetGlobalFunctionCount(); n++ )
    {
        ScriptFunctionInfo fi;
        asIScriptFunction *func = this->GetGlobalFunctionByIndex(n);
        fi.Function = func;

        // Skip the functions that start with _ as these are not meant to be called explicitly by the user
        std::string name = func->GetName();

        if( name[0] != '_' )

        {   int index_final = -1;
            //func function description
            std::vector<int> indices;
            for(auto kv : m_DescriptionMap) {
                indices.push_back(kv.second);
            }

            for(int i = 0; i < indices.size(); i++)
            {
                bool found_exact = false;
                int index = indices.at(i);
                if(m_FunctionNames.at(index) == name)
                {
                    if(m_ParameterTypes.at(index).size() > 0)
                    {
                        bool parameters_same = true;
                        if(m_ParameterTypes.at(index).size() == func->GetParamCount())
                        {
                            for(int j = 0; j < m_ParameterTypes.at(index).size(); j++)
                            {
                                int Typeid = 0;
                                func->GetParam(j,&Typeid);
                                std::string Typename;
                                asITypeInfo * ti = GetTypeInfoById(Typeid);
                                if(ti != nullptr)
                                {
                                    Typename = std::string(ti->GetName());
                                }else
                                {
                                    Typename = GetBaseTypeName(Typeid);
                                }

                                if(!(std::ranges::equal(m_ParameterTypes.at(index).at(j),Typename, ichar_equals)))
                                {
                                    parameters_same = false;
                                    break;
                                }

                            }
                        }else {
                            parameters_same = false;
                        }


                        if(parameters_same)
                        {
                            found_exact = true;
                            index_final = index;
                        }
                    }else {
                        index_final = index;
                    }
                }
                if(found_exact == true)
                {
                    break;
                }
            }

            //if we found a function description
            if(index_final >= 0)
            {
                if(index_final < m_ParameterNames.size())
                {
                    fi.Parameters = m_ParameterNames.at(index_final);
                }
                if(index_final < m_FunctionDescriptions.size())
                {
                    fi.Description = m_FunctionDescriptions.at(index_final);
                }
                if(index_final < m_ReturnNames.size())
                {
                    fi.ReturnName = m_ReturnNames.at(index_final);
                }
                if(index_final < m_ParameterDescriptions.size())
                {
                    fi.ParameterDescription = m_ParameterDescriptions.at(index_final);
                }
                if(index_final < m_ReturnDescriptions.size())
                {
                    fi.ReturnDescription = m_ReturnDescriptions.at(index_final);
                }
                if(index_final < m_ParameterTypes.size())
                {
                    fi.ParameterTypes = m_ParameterTypes.at(index_final);
                }
            }
            //push_back function
            ret.push_back(fi);
        }
    }

    return ret;
}

#endif
