// The panels of the interface: the account, the settings and the search (see fhpanelsshared.h).
#include "../../common/defines.h"
#include "../../util/platform/fhplatform.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "../../util/platform/fhlinkhandler.h"
#include "fhcredentials.h"
#include "../../util/platform/fhpasswordmanager.h"
#include "../../util/platform/openexternal.h"
#include <algorithm>
#include "../../common/fhcache.h"
#include "../../common/threading/background.h"
#include "../layers/geo/mapvectorlayer.h"

// --- account ------------------------------------------------------------------------------------------------------------

void FHShell::StartSignIn()
{
    if(m_SigningIn || m_SignInUser.empty() || m_SignInPassword.empty())
    {
        m_SignInMessage = "Fill in your user name and password";
        return;
    }
    m_SigningIn = true;
    m_SignInMessage.clear();
    std::string user = m_SignInUser, pw = m_SignInPassword;
    bool remember = m_SignInRemember;
    // (the password manager of the device keeps it after a sign-in that worked: Android and browsers ask the user
    // themselves, on a computer when the box was checked; not one that came from it)
    const bool from_store = m_SignInFromStore;
    const bool save = !from_store && m_PasswordStore == 1 && (fhpasswords::AsksToSave() || m_SignInSavePassword);
    m_SignInFromStore = false;
    m_SignInPassword.clear();
    FHRunInBackground([this, user, pw, remember, save, from_store]()
    {
        std::string err;
        bool ok = GetSessionManager().SignIn(user,pw,remember,err);
        if(ok && save)
        {
            fhpasswords::Save(user,pw);
        }
        UIPost([this, ok, err, save, from_store]()
        {
            m_SigningIn = false;
            if(ok && save && !fhpasswords::AsksToSave())
            {
                m_PasswordSaved = 1;
            }
            if(!ok && from_store)
            {
                m_SignInMessage = (err.empty()? std::string("Could not sign in") : err) +
                                  ". The saved password may be out of date: type it, and save it again.";
                return;
            }
            if(ok)
            {
                std::string key = GetSessionManager().Key();
                if(!key.empty())
                {
                    GetCommandLineSettings().key = key;
                }
                std::string tok = GetSessionManager().Current().token;
                if(!tok.empty())
                {
                    GetCommandLineSettings().token = tok;
                }
                Message("Signed in","Welcome " + GetSessionManager().Current().username,1);
            }else
            {
                m_SignInMessage = err.empty()? "Could not sign in" : err;
            }
        });
    },"signing in");
}

void FHShell::UseSavedSignIn(bool quiet)
{
    if(m_PasswordAsking || m_SigningIn)
    {
        return;
    }
    m_PasswordAsking = true;
    if(!quiet) m_SignInMessage.clear();
    fhpasswords::Get([this, quiet](const std::string & user, const std::string & pw, const std::string & err)
    {
        UIPost([this, quiet, user, pw, err]()
        {
            m_PasswordAsking = false;
            if(user.empty() || pw.empty())
            {
                if(!quiet)
                {
                    m_SignInMessage = !err.empty()? err : "No saved password for FastHazard in " + m_PasswordStoreName;
                }
                return;
            }
            SignInFromStore(user,pw);
        });
    });
}

void FHShell::SignInFromStore(const std::string & user, const std::string & password)
{
    if(m_SigningIn || GetSessionManager().SignedIn()) return;
    // (some managers fill one field at a time, or only the password: the rest is what is in the fields already)
    if(!user.empty()) m_SignInUser = user;
    if(!password.empty()) m_SignInPassword = password;
    if(!m_SignInUser.empty() && !m_SignInPassword.empty())
    {
        m_SignInFromStore = true;
        StartSignIn();
    }
    // (the field that is being typed in has a text of its own: it takes the new one)
    if(ImGuiInputTextState * st = ImGui::GetInputTextState(ImGui::GetActiveID())) st->ReloadUserBufAndMoveToEnd();
}

void FHShell::RestoreSession()
{
    if(GetSessionManager().SignedIn())
    {
        return;
    }
    if(!GetSessionManager().HasRemembered())
    {
        return;
    }
    m_SigningIn = true;
    FHRunInBackground([this]()
    {
        std::string err;
        bool ok = GetSessionManager().Restore(err);
        bool offline = GetSessionManager().RestoreOffline();
        UIPost([this, ok, offline, err]()
        {
            m_SigningIn = false;
            if(!ok)
            {
                if(offline)
                {
                    //no connection now: the remembered session is kept, CheckSession tries again
                    m_SessionCheckAt = ImGui::GetTime() + 60.0;
                    Message("Offline","Could not reach the sign in service, trying again in a minute",0);
                }else if(GetSessionManager().HasRemembered())
                {
                    GetSessionManager().Expire();
                    Message("Signed out",err.empty()? std::string("Your session has expired, sign in again") : err,2);
                }
                return;
            }
            m_SessionCheckAt = ImGui::GetTime() + 600.0;
            {
                std::string key = GetSessionManager().Key();
                if(!key.empty())
                {
                    GetCommandLineSettings().key = key;
                }
                std::string tok = GetSessionManager().Current().token;
                if(!tok.empty())
                {
                    GetCommandLineSettings().token = tok;
                }
            }
        });
    },"the account");
}

// every ten minutes the session token is checked again (as the website does); not signed in with a remembered session
// that could not be checked for lack of a connection: tries to restore it again
void FHShell::CheckSession()
{
    if(m_SessionChecking || m_SigningIn || ImGui::GetTime() < m_SessionCheckAt)
    {
        return;
    }
    UserSession u = GetSessionManager().Current();
    if(!u.signed_in)
    {
        if(m_SessionCheckAt > 0.0 && GetSessionManager().HasRemembered())
        {
            m_SessionCheckAt = ImGui::GetTime() + 60.0;
            RestoreSession();
        }else
        {
            m_SessionCheckAt = ImGui::GetTime() + 600.0;
        }
        return;
    }
    if(u.key_only)
    {
        m_SessionCheckAt = ImGui::GetTime() + 1e9;
        return;
    }
    m_SessionChecking = true;
    FHRunInBackground([this]()
    {
        std::string err;
        int r = GetSessionManager().Verify(err);
        UIPost([this, r, err]()
        {
            m_SessionChecking = false;
            //no connection: try again sooner, the session stays
            m_SessionCheckAt = ImGui::GetTime() + (r < 0? 120.0 : 600.0);
            if(r == 0)
            {
                GetSessionManager().Expire();
                Message("Signed out",err,2);
                ShowDrawer(Drawer::Account);
            }
        });
    },"the account");
}

