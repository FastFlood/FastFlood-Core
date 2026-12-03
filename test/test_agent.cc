// unit tests of the agent (visualization/fhagent.h): the requests in the format of each provider and the parsing of their
// answers, with tool calls and results with images (no network is needed)
#include <gtest/gtest.h>
#include "../visualization/fhagent.h"

namespace
{

std::vector<FHAgentMessage> Conversation()
{
    std::vector<FHAgentMessage> m;
    FHAgentMessage u;
    u.role = "user";
    FHAgentPart t;
    t.type = "text";
    t.text = "slope of the dem";
    u.parts.push_back(t);
    m.push_back(u);
    FHAgentMessage a;
    a.role = "assistant";
    FHAgentPart c;
    c.type = "tool_use";
    c.id = "call_1";
    c.name = "run_script";
    c.input = {{"code","Print(1);"}};
    a.parts.push_back(c);
    m.push_back(a);
    FHAgentMessage r;
    r.role = "user";
    FHAgentPart res;
    res.type = "tool_result";
    res.id = "call_1";
    res.name = "run_script";
    res.text = "1";
    res.image_png_b64 = "AAAA";
    r.parts.push_back(res);
    m.push_back(r);
    return m;
}

std::vector<FHAgentToolSpec> Tools()
{
    return {{"run_script","runs",{{"type","object"},{"properties",{{"code",{{"type","string"}}}}}}}};
}

}

TEST(Agent, Base64)
{
    EXPECT_EQ(FHBase64("Man"),"TWFu");
    EXPECT_EQ(FHBase64("Ma"),"TWE=");
    EXPECT_EQ(FHBase64("M"),"TQ==");
}

TEST(Agent, Requests)
{
    for(int p = 0; p < 4; p++)
    {
        FHAgentHttp h = FHAgentRequest((FHAgentProvider)(p),"model","KEY","system",Tools(),Conversation());
        nlohmann::json j = nlohmann::json::parse(h.body);
        EXPECT_FALSE(h.url.empty());
        bool has_key = false;
        for(const std::string & s : h.headers) if(s.find("KEY") != std::string::npos) has_key = true;
        EXPECT_TRUE(has_key) << p;
        if(p == 0)
        {
            ASSERT_EQ(j["messages"].size(),3u);
            EXPECT_EQ(j["messages"][2]["content"][0]["type"],"tool_result");
            EXPECT_EQ(j["messages"][2]["content"][0]["content"][1]["type"],"image");
        }else if(p == 2)
        {
            EXPECT_EQ(j["contents"][1]["role"],"model");
            EXPECT_TRUE(j["contents"][2]["parts"][0].contains("functionResponse"));
        }else
        {
            //(system, user, assistant with the call, tool, user with the image)
            ASSERT_EQ(j["messages"].size(),5u) << p;
            EXPECT_EQ(j["messages"][3]["role"],"tool");
            EXPECT_EQ(j["messages"][2]["tool_calls"][0]["function"]["arguments"],"{\"code\":\"Print(1);\"}");
        }
    }
}

TEST(Agent, Answers)
{
    FHAgentMessage m;
    std::string err;
    ASSERT_TRUE(FHAgentParse(FHAgentProvider::Anthropic,R"({"content":[{"type":"text","text":"ok"},{"type":"tool_use","id":"t1","name":"app_state","input":{}}]})",m,err)) << err;
    ASSERT_EQ(m.parts.size(),2u);
    EXPECT_EQ(m.parts[1].name,"app_state");
    ASSERT_TRUE(FHAgentParse(FHAgentProvider::OpenAI,R"({"choices":[{"message":{"content":null,"tool_calls":[{"id":"c9","type":"function","function":{"name":"run_script","arguments":"{\"code\":\"x\"}"}}]}}]})",m,err)) << err;
    ASSERT_EQ(m.parts.size(),1u);
    EXPECT_EQ(m.parts[0].input["code"],"x");
    ASSERT_TRUE(FHAgentParse(FHAgentProvider::Gemini,R"({"candidates":[{"content":{"role":"model","parts":[{"text":"hi"},{"functionCall":{"name":"search_functions","args":{"query":"slope"}}}]}}]})",m,err)) << err;
    ASSERT_EQ(m.parts.size(),2u);
    EXPECT_FALSE(m.parts[1].id.empty());
    EXPECT_FALSE(FHAgentParse(FHAgentProvider::Mistral,R"({"error":{"message":"bad key"}})",m,err));
    EXPECT_EQ(err,"bad key");
}
