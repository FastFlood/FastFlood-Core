#ifndef FHAGENT_H
#define FHAGENT_H

/*
 * The agent: a language model of the user's own account (Anthropic Claude, OpenAI, Google Gemini or Mistral) that works
 * in FastHazard through tools. It writes and runs scripts (everything the application does is a script function), looks
 * at the map (a screenshot), reads the state of the session (layers, data, view) and searches the reference of the
 * functions. Only libcurl and nlohmann json are used; the key is the user's own and goes only to the provider.
 *
 *  - FHAgentProvider: the four providers, their addresses, default models and the environment variables of their keys
 *  - FHAgentMessage: the conversation in a form of its own (text, tool calls, tool results with images), translated to
 *    the format of each provider (FHAgentRequest) and back (FHAgentParse)
 *  - FHAgent: the conversation and its loop: ask the model, run the tools it calls, give it the results, until it answers
 *    without tools (or after a number of steps); it runs on a thread of its own, the tools are given by the application
 *    (FHAgentTools), so this file does not depend on the interface
 */

#include <string>
#include <vector>
#include <functional>
#include <mutex>
#include <atomic>
#include <thread>
#include <memory>
#include <cstdlib>
#include <curl/curl.h>
#include "../util/platform/fhcurltls.h"
#include <nlohmann/json.hpp>

// --- providers ----------------------------------------------------------------------------------------------------------

enum class FHAgentProvider { Anthropic = 0, OpenAI = 1, Gemini = 2, Mistral = 3 };

inline const char * FHAgentProviderName(FHAgentProvider p)
{
    switch(p)
    {
        case FHAgentProvider::Anthropic: return "Anthropic (Claude)";
        case FHAgentProvider::OpenAI: return "OpenAI";
        case FHAgentProvider::Gemini: return "Google Gemini";
        case FHAgentProvider::Mistral: return "Mistral";
    }
    return "";
}

inline const char * FHAgentProviderId(FHAgentProvider p)
{
    switch(p)
    {
        case FHAgentProvider::Anthropic: return "anthropic";
        case FHAgentProvider::OpenAI: return "openai";
        case FHAgentProvider::Gemini: return "gemini";
        case FHAgentProvider::Mistral: return "mistral";
    }
    return "";
}

// the model used when none is set (any model of the provider with tool use can be set instead)
inline const char * FHAgentDefaultModel(FHAgentProvider p)
{
    switch(p)
    {
        case FHAgentProvider::Anthropic: return "claude-sonnet-4-5";
        case FHAgentProvider::OpenAI: return "gpt-4.1";
        case FHAgentProvider::Gemini: return "gemini-2.5-flash";
        case FHAgentProvider::Mistral: return "mistral-medium-latest";
    }
    return "";
}

// the environment variable with the key (used when no key is entered)
inline const char * FHAgentKeyVariable(FHAgentProvider p)
{
    switch(p)
    {
        case FHAgentProvider::Anthropic: return "ANTHROPIC_API_KEY";
        case FHAgentProvider::OpenAI: return "OPENAI_API_KEY";
        case FHAgentProvider::Gemini: return "GEMINI_API_KEY";
        case FHAgentProvider::Mistral: return "MISTRAL_API_KEY";
    }
    return "";
}

inline std::string FHAgentKeyFromEnvironment(FHAgentProvider p)
{
    const char * v = std::getenv(FHAgentKeyVariable(p));
    return v != nullptr? std::string(v) : std::string();
}

// --- the conversation ---------------------------------------------------------------------------------------------------

struct FHAgentPart
{
    std::string type;               // text, tool_use, tool_result
    std::string text;               // text, or the text of a tool result
    std::string id;                 // the id of a tool call (tool_use, tool_result)
    std::string name;               // the tool
    nlohmann::json input;           // the arguments of a tool call
    bool error = false;             // a tool result that is an error
    std::string image_png_b64;      // an image of a tool result (base64 PNG)
};

struct FHAgentMessage
{
    std::string role;               // user or assistant
    std::vector<FHAgentPart> parts;
};

// a tool for the model
struct FHAgentToolSpec
{
    std::string name;
    std::string description;
    nlohmann::json parameters;      // JSON schema of the arguments
};