// --- account and settings ------------------------------------------------------------------------------------------------
//
// One panel with four tabs: General (appearance, 3D view, files), Account (the FastHazard account: sign in, the plan,
// the use and the keys, as the account window of the website), Defaults (what the program does by default: results,
// scripts, the models) and Credentials (the services other than the account: Copernicus, the keys of the agent, and the
// open services that need none). The Account button and Settings open the same panel on their tab.

namespace
{

// the result of a test of a credential (from a thread)
struct FHCredTest
{
    std::mutex m;
    bool busy = false;
    bool ok = false;
    std::string which, msg;
};
FHCredTest & CredTest() { static FHCredTest t; return t; }

std::string DateOnly(const std::string & iso) { return iso.size() >= 10? iso.substr(0,10) : iso; }
std::string Count(double v)
{
    char b[32];
    if(v >= 1e6) std::snprintf(b,sizeof(b),"%.1f M",v / 1e6);
    else if(v >= 1e4) std::snprintf(b,sizeof(b),"%.1f k",v / 1e3);
    else std::snprintf(b,sizeof(b),"%.0f",v);
    return b;
}

}

void FHShell::DrawAccount()
{
    // the account is a tab of the settings: the panel of the settings, on that tab
    m_SettingsTab = 1;
    ShowDrawer(Drawer::Settings);
    DrawSettings();
}

