#ifndef FHOPTIONS_H
#define FHOPTIONS_H

#include "../common/defines.h"

inline void AddFHCLOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version","Prints the version and compilation date",0,{},{},false);
    g_parser.AddOption("help","Prints the command line options",0,{},{},false);
    g_parser.AddOption("helpfull","Prints the command line options, and descriptions of all other parameters",0,{},{},false);

    g_parser.AddOption("calc","Executes a calculation statement",1,{"STRING"},{"The script file to be opened and executed"},false);
    g_parser.AddOption("gui","Open the gui",0,{},{},false);
    g_parser.AddOption("nosplash","Does nothing any more (there is no splash screen); kept for shortcuts and links that have it",0,{},{},false);
    g_parser.AddOption("models_in_app","Runs the hazard models inside FastHazard, in its memory, instead of as programs of their own",0,{},{},false);
    g_parser.AddOption("run","Runs a script when the application has started, and closes it when the script is done (exit code 0 when it ended well, 1 when it failed). File names in the script are relative to the folder of the script",1,{"STRING"},{"The script file to be opened and executed"},false);
    g_parser.AddOption("open","Opens a scenario of fastflood.org when the application has started: its link (https://global.fastflood.org/...?modelid=..., fasthazard://open?modelid=...) or id. It is shown first, it runs only when asked",1,{"STRING"},{"The link or id of the scenario"},false);
    g_parser.AddOption("registerlinks","Makes this program open the links fasthazard://open?modelid=... of the website (for this user), and quits",0,{},{},false);
    g_parser.AddOption("noquit","With -run: keep the application open after the script is done",0,{},{},false);
    g_parser.AddOption("verbose","Verbose message output",0,{},{},false);
    g_parser.AddOption("cores","Number of cpu cores to utilize",1,{"INT"},{"The number of cores to utilize"},false);
    g_parser.AddOption("key","API access token",1,{"STRING"},{"The API Access token to be used in verification of data access or local simulation"},false);

}


#endif // FHOPTIONS_H