// base64 of bytes
inline std::string FHBase64(const std::string & in)
{
    static const char * t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);
    size_t i = 0;
    for(; i + 2 < in.size(); i += 3)
    {
        unsigned v = ((unsigned char)(in[i]) << 16) | ((unsigned char)(in[i + 1]) << 8) | (unsigned char)(in[i + 2]);
        out.push_back(t[(v >> 18) & 63]);
        out.push_back(t[(v >> 12) & 63]);
        out.push_back(t[(v >> 6) & 63]);
        out.push_back(t[v & 63]);
    }
    if(i < in.size())
    {
        unsigned v = (unsigned char)(in[i]) << 16;
        if(i + 1 < in.size()) v |= (unsigned char)(in[i + 1]) << 8;
        out.push_back(t[(v >> 18) & 63]);
        out.push_back(t[(v >> 12) & 63]);
        out.push_back(i + 1 < in.size()? t[(v >> 6) & 63] : '=');
        out.push_back('=');
    }
    return out;
}

// --- requests in the format of each provider ----------------------------------------------------------------------------

// the address, the headers and the body of a request
struct FHAgentHttp
{
    std::string url;
    std::vector<std::string> headers;
    std::string body;
};

inline FHAgentHttp FHAgentRequest(FHAgentProvider p, const std::string & model, const std::string & key, const std::string & system,
                                  const std::vector<FHAgentToolSpec> & tools, const std::vector<FHAgentMessage> & messages, int max_tokens = 4096)
{
    using json = nlohmann::json;
    FHAgentHttp h;
    h.headers.push_back("Content-Type: application/json");
    json body;
    if(p == FHAgentProvider::Anthropic)
    {
        h.url = "https://api.anthropic.com/v1/messages";
        h.headers.push_back("x-api-key: " + key);
        h.headers.push_back("anthropic-version: 2023-06-01");
        body["model"] = model;
        body["max_tokens"] = max_tokens;
        body["system"] = system;
        json tl = json::array();
        for(const FHAgentToolSpec & t : tools) tl.push_back({{"name",t.name},{"description",t.description},{"input_schema",t.parameters}});
        body["tools"] = tl;
        json ms = json::array();
        for(const FHAgentMessage & m : messages)
        {
            json content = json::array();
            for(const FHAgentPart & pt : m.parts)
            {
                if(pt.type == "text") content.push_back({{"type","text"},{"text",pt.text}});
                else if(pt.type == "tool_use") content.push_back({{"type","tool_use"},{"id",pt.id},{"name",pt.name},{"input",pt.input.is_null()? json::object() : pt.input}});
                else if(pt.type == "tool_result")
                {
                    json rc = json::array();
                    rc.push_back({{"type","text"},{"text",pt.text.empty()? std::string("(no output)") : pt.text}});
                    if(!pt.image_png_b64.empty()) rc.push_back({{"type","image"},{"source",{{"type","base64"},{"media_type","image/png"},{"data",pt.image_png_b64}}}});
                    content.push_back({{"type","tool_result"},{"tool_use_id",pt.id},{"content",rc},{"is_error",pt.error}});
                }
            }
            ms.push_back({{"role",m.role},{"content",content}});
        }
        body["messages"] = ms;
    }else if(p == FHAgentProvider::OpenAI || p == FHAgentProvider::Mistral)
    {
        h.url = p == FHAgentProvider::OpenAI? "https://api.openai.com/v1/chat/completions" : "https://api.mistral.ai/v1/chat/completions";
        h.headers.push_back("Authorization: Bearer " + key);
        body["model"] = model;
        if(p == FHAgentProvider::OpenAI) body["max_completion_tokens"] = max_tokens;
        else body["max_tokens"] = max_tokens;
        json tl = json::array();
        for(const FHAgentToolSpec & t : tools) tl.push_back({{"type","function"},{"function",{{"name",t.name},{"description",t.description},{"parameters",t.parameters}}}});
        body["tools"] = tl;
        json ms = json::array();
        ms.push_back({{"role","system"},{"content",system}});
        for(const FHAgentMessage & m : messages)
        {
            if(m.role == "assistant")
            {
                json a = {{"role","assistant"}};
                std::string text;
                json calls = json::array();
                for(const FHAgentPart & pt : m.parts)
                {
                    if(pt.type == "text") text += pt.text;
                    else if(pt.type == "tool_use") calls.push_back({{"id",pt.id},{"type","function"},{"function",{{"name",pt.name},{"arguments",(pt.input.is_null()? json::object() : pt.input).dump()}}}});
                }
                a["content"] = text;
                if(!calls.empty()) a["tool_calls"] = calls;
                ms.push_back(a);
                continue;
            }
            //(the results of tools as tool messages; their images, and text of the user, in a user message after them)
            json user_content = json::array();
            for(const FHAgentPart & pt : m.parts)
            {
                if(pt.type == "tool_result")
                {
                    json tm = {{"role","tool"},{"tool_call_id",pt.id},{"content",(pt.error? "Error: " : "") + (pt.text.empty()? std::string("(no output)") : pt.text)}};
                    if(p == FHAgentProvider::Mistral) tm["name"] = pt.name;
                    ms.push_back(tm);
                    if(!pt.image_png_b64.empty())
                    {
                        user_content.push_back({{"type","text"},{"text","The image of the tool call " + pt.id + ":"}});
                        if(p == FHAgentProvider::OpenAI) user_content.push_back({{"type","image_url"},{"image_url",{{"url","data:image/png;base64," + pt.image_png_b64}}}});
                        else user_content.push_back({{"type","image_url"},{"image_url","data:image/png;base64," + pt.image_png_b64}});
                    }
                }else if(pt.type == "text")
                {
                    user_content.push_back({{"type","text"},{"text",pt.text}});
                }
            }
            if(!user_content.empty()) ms.push_back({{"role","user"},{"content",user_content}});
        }
        body["messages"] = ms;
    }else
    {
        h.url = "https://generativelanguage.googleapis.com/v1beta/models/" + model + ":generateContent";
        h.headers.push_back("x-goog-api-key: " + key);
        body["systemInstruction"] = {{"parts",json::array({{{"text",system}}})}};
        json decl = json::array();
        for(const FHAgentToolSpec & t : tools) decl.push_back({{"name",t.name},{"description",t.description},{"parameters",t.parameters}});
        body["tools"] = json::array({{{"functionDeclarations",decl}}});
        body["generationConfig"] = {{"maxOutputTokens",max_tokens}};
        json cs = json::array();
        for(const FHAgentMessage & m : messages)
        {
            json parts = json::array();
            for(const FHAgentPart & pt : m.parts)
            {
                if(pt.type == "text") parts.push_back({{"text",pt.text}});
                else if(pt.type == "tool_use") parts.push_back({{"functionCall",{{"name",pt.name},{"args",pt.input.is_null()? json::object() : pt.input}}}});
                else if(pt.type == "tool_result")
                {
                    parts.push_back({{"functionResponse",{{"name",pt.name},{"response",{{"output",pt.text},{"error",pt.error}}}}}});
                    if(!pt.image_png_b64.empty()) parts.push_back({{"inlineData",{{"mimeType","image/png"},{"data",pt.image_png_b64}}}});
                }
            }
            cs.push_back({{"role",m.role == "assistant"? "model" : "user"},{"parts",parts}});
        }
        body["contents"] = cs;
    }
    h.body = body.dump();
    return h;
}