// the FastHazard account: signed in, its details; else the sign in
void FHShell::DrawAccountBody()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    UserSession u = GetSessionManager().Current();
    //with only a key from the command line the sign in with the account stays possible
    if(u.signed_in && !u.key_only)
    {
        //avatar with the first letter
        ImVec2 p = ImGui::GetCursorScreenPos();
        float r = 26.0f * s;
        ImDrawList * dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(ImVec2(p.x + r,p.y + r),r,ImGui::ColorConvertFloat4ToU32(c.accent_soft));
        std::string initial = u.username.empty()? "?" : std::string(1,(char)(std::toupper((unsigned char)u.username[0])));
        ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
        ImVec2 ts = ImGui::CalcTextSize(initial.c_str());
        dl->AddText(ImVec2(p.x + r - ts.x * 0.5f,p.y + r - ts.y * 0.5f),ImGui::ColorConvertFloat4ToU32(c.accent),initial.c_str());
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(2.0f * r,2.0f * r));
        ImGui::SameLine(0,14.0f * s);
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(1,4.0f * s));
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(u.username.c_str());
        ImGui::PopFont();
        if(!u.email.empty())
        {
            ImGui::TextColored(c.text_secondary,"%s",u.email.c_str());
        }
        ImGui::EndGroup();
        ImGui::Spacing();
        //the details of the account service (as the account window of the website)
        nlohmann::json j = nlohmann::json::parse(u.account,nullptr,false);
        auto str = [](const nlohmann::json & o, const char * k) -> std::string { return o.is_object() && o.contains(k) && o[k].is_string()? o[k].get<std::string>() : std::string(); };
        auto num = [](const nlohmann::json & o, const char * k) -> double { return o.is_object() && o.contains(k) && o[k].is_number()? o[k].get<double>() : 0.0; };
        const nlohmann::json nul;
        const nlohmann::json & prof = j.is_object() && j.contains("profile")? j["profile"] : nul;
        const nlohmann::json & bill = j.is_object() && j.contains("billing")? j["billing"] : nul;
        const nlohmann::json & sub = bill.is_object() && bill.contains("subscription")? bill["subscription"] : nul;
        const nlohmann::json & cli = j.is_object() && j.contains("cli")? j["cli"] : nul;
        auto table = [&](const char * id, const std::vector<std::pair<std::string,std::string>> & rows)
        {
            if(ImGui::BeginTable(id,2,ImGuiTableFlags_SizingStretchProp))
            {
                for(const auto & rw : rows)
                {
                    if(rw.second.empty()) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextColored(c.text_secondary,"%s",rw.first.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextWrapped("%s",rw.second.c_str());
                }
                ImGui::EndTable();
            }
        };
        FHUI::SectionHeader("Your access");
        FHUI::BeginCard("##plan");
        {
            std::string plan = u.plan.empty()? std::string("No active subscription") : u.plan;
            std::string status = str(sub,"status"), until = DateOnly(str(sub,"current_period_end"));
            bool cancel = sub.is_object() && sub.contains("cancel_at_period_end") && sub["cancel_at_period_end"].is_boolean() && sub["cancel_at_period_end"].get<bool>();
            std::string key = u.cli_key.empty()? std::string("none") : (u.cli_key.size() > 8? u.cli_key.substr(0,4) + "..." + u.cli_key.substr(u.cli_key.size() - 4) : std::string("****"));
            table("##acc",{{"Plan",plan},{"Status",status},{cancel? "Ends" : "Renews",until},{"Model key",key}});
        }
        FHUI::EndCard();
        if(u.cli_key.empty())
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.warning,"%s  This account has no key for the models yet. Create one on the account page of the website.",ICON_LC_TRIANGLE_ALERT);
            ImGui::PopTextWrapPos();
        }
        //the use
        if(cli.is_object() || (j.is_object() && j.contains("usage")))
        {
            FHUI::SectionHeader("Use");
            std::vector<std::pair<std::string,std::string>> rows;
            if(cli.is_object() && cli.contains("usage") && cli["usage"].is_object())
            {
                const nlohmann::json & us = cli["usage"];
                if(us.contains("this_month")) rows.push_back({"Model sessions this month",Count(num(us["this_month"],"auth"))});
                if(us.contains("this_year")) rows.push_back({"This year",Count(num(us["this_year"],"auth"))});
                std::string last = str(us,"last_use");
                if(!last.empty()) rows.push_back({"Last used",DateOnly(last)});
            }
            if(j.contains("usage") && j["usage"].is_object() && j["usage"].contains("months") && j["usage"]["months"].is_array() && !j["usage"]["months"].empty())
            {
                const nlohmann::json & m = j["usage"]["months"].back();
                rows.push_back({"Website use this month",Count(num(m,"total"))});
            }
            table("##use",rows);
        }
        //the API keys
        if(j.is_object() && j.contains("api_keys") && j["api_keys"].is_array() && !j["api_keys"].empty())
        {
            FHUI::SectionHeader("API keys");
            if(ImGui::BeginTable("##keys",3,ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
            {
                for(const nlohmann::json & k : j["api_keys"])
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(str(k,"name").c_str());
                    ImGui::TableNextColumn();
                    bool active = k.contains("active") && k["active"].is_boolean() && k["active"].get<bool>();
                    ImGui::TextColored(active? c.success : c.text_disabled,"%s",active? "active" : "inactive");
                    ImGui::TableNextColumn();
                    double n = k.contains("usage") && k["usage"].contains("this_month")? num(k["usage"]["this_month"],"auth") : 0.0;
                    ImGui::TextColored(c.text_secondary,"%s this month",Count(n).c_str());
                }
                ImGui::EndTable();
            }
        }
        FHUI::SectionHeader("Account");
        table("##prof",{{"User name",str(prof,"username").empty()? u.username : str(prof,"username")},{"E-mail",u.email},{"Member since",DateOnly(str(prof,"created"))},
                        {"Last sign in",DateOnly(str(prof,"last_login"))}});
        ImGui::Spacing();
        float hw = (ImGui::GetContentRegionAvail().x - 6.0f * s) * 0.5f;
        if(FHUI::SecondaryButton(ICON_LC_EXTERNAL_LINK "  Account on the website",ImVec2(hw,0)))
        {
            FHOpenExternal("https://www.fastflood.org");
        }
        FHUI::Tooltip("Plans, payments, invoices, keys and their limits: in the account window of the website");
        ImGui::SameLine(0,6.0f * s);
        if(FHUI::SecondaryButton(ICON_LC_REFRESH_CW "  Refresh",ImVec2(hw,0)))
        {
            std::thread([](){ std::string err; GetSessionManager().FetchAccount(err); }).detach();
        }
        ImGui::Spacing();
        if(FHUI::SecondaryButton(ICON_LC_LOG_OUT "  Sign out",ImVec2(-1,0)))
        {
            GetSessionManager().SignOut();
            Message("Signed out","",0);
        }
        return;
    }

    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(c.text_secondary,"%s",u.key_only? "You use an API key from the command line. Sign in with your FastHazard account (user name and password, as on the website) to use your account instead." : "Sign in with your FastHazard account to run the models and download data.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    FHFieldLabel("User name or email","",false);
    ImGui::SetNextItemWidth(-1);
    bool enter = ImGui::InputText("##user",&m_SignInUser,ImGuiInputTextFlags_EnterReturnsTrue);
    if(ImGui::IsItemActive()) UIActiveSignInField() = UISignInField::UserName;
    ImGui::Spacing();
    FHFieldLabel("Password","",false);
    ImGui::SetNextItemWidth(-1);
    enter |= ImGui::InputText("##pw",&m_SignInPassword,ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
    if(ImGui::IsItemActive()) UIActiveSignInField() = UISignInField::Password;
    ImGui::Spacing();
    ImGui::Checkbox("Keep me signed in",&m_SignInRemember);
    // the password manager of the device: a saved sign-in, and saving this one
    if(m_PasswordStore < 0)
    {
        m_PasswordStore = fhpasswords::Available()? 1 : 0;
        m_PasswordStoreName = m_PasswordStore == 1? fhpasswords::StoreName() : std::string();
        if(m_PasswordStore == 1 && !fhpasswords::AsksToSave()) m_PasswordSaved = fhpasswords::HasSaved()? 1 : 0;
    }
    if(m_PasswordStore == 1)
    {
        const bool asks = fhpasswords::AsksToSave();
        // (Android and browsers: offered once, as an app does when its sign-in shows; the device shows its own choice)
        if(asks && !m_PasswordOffered && !m_SigningIn && !GetSessionManager().HasRemembered())
        {
            m_PasswordOffered = true;
            UseSavedSignIn(true);
        }
        if(!asks)
        {
            ImGui::Checkbox(("Save my password in " + m_PasswordStoreName).c_str(),&m_SignInSavePassword);
            FHUI::Tooltip("Kept by the credential store of the system, protected by your login of this computer; next time \"Use the saved password\" signs in with it");
        }
        if(asks || m_PasswordSaved == 1)
        {
            ImGui::Spacing();
            ImGui::BeginDisabled(m_PasswordAsking || m_SigningIn);
            if(FHUI::SecondaryButton(ICON_LC_KEY_ROUND "  Use the saved password",ImVec2(-1,0)))
            {
                UseSavedSignIn(false);
            }
            ImGui::EndDisabled();
            FHUI::Tooltip(("Signs in with the user name and password saved in " + m_PasswordStoreName).c_str());
            if(!asks)
            {
                if(ImGui::SmallButton("Forget the saved password"))
                {
                    fhpasswords::Forget();
                    m_PasswordSaved = 0;
                }
            }
        }
    }
    ImGui::Spacing();
    if(!m_SignInMessage.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.error,"%s  %s",ICON_LC_CIRCLE_ALERT,m_SignInMessage.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
    }
    if(m_SigningIn)
    {
        FHUI::Spinner(ImGui::GetFontSize() * 0.4f);
        ImGui::SameLine();
        ImGui::TextColored(c.text_secondary,"Signing in...");
    }else if(FHUI::PrimaryButton("Sign in",ImVec2(-1,ImGui::GetFrameHeight() * 1.25f)) || enter)
    {
        StartSignIn();
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(c.text_secondary,"No account yet? Create one on fastflood.org. You can also start the program with -key to use an API key.");
    ImGui::PopTextWrapPos();
    if(FHUI::SecondaryButton(ICON_LC_EXTERNAL_LINK "  fastflood.org",ImVec2(-1,0)))
    {
        FHOpenExternal("https://www.fastflood.org");
    }
}

// the switches of the desktop while models run, and the ffmpeg of animations (fhdesktopui.cpp)
void FHDesktopSettingsUI();
// the color scales and the catalog of models (fhsettingsfiles.cpp)
void FHDataFilesSettingsUI();
void FHLanguageSettingsUI();

void FHShell::DrawSettings()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Settings",ICON_LC_SETTINGS))
    {
        EndDrawer();
        return;
    }
    FHCredentialsLoad();
    int tab = FHSegmented("##settab",{"General","Account","Defaults","Credentials"},std::clamp(m_SettingsTab,0,3));
    if(tab >= 0 && tab != m_SettingsTab)
    {
        m_SettingsTab = tab;
    }
    ImGui::Spacing();
    // the tabs stay, the rest scrolls
    ImGui::BeginChild("##settingsbody",ImVec2(0,0),ImGuiChildFlags_None,ImGuiWindowFlags_None);
    if(m_SettingsTab == 1)
    {
        DrawAccountBody();
        ImGui::EndChild();
        EndDrawer();
        return;
    }
    if(m_SettingsTab == 3)
    {
        DrawCredentials();
        ImGui::EndChild();
        EndDrawer();
        return;
    }
    if(m_SettingsTab == 2)
    {
        FHUI::SectionHeader("Start");
        bool start = GeneralSettingsManager::getInstance().getSetting<std::string>("ShowStartPage","1") == "1";
        if(ImGui::Checkbox("Show the start page",&start))
        {
            GeneralSettingsManager::getInstance().setSetting<std::string>("ShowStartPage",start? "1" : "0");
        }
        FHUI::SectionHeader("Links of fastflood.org");
        if(FHLinkHandlerSupported())
        {
            // the website's "Open in FastHazard": fasthazard://open?modelid=..., fhlinkhandler.h
            static int registered = -1;
            if(registered < 0) registered = FHLinkHandlerRegistered()? 1 : 0;
            if(registered == 1)
            {
                ImGui::TextColored(c.text_secondary,ICON_LC_CIRCLE_CHECK "  Scenarios opened from the website open in this program");
            }else if(FHUI::SecondaryButton(ICON_LC_LINK "  Open the scenarios of the website here",ImVec2(-1,0)))
            {
                std::string err;
                if(FHRegisterLinkHandler(err))
                {
                    registered = 1;
                    Message("Links","Open in FastHazard on fastflood.org now opens the scenario in this program",1);
                }else
                {
                    Message("Could not set up the links",err,2);
                }
            }
            FHUI::Tooltip("For this user: the links fasthazard://open?modelid=... of the website start this program, which shows the scenario before anything runs");
        }
        if(FHUI::SecondaryButton(ICON_LC_GLOBE "  Open a scenario of fastflood.org...",ImVec2(-1,0)))
        {
            AskScenarioLink();
        }
        FHUI::SectionHeader("Results");
        if(ImGui::Checkbox("Add results to the map",&m_AutoShow))
        {
            m_Window->Command(std::string("UIAutoShow(") + (m_AutoShow? "true" : "false") + ")");
        }
        FHUI::Tooltip("The maps that tools and models make are shown on the map at once (otherwise they are only in the Data panel)");
        FHUI::SectionHeader("Scripts");
        {
            bool fn = m_Window->ScriptFileNames();
            if(ImGui::Checkbox("File names are values",&fn))
            {
                m_Window->SetScriptFileNames(fn);
            }
            FHUI::Tooltip("In scripts and in the console the name of a file is its data: slope.tif = Slope(dem.tif); loads dem.tif from the working folder and saves slope.tif (maps, vectors and tables). The editor completes the names of the files of the working folder.");
        }
        // the hazard models: their programs (not where programs can not be started, the browser; fhplatform.h), and
        // inside FastHazard when it has them (common/registry/clitools.h)
        const bool programs = fhplatform::Caps().run_programs, in_app = (bool)(CLIInAppModels());
        if(programs || in_app)
        {
            FHUI::SectionHeader("Models");
            CommandLineSettings & cs = GetCommandLineSettings();
            if(in_app && ImGui::Checkbox("Run inside FastHazard",&cs.in_app))
            {
                GeneralSettingsManager::getInstance().setSetting<std::string>("ModelsInApp",cs.in_app? "1" : "0");
            }
            if(in_app)
            {
                FHUI::Tooltip("The models run in the memory of FastHazard, several at once, without starting their programs. Off: every run is a program of its own (its own memory; a model that fails does not touch FastHazard).");
            }
            if(programs)
            {
                ImGui::TextColored(c.text_secondary,"Programs: %s",cs.program_dir.empty()? "next to this program" : cs.program_dir.c_str());
                ImGui::TextColored(c.text_secondary,"Runs: %s",cs.run_dir.empty()? "FastHazard/runs in your home folder" : cs.run_dir.c_str());
                ImGui::TextColored(c.text_secondary,"Cores: %s",cs.cores <= 0? "automatic" : std::to_string(cs.cores).c_str());
                if(FHUI::SecondaryButton(ICON_LC_SETTINGS_2 "  Change",ImVec2(-1,0)))
                {
                    OpenTool("SetHazardSettings");
                }
            }
        }
        ImGui::EndChild();
        EndDrawer();
        return;
    }
    FHLanguageSettingsUI();
    FHUI::SectionHeader("Appearance");
    int t = FHSegmented("##theme",{ICON_LC_SUN "  Light",ICON_LC_MOON "  Dark"},FHUI::IsLight()? 0 : 1);
    if(t >= 0 && (t == 0) != FHUI::IsLight())
    {
        m_Window->Command(std::string("UITheme(\"") + (t == 0? "light" : "dark") + "\")");
    }
    ImGui::Spacing();
    FHFieldLabel("Ribbon","The buttons of the tabs at the top: over the map after a click on a tab, or always there",false);
    const int rb = FHSegmented("##ribbon",{"Opens when needed","Always open"},RibbonPinned()? 1 : 0);
    if(rb >= 0 && (rb == 1) != RibbonPinned()) m_Window->Command(std::string("UIRibbon(") + (rb == 1? "true" : "false") + ")");
    ImGui::Spacing();
    FHFieldLabel("Interface size","Smaller shows more of the map",false);
    // M is compact: most room for the map
    static const float sizes[] = {0.62f,0.75f,0.9f,1.05f,1.3f};
    int cur = 1;
    for(int i = 0; i < 5; i++)
    {
        if(std::fabs(sizes[i] - UIScale()) < 0.04f)
        {
            cur = i;
        }
    }
    int ns = FHSegmented("##uisize",{"XS","M","L","XL","XXL"},cur);
    if(ns >= 0 && ns != cur)
    {
        SetUIScale(sizes[ns]);
    }
    FHDesktopSettingsUI();
    FHDataFilesSettingsUI();
    if(FHUI::BeginSection("##set3Dview",ICON_LC_BOX,"3D view",nullptr,false))
    {
    {
        FHTerrain & terr = m_Window->GetMapWidget()->Terrain();
        FHFieldLabel("Terrain","The heights of the 3D view: flat, open terrain tiles (AWS Terrain Tiles, global, no account), the Copernicus 30 m elevation of FastHazard (with your account), or a raster layer of the map (an elevation model of your own)",false);
        int src = FHSegmented("##terrain",{"Flat","Open terrain","Copernicus 30 m","Raster layer"},terr.source);
        if(src == FHTerrain::Layer && src != terr.source)
        {
            // a raster of the map: the one chosen before, else the first
            std::string pick = terr.layer;
            if(pick.empty())
            {
                for(const auto & ly : m_Window->Layers())
                {
                    std::shared_ptr<DataItem> di = GetDataCatalog().Find(ly->GetName());
                    if(di && di->As<GeoMapf>()) { pick = ly->GetName(); break; }
                }
            }
            if(pick.empty()) Message("No raster","Add an elevation model (a raster) to the map first",2);
            else UseLayerAsTerrain(pick);
        }else if(src >= 0 && src != terr.source)
        {
            if(src == FHTerrain::Copernicus && !FHAccessProblem("the Copernicus terrain",FHAccessNeed::Data).empty())
            {
                Message("Not signed in",FHAccessProblem("the Copernicus terrain",FHAccessNeed::Data),2);
            }else
            {
                terr.source = src;
                terr.source_auto = false;
                GeneralSettingsManager::getInstance().setSetting<std::string>("Terrain3D",std::to_string(src));
            }
        }
        if(terr.source == FHTerrain::Layer)
        {
            ImGui::SetNextItemWidth(-1);
            if(ImGui::BeginCombo("##terrlayer",terr.layer.c_str()))
            {
                for(const auto & ly : m_Window->Layers())
                {
                    std::shared_ptr<DataItem> di = GetDataCatalog().Find(ly->GetName());
                    if(!di || !di->As<GeoMapf>()) continue;
                    if(ImGui::Selectable(ly->GetName().c_str(),ly->GetName() == terr.layer)) UseLayerAsTerrain(ly->GetName());
                }
                ImGui::EndCombo();
            }
            FHUI::Tooltip("The raster that gives the heights (an elevation model in meters). It stays on the map as it is drawn, with its colors and hillshade, and the 3D view follows when it is edited. Also: the menu of the layer, Heights of the 3D view.");
        }
        if(ImGui::Checkbox("Land beyond the detailed area",&terr.wide_area))
        {
            GeneralSettingsManager::getInstance().setSetting<std::string>("Terrain3DWide",terr.wide_area? "1" : "0");
        }
        FHUI::Tooltip("A tilted 3D view also shows the land beyond the detailed area, at less detail, up to the horizon. The layers are drawn twice then: switch it off on a slow computer.");
        if(terr.source != FHTerrain::Off)
        {
            FHFieldLabel("Height exaggeration","",false);
            ImGui::SetNextItemWidth(-1);
            if(ImGui::SliderFloat("##exag",&terr.exaggeration,0.5f,5.0f,"%.1f x"))
            {
                GeneralSettingsManager::getInstance().setSetting<std::string>("TerrainExaggeration",std::to_string(terr.exaggeration));
            }
            std::string st = terr.Status();
            if(!st.empty())
            {
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(st.rfind("Loading",0) == 0? c.text_secondary : c.warning,"%s",st.c_str());
                ImGui::PopTextWrapPos();
            }
            if(terr.source == FHTerrain::Open)
            {
                FHUI::TextSecondary("Terrain Tiles on AWS (open data): SRTM, GMTED2010, ETOPO1, national elevation models; attribution required.");
            }
        }
    }
        FHUI::EndSection();
    }
    //where things are on disk
    if(FHUI::BeginSection("##setFiles",ICON_LC_FOLDER,"Files",nullptr,false))
    {
    {
        auto folder_row = [&](const char * label, const std::string & path, const char * about)
        {
            ImGui::PushID(label);
            ImGui::TextUnformatted(label);
            FHUI::Tooltip(about);
            float bw = ImGui::GetFrameHeight();
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw - 8.0f * s);
            ImGui::TextColored(c.text_secondary,"%s",path.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - bw);
            if(fhplatform::Caps().real_files && FHUI::IconButton(ICON_LC_FOLDER_OPEN,"Open the folder",false,bw))
            {
                std::error_code ec;
                std::filesystem::create_directories(std::filesystem::is_directory(path,ec) || std::filesystem::path(path).extension().empty()? std::filesystem::path(path) : std::filesystem::path(path).parent_path(),ec);
                FHRevealFile(path);
            }
            ImGui::PopID();
        };
        std::string wd = GetUIScriptHost().get_working_dir? GetUIScriptHost().get_working_dir() : std::string();
        folder_row("Runs of models and tools",CLIRunRoot(),"Every run of a hazard model or a tool gets its own folder here (inputs that were downloaded, results, the log); the Runs panel opens them");
        if(ImGui::SmallButton("Change the folder of the runs..."))
        {
            m_FilePicker.working_dir_hint = wd;
            m_FilePicker.on_reveal = [this](const std::string & p){ m_Window->Command("RevealInExplorer(" + ScriptQuote(p) + ")"); };
            m_FilePicker.on_confirm = [this](const std::string & dir)
            {
                GetCommandLineSettings().run_dir = dir;
                GeneralSettingsManager::getInstance().setSetting<std::string>("RunsFolder",dir);
                Message("Folder of the runs",dir,1);
            };
            m_FilePicker.OpenPicker(FHFileBrowser::Mode::OpenFolder,"Folder of the runs",CLIRunRoot());
        }
        folder_row("Working folder of scripts",wd.empty()? std::string("(the folder of the program)") : wd,"File names in scripts and in the console are in this folder, and results that scripts save go here; set it under the script editor or with SetScriptWorkingDir");
        folder_row("Data in memory",std::string("Not on disk until saved (Data panel, or Export in the menu of a layer)"),"Data that is loaded, downloaded for the map or made by tools is kept in memory and listed in the Data panel");
        folder_row("Settings and crash reports",getExecutableDirectory(),"settings.ini with the settings of the program, the history of the runs, and crash_<time>.txt when the program stopped unexpectedly");
    }
        FHUI::EndSection();
    }
    DrawStorageSettings();
    FHUI::SectionListEnd();
    FHUI::SectionHeader("About");
    ImGui::TextColored(c.text_secondary,"FastHazard  %d tools, %d data types",(int)(GetToolRegistry().All().size()),(int)(DataTypeRegistry::Get().All().size()));
    ImGui::TextColored(c.text_secondary,"Data folder: %s",FHUI::DataFolder().c_str());
    ImGui::EndChild();
    EndDrawer();
}