// the answer of a provider as a message (tool calls get an id when the provider has none); false with an error
inline bool FHAgentParse(FHAgentProvider p, const std::string & text, FHAgentMessage & out, std::string & err)
{
    using json = nlohmann::json;
    json j;
    try
    {
        j = json::parse(text);
    }catch(...)
    {
        err = "The answer of the provider is not JSON: " + text.substr(0,300);
        return false;
    }
    if(j.contains("error"))
    {
        const json & e = j["error"];
        err = e.is_object()? e.value("message",e.dump()) : e.dump();
        return false;
    }
    out.role = "assistant";
    out.parts.clear();
    static std::atomic<int> counter{0};
    try
    {
        if(p == FHAgentProvider::Anthropic)
        {
            for(const json & c : j.value("content",json::array()))
            {
                std::string t = c.value("type",std::string());
                if(t == "text") { FHAgentPart pt; pt.type = "text"; pt.text = c.value("text",std::string()); out.parts.push_back(pt); }
                else if(t == "tool_use")
                {
                    FHAgentPart pt;
                    pt.type = "tool_use";
                    pt.id = c.value("id",std::string());
                    pt.name = c.value("name",std::string());
                    pt.input = c.value("input",json::object());
                    out.parts.push_back(pt);
                }
            }
        }else if(p == FHAgentProvider::OpenAI || p == FHAgentProvider::Mistral)
        {
            const json & msg = j.at("choices").at(0).at("message");
            if(msg.contains("content") && msg["content"].is_string() && !msg["content"].get<std::string>().empty())
            {
                FHAgentPart pt; pt.type = "text"; pt.text = msg["content"].get<std::string>(); out.parts.push_back(pt);
            }
            for(const json & tc : msg.value("tool_calls",json::array()))
            {
                FHAgentPart pt;
                pt.type = "tool_use";
                pt.id = tc.value("id",std::string("call_") + std::to_string(++counter));
                pt.name = tc.at("function").value("name",std::string());
                const json & a = tc.at("function").at("arguments");
                pt.input = a.is_string()? (a.get<std::string>().empty()? json::object() : json::parse(a.get<std::string>())) : a;
                out.parts.push_back(pt);
            }
        }else
        {
            const json & parts = j.at("candidates").at(0).at("content").value("parts",json::array());
            for(const json & c : parts)
            {
                if(c.contains("text")) { FHAgentPart pt; pt.type = "text"; pt.text = c["text"].get<std::string>(); out.parts.push_back(pt); }
                else if(c.contains("functionCall"))
                {
                    FHAgentPart pt;
                    pt.type = "tool_use";
                    pt.id = "call_" + std::to_string(++counter);
                    pt.name = c["functionCall"].value("name",std::string());
                    pt.input = c["functionCall"].value("args",json::object());
                    out.parts.push_back(pt);
                }
            }
        }
    }catch(const std::exception & e)
    {
        err = std::string("Unexpected answer of the provider: ") + e.what();
        return false;
    }
    if(out.parts.empty())
    {
        FHAgentPart pt;
        pt.type = "text";
        pt.text = "(no answer)";
        out.parts.push_back(pt);
    }
    return true;
}