// the credentials of other services: what is set, where it comes from, and a field to set it
void FHShell::DrawCredentials()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    auto status_line = [&](const FHCredentialStatus & st)
    {
        if(st.set)
        {
            ImGui::TextColored(c.success,"%s",ICON_LC_CIRCLE_CHECK);
            ImGui::SameLine();
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"%s (%s)",st.detail.c_str(),st.source.c_str());
            ImGui::PopTextWrapPos();
        }else
        {
            ImGui::TextColored(c.text_disabled,"%s  Not set",ICON_LC_CIRCLE);
        }
    };
    auto test_line = [&](const char * which)
    {
        FHCredTest & t = CredTest();
        std::lock_guard<std::mutex> l(t.m);
        if(t.which != which) return;
        if(t.busy)
        {
            FHUI::Spinner(ImGui::GetFontSize() * 0.35f);
            ImGui::SameLine();
            ImGui::TextColored(c.text_secondary,"Testing...");
        }else if(!t.msg.empty())
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(t.ok? c.success : c.error,"%s  %s",t.ok? ICON_LC_CIRCLE_CHECK : ICON_LC_CIRCLE_ALERT,t.msg.c_str());
            ImGui::PopTextWrapPos();
        }
    };
    auto start_test = [](const char * which)
    {
        FHCredTest & t = CredTest();
        {
            std::lock_guard<std::mutex> l(t.m);
            if(t.busy) return;
            t.busy = true;
            t.which = which;
            t.msg.clear();
        }
        FHCredentialTest(which,[](bool ok, std::string msg)
        {
            FHCredTest & t = CredTest();
            std::lock_guard<std::mutex> l(t.m);
            t.busy = false;
            t.ok = ok;
            t.msg = msg;
        });
    };
    float hw = (ImGui::GetContentRegionAvail().x - 6.0f * s) * 0.5f;

    //the FastHazard account
    FHUI::SectionHeader("FastHazard account");
    {
        UserSession u = GetSessionManager().Current();
        FHCredentialStatus st;
        st.set = u.signed_in;
        st.detail = u.key_only? "an API key" : u.username;
        st.source = u.key_only? "command line" : (u.cli_key.empty()? "signed in, no model key" : "signed in");
        status_line(st);
        FHUI::TextSecondary("The hazard models, the elevation of Copernicus 30 m for the 3D view and the downloads of FastHazard.");
        if(FHUI::SecondaryButton(ICON_LC_CIRCLE_USER "  Account",ImVec2(-1,0))) m_SettingsTab = 1;
    }

    //the Copernicus Data Space: OAuth client (processing) and account (downloads of scenes)
    FHUI::SectionHeader("Copernicus Data Space: OAuth client");
    {
        status_line(FHCopernicusClientStatus());
        FHUI::TextSecondary("Sentinel-1 and Sentinel-2 for an area (Copernicus data for an area, Copernicus + AI model). Free: dataspace.copernicus.eu, your account > OAuth clients > create.");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##copid","client id",&m_CredCopId);
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##copsecret","client secret",&m_CredCopSecret,ImGuiInputTextFlags_Password);
        if(FHUI::SecondaryButton(ICON_LC_CHECK "  Use",ImVec2(hw,0)) && !m_CredCopId.empty() && !m_CredCopSecret.empty())
        {
            FHCopernicusClientSet(m_CredCopId,m_CredCopSecret,m_CredRemember);
            m_CredCopSecret.clear();
            start_test("copernicus");
        }
        ImGui::SameLine(0,6.0f * s);
        if(FHUI::SecondaryButton(ICON_LC_PLUG "  Test",ImVec2(hw,0))) start_test("copernicus");
        test_line("copernicus");
        if(FHCopernicusClientStatus().source != "" && FHCopernicusClientStatus().source.rfind("variables",0) != 0 && ImGui::SmallButton("Forget the OAuth client")) FHCopernicusClientForget();
    }
    FHUI::SectionHeader("Copernicus Data Space: account");
    {
        status_line(FHCdseAccountStatus());
        FHUI::TextSecondary("Downloads of whole scenes of the Copernicus catalog (Satellites and catalogs, STAC). Searching is open.");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##cdseuser","e-mail",&m_CredCdseUser);
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##cdsepw","password",&m_CredCdsePw,ImGuiInputTextFlags_Password);
        if(FHUI::SecondaryButton(ICON_LC_CHECK "  Use##cdse",ImVec2(hw,0)) && !m_CredCdseUser.empty() && !m_CredCdsePw.empty())
        {
            FHCdseAccountSet(m_CredCdseUser,m_CredCdsePw,m_CredRemember);
            m_CredCdsePw.clear();
            start_test("cdse");
        }
        ImGui::SameLine(0,6.0f * s);
        if(FHUI::SecondaryButton(ICON_LC_PLUG "  Test##cdse",ImVec2(hw,0))) start_test("cdse");
        test_line("cdse");
        if(FHCdseAccountStatus().source != "" && FHCdseAccountStatus().source.rfind("variables",0) != 0 && ImGui::SmallButton("Forget the account")) FHCdseAccountForget();
    }
    ImGui::Spacing();
    ImGui::Checkbox("Remember on this computer",&m_CredRemember);
    FHUI::Tooltip("Kept in settings.ini next to the program, as plain text; otherwise for this session only. Environment variables (FH_CDSE_CLIENT_ID, FH_CDSE_CLIENT_SECRET, FH_CDSE_USER, FH_CDSE_PASSWORD) are used when nothing is set here.");

    //the keys of the agent
    FHUI::SectionHeader("Agent: keys of the providers");
    DrawAgentCredentials();

    //services without credentials
    FHUI::SectionHeader("Open services (no credentials)");
    ImGui::PushTextWrapPos(0);
    const char * open[][2] = {
        {"Esri World Imagery and other background maps","the background maps (their terms of use apply)"},
        {"AWS Open Data: Terrain Tiles, Sentinel-2 COGs, Copernicus DEM","open terrain of the 3D view, satellites and catalogs"},
        {"Microsoft Planetary Computer","satellites and catalogs (its access tokens are fetched by the program)"},
        {"Open-Meteo, GloFAS and other open data","weather, forecasts and discharge"},
    };
    for(auto & o : open)
    {
        ImGui::TextUnformatted(o[0]);
        ImGui::TextColored(c.text_secondary,"   %s",o[1]);
    }
    ImGui::PopTextWrapPos();
}

// --- search -------------------------------------------------------------------------------------------------------------

void FHShell::DrawSearch()
{
    const FHUI::Palette & c = FHUI::Colors();
    if(!BeginDrawer("Search",ICON_LC_SEARCH))
    {
        EndDrawer();
        return;
    }
    if(m_Drawer == Drawer::Search && ImGui::IsWindowAppearing() && !m_DrawerKeptFocus)
    {
        ImGui::SetKeyboardFocusHere();
    }
    FHUI::SearchField("##gsearch2",m_GlobalSearch,"Search tools, functions, data");
    ImGui::Spacing();
    ImGui::BeginChild("##results");
    if(m_GlobalSearch.empty())
    {
        ImGui::TextColored(c.text_secondary,"Type to search");
        ImGui::EndChild();
        EndDrawer();
        return;
    }
    int n = 0;
    std::vector<const ToolInfo *> tools = GetToolRegistry().Search(m_GlobalSearch);
    if(!tools.empty())
    {
        FHUI::SectionHeader(("Tools (" + std::to_string(tools.size()) + ")").c_str());
        for(size_t i = 0; i < tools.size() && i < 8; i++)
        {
            ImGui::PushID(tools[i]->id.c_str());
            std::string top = tools[i]->category.substr(0,tools[i]->category.find('/'));
            if(FHUI::ListRow(ICON_LC_WRENCH,(tools[i]->name.empty()? tools[i]->id : tools[i]->name).c_str(),top.c_str()))
            {
                OpenTool(tools[i]->id);
            }
            ImGui::PopID();
            n++;
        }
        if(tools.size() > 8 && ImGui::SmallButton("All tools..."))
        {
            m_ToolSearch = m_GlobalSearch;
            m_ToolCategory.clear();
            ShowDrawer(Drawer::ToolList);
        }
    }
    std::vector<std::shared_ptr<DataItem>> data = GetDataCatalog().Search(m_GlobalSearch);
    if(!data.empty())
    {
        FHUI::SectionHeader(("Data (" + std::to_string(data.size()) + ")").c_str());
        for(size_t i = 0; i < data.size() && i < 6; i++)
        {
            ImGui::PushID(data[i]->Name().c_str());
            if(FHUI::ListRow(FHKindIcon(data[i]->Kind()),data[i]->Name().c_str(),data[i]->TypeName().c_str()))
            {
                m_SelectedData = data[i]->Name();
                ShowDrawer(Drawer::Catalog);
            }
            ImGui::PopID();
            n++;
        }
    }
    std::vector<const FHRefFunction *> fns;
    std::string last;
    for(const FHRefFunction & f : FHFunctions())
    {
        if(f.name != last && FHMatches(f.name + " " + f.group,m_GlobalSearch))
        {
            fns.push_back(&f);
            last = f.name;
        }
    }
    if(!fns.empty())
    {
        FHUI::SectionHeader(("Script functions (" + std::to_string(fns.size()) + ")").c_str());
        for(size_t i = 0; i < fns.size() && i < 8; i++)
        {
            ImGui::PushID(fns[i]->decl.c_str());
            if(FHUI::ListRow(ICON_LC_SQUARE_FUNCTION,fns[i]->name.c_str(),fns[i]->group.c_str()))
            {
                m_RefKind = "functions";
                m_RefDetail = fns[i]->decl;
                ShowDrawer(Drawer::Reference);
            }
            ImGui::PopID();
            n++;
        }
    }
    if(n == 0)
    {
        ImGui::TextColored(c.text_secondary,"Nothing found");
    }
    ImGui::EndChild();
    EndDrawer();
}