// --- http ---------------------------------------------------------------------------------------------------------------

inline size_t FHAgentCurlWrite(char * ptr, size_t size, size_t n, void * user)
{
    ((std::string *)(user))->append(ptr,size * n);
    return size * n;
}

// a POST; cancel stops it (checked while it runs); the answer (also of errors), false when there was no answer
inline bool FHAgentPost(const FHAgentHttp & h, std::string & answer, long & status, std::string & err, const std::atomic<bool> * cancel = nullptr)
{
    CURL * c = curl_easy_init();
    if(c == nullptr)
    {
        err = "No http client";
        return false;
    }
    struct curl_slist * hl = nullptr;
    for(const std::string & s : h.headers) hl = curl_slist_append(hl,s.c_str());
    curl_easy_setopt(c,CURLOPT_URL,h.url.c_str());
    curl_easy_setopt(c,CURLOPT_HTTPHEADER,hl);
    curl_easy_setopt(c,CURLOPT_POSTFIELDS,h.body.c_str());
    curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE,(long)(h.body.size()));
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,FHAgentCurlWrite);
    curl_easy_setopt(c,CURLOPT_WRITEDATA,&answer);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,300L);
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,20L);
    curl_easy_setopt(c,CURLOPT_USERAGENT,"FastHazard");
    //(always checked: the request carries the key of the user; FHCurlTls gives curl the certificates of the system)
    FHCurlTls(c);
    if(cancel != nullptr)
    {
        curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);
        curl_easy_setopt(c,CURLOPT_XFERINFODATA,(void *)(cancel));
        curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,+[](void * p, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int
        {
            return ((const std::atomic<bool> *)(p))->load()? 1 : 0;
        });
    }
    CURLcode rc = curl_easy_perform(c);
    curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
    curl_slist_free_all(hl);
    curl_easy_cleanup(c);
    if(rc != CURLE_OK)
    {
        err = curl_easy_strerror(rc);
        if(FHCurlIsCertificateError(rc))
        {
            err += " (the certificate of the provider could not be checked: put cacert.pem from https://curl.se/docs/caextract.html next to the program, or set CURL_CA_BUNDLE)";
        }
        return false;
    }
    return true;
}

// --- the agent ----------------------------------------------------------------------------------------------------------

// the tools of the application: their specs and the function that runs a call (on the thread of the agent)
struct FHAgentTools
{
    std::vector<FHAgentToolSpec> specs;
    std::function<FHAgentPart(const FHAgentPart & call)> run;
};

class FHAgent
{
public:
    FHAgentProvider provider = FHAgentProvider::Anthropic;
    std::string model;
    std::string key;
    std::string system;
    FHAgentTools tools;
    int max_steps = 16;

    // a copy of the conversation (for drawing)
    std::vector<FHAgentMessage> Messages()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Messages;
    }
    size_t Version() const { return m_Version; }
    bool Busy() const { return m_Busy; }
    std::string Status()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Status;
    }
    void Clear()
    {
        if(m_Busy) return;
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Messages.clear();
        m_Status.clear();
        m_Version++;
    }
    void Cancel() { m_Cancel = true; }
    bool Cancelled() const { return m_Cancel; }

    // a message of the user; the model works on it on a thread of its own
    void Send(const std::string & text)
    {
        if(m_Busy || text.empty()) return;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            //(after an answer that was stopped the last message can be of the user: the text is added to it)
            if(!m_Messages.empty() && m_Messages.back().role == "user")
            {
                FHAgentPart pt;
                pt.type = "text";
                pt.text = text;
                m_Messages.back().parts.push_back(pt);
            }else
            {
                FHAgentMessage m;
                m.role = "user";
                FHAgentPart pt;
                pt.type = "text";
                pt.text = text;
                m.parts.push_back(pt);
                m_Messages.push_back(m);
            }
            m_Status = "Thinking...";
            m_Version++;
        }
        m_Busy = true;
        m_Cancel = false;
        if(m_Thread.joinable()) m_Thread.join();
        m_Thread = std::thread([this](){ Loop(); });
    }

    ~FHAgent()
    {
        m_Cancel = true;
        if(m_Thread.joinable()) m_Thread.join();
    }

private:
    std::mutex m_Mutex;
    std::vector<FHAgentMessage> m_Messages;
    std::atomic<size_t> m_Version{0};
    std::atomic<bool> m_Busy{false};
    std::atomic<bool> m_Cancel{false};
    std::string m_Status;
    std::thread m_Thread;

    void SetStatus(const std::string & s)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Status = s;
        m_Version++;
    }

    void Loop()
    {
        for(int step = 0; step < max_steps && !m_Cancel; step++)
        {
            std::vector<FHAgentMessage> msgs = Messages();
            FHAgentHttp h = FHAgentRequest(provider,model.empty()? FHAgentDefaultModel(provider) : model,key,system,tools.specs,msgs);
            std::string answer, err;
            long status = 0;
            SetStatus("Thinking...");
            if(!FHAgentPost(h,answer,status,err,&m_Cancel))
            {
                SetStatus(m_Cancel? "Stopped" : "No connection: " + err);
                break;
            }
            FHAgentMessage reply;
            if(!FHAgentParse(provider,answer,reply,err))
            {
                SetStatus("Error of the provider (" + std::to_string(status) + "): " + err);
                break;
            }
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_Messages.push_back(reply);
                m_Version++;
            }
            std::vector<FHAgentPart> calls;
            for(const FHAgentPart & p : reply.parts) if(p.type == "tool_use") calls.push_back(p);
            if(calls.empty())
            {
                SetStatus("");
                break;
            }
            FHAgentMessage results;
            results.role = "user";
            for(const FHAgentPart & c : calls)
            {
                if(m_Cancel)
                {
                    FHAgentPart r;
                    r.type = "tool_result";
                    r.id = c.id;
                    r.name = c.name;
                    r.text = "Stopped by the user";
                    r.error = true;
                    results.parts.push_back(r);
                    continue;
                }
                SetStatus("Running " + c.name + "...");
                FHAgentPart r = tools.run? tools.run(c) : FHAgentPart();
                r.type = "tool_result";
                r.id = c.id;
                r.name = c.name;
                if(r.text.size() > 12000) r.text = r.text.substr(0,12000) + "\n... (cut)";
                results.parts.push_back(r);
            }
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_Messages.push_back(results);
                m_Version++;
            }
            if(step + 1 == max_steps) SetStatus("Stopped after " + std::to_string(max_steps) + " steps (ask to continue)");
        }
        if(m_Cancel) SetStatus("Stopped");
        m_Busy = false;
        m_Version++;
    }
};

#endif // FHAGENT_H