// --- storage: the caches on disk -----------------------------------------------------------------------------------------

namespace
{

// the sizes of the caches, measured in the background (the tile cache can hold a hundred thousand files)
struct FHStorageState
{
    std::mutex mutex;
    std::vector<fhcache::Usage> usage;
    bool measuring = false;
    bool clearing = false;
    double measured_at = -1.0;     // the time of the interface of the last measurement
};

FHStorageState & FHStorage()
{
    static FHStorageState s;
    return s;
}

void FHStorageMeasure()
{
    FHStorageState & st = FHStorage();
    {
        std::lock_guard<std::mutex> l(st.mutex);
        if(st.measuring) return;
        st.measuring = true;
    }
    bool started = FHRunInBackground([]()
    {
        std::vector<fhcache::Usage> u;
        for(const fhcache::Kind & k : fhcache::Kinds()) u.push_back(fhcache::Measure(k));
        FHStorageState & s2 = FHStorage();
        std::lock_guard<std::mutex> l(s2.mutex);
        s2.usage = u;
        s2.measuring = false;
    },"measuring the caches");
    if(!started)
    {
        std::lock_guard<std::mutex> l(st.mutex);
        st.measuring = false;
    }
}

} // namespace

void FHShell::DrawStorageSettings()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!FHUI::BeginSection("##setStorage",ICON_LC_HARD_DRIVE,"Storage",nullptr,false)) return;
    FHStorageState & st = FHStorage();
    std::vector<fhcache::Usage> usage;
    bool measuring = false, clearing = false;
    {
        std::lock_guard<std::mutex> l(st.mutex);
        usage = st.usage;
        measuring = st.measuring;
        clearing = st.clearing;
    }
    // measured while the section is seen, at most every 10 seconds
    double now = ImGui::GetTime();
    if(!measuring && !clearing && (st.measured_at < 0.0 || now - st.measured_at > 10.0))
    {
        st.measured_at = now;
        FHStorageMeasure();
    }
    std::vector<fhcache::Kind> kinds = fhcache::Kinds();
    uint64_t total = 0;
    for(const fhcache::Usage & u : usage) total += u.bytes;
    if(usage.empty()) ImGui::TextColored(c.text_secondary,"Measuring...");
    else ImGui::TextColored(c.text_secondary,"%s in caches and temporary files%s",fhcache::SizeText(total).c_str(),clearing? " (clearing...)" : "");

    // the files of the layers and the data that are open stay, with the display caches of the open large layers
    auto clear = [this](std::vector<fhcache::Kind> which)
    {
        std::set<std::string> use;
        for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
        {
            if(!l) continue;
            for(const std::string & f : l->GetFileNames()) if(!f.empty()) use.insert(fhcache::Norm(f));
        }
        for(const std::shared_ptr<DataItem> & it : GetDataCatalog().Items())
        {
            if(it && !it->Source().empty()) use.insert(fhcache::Norm(it->Source()));
        }
        {
            std::lock_guard<std::mutex> l(FHStorage().mutex);
            FHStorage().clearing = true;
        }
        bool started = FHRunInBackground([this, which, use]()
        {
            fhcache::Usage freed;
            for(const fhcache::Kind & k : which)
            {
                fhcache::Usage u = fhcache::Clear(k,use);
                freed.bytes += u.bytes;
                freed.files += u.files;
            }
            {
                std::lock_guard<std::mutex> l(FHStorage().mutex);
                FHStorage().clearing = false;
            }
            UIPost([this, freed]()
            {
                Message("Caches cleared",fhcache::SizeText(freed.bytes) + " in " + std::to_string(freed.files) + " files (files in use are kept)",1);
                FHStorage().measured_at = -1.0;
            });
        },"clearing the caches");
        if(!started)
        {
            std::lock_guard<std::mutex> l(FHStorage().mutex);
            FHStorage().clearing = false;
        }
    };

    float bw = ImGui::GetFrameHeight();
    for(size_t i = 0; i < kinds.size(); i++)
    {
        const fhcache::Kind & k = kinds[i];
        ImGui::PushID((int)(i));
        ImGui::TextUnformatted(k.title.c_str());
        FHUI::Tooltip(k.about.c_str());
        std::string size = i < usage.size()? fhcache::SizeText(usage[i].bytes) + ", " + std::to_string(usage[i].files) + " files" : std::string("measuring...");
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::TextColored(c.text_secondary,"%s",size.c_str());
        ImGui::PopFont();
        // the limit of the kind, in MB; beyond it the oldest files go when they are not in use
        {
            int mb = (int)(fhcache::LimitMB(k.key));
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 2.0f * bw - 8.0f * s - 110.0f * s);
            ImGui::SetNextItemWidth(100.0f * s);
            if(ImGui::InputInt("##limit",&mb,50,250))
            {
                mb = std::max(10,std::min(mb,1024 * 1024));
                fhcache::SetLimitMB(k.key,(uint64_t)(mb));
                GeneralSettingsManager::getInstance().setSetting<std::string>("CacheLimitMB_" + k.key,std::to_string(mb));
            }
            if(ImGui::IsItemDeactivatedAfterEdit()) fhcache::RequestTrim();
            FHUI::Tooltip(("Limit of " + k.title + " in MB (default " + std::to_string(fhcache::DefaultLimitMB(k.key)) + "). It can be exceeded while the files are in use; the oldest files beyond it go in the background when they are no longer needed, and on closing.").c_str());
        }
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 2.0f * bw - 4.0f * s);
        std::string folder = fhcache::Utf8(!k.folders.empty()? k.folders[0] : k.top_files[0]);
        if(fhplatform::Caps().real_files && FHUI::IconButton(ICON_LC_FOLDER_OPEN,("Open the folder: " + folder).c_str(),false,bw))
        {
            std::error_code ec;
            std::filesystem::create_directories(fhcache::FromUtf8(folder),ec);
            FHRevealFile(folder);
        }
        ImGui::SameLine(0,4.0f * s);
        ImGui::BeginDisabled(clearing);
        if(FHUI::IconButton(ICON_LC_TRASH_2,("Clear: " + k.title + " (files in use are kept)").c_str(),false,bw))
        {
            clear({k});
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(clearing);
    if(FHUI::SecondaryButton(ICON_LC_TRASH_2 "  Clear all caches and temporary files",ImVec2(-1,0)))
    {
        clear(kinds);
    }
    ImGui::EndDisabled();
    FHUI::Tooltip("Files in use are kept: open layers and their display caches, open data");
    bool on_exit = GeneralSettingsManager::getInstance().getSetting<std::string>("ClearCachesOnExit","0") == "1";
    if(ImGui::Checkbox("Clear them when FastHazard closes",&on_exit))
    {
        GeneralSettingsManager::getInstance().setSetting<std::string>("ClearCachesOnExit",on_exit? "1" : "0");
    }
    FHUI::Tooltip("All caches and temporary files go when the program closes (display caches of large files are then made again when they are opened)");
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(c.text_disabled,"Each kind keeps to its limit (MB, by default 1 GB in all). Beyond it, and for display caches not used for 30 days and tiles and temporary files older than 14 days, the oldest files go in the background: at the start, every few minutes, when a large file is closed and on closing. Files in use are kept until they are no longer needed.");
    ImGui::PopTextWrapPos();
    FHUI::EndSection();
}

#endif
