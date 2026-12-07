#ifndef SCRIPTPREPROCESSOR_H
#define SCRIPTPREPROCESSOR_H

#include "string"
#include "vector"
#include "regex"
#include "../io/extensionprovider.h"
#include "../util/stringutil.h"

inline static std::string BeautifyScript(std::string script)
{

    //style example:
    //
    //
    //
    //void main(type arg1, type<subtype> arg2 = {"a","b","c"}, ...)
    //{
    //  float a = arg1;
    //
    //  if(a < 3)
    //  {
    //      for(int i = 0; i < 10; i++)
    //      {
    //          a = a + 1;
    //      }
    //  }
    //
    //  return a;
    //}

    //removal of unneccesary empty lines
    //addition of empty lines before if, for, while and other control statements that are not directly nested
    //addition of newline after ";", "for(...)", after a function header, before and afer "{","}",class, namespace and enum, with exception of list initialization which can be detected by the absence of any ";" (other scopes without a ; will similarly be minimized but thats okey
    //removal of unneccesary spaces
    //addition of spaced in some places such as after comma in function arguments,between comparison operator and arguments,between different elements of for loop
    //right indentation, one tab per nested scope

    //how we achieve this:
    //simplistic, and probably with some faults, but good enough for all my use-cases so far
    //go through the code character by character, and check
    //1: when multiple spaces, reduce to 1
    //2: keep track of indentation requirements through the net amount of non-quated opening brackets
    //3: check for each opening bracket where the associated closing bracket is, and if there is a statement in-between
    //4: when multiple new-lines, reduce to 1
    //5: detect for loop as  for(..;..;..), get items, trim, and style

    //it also prevents some unicode confusion
    //word uses U+201C and U+201D left and right quotation marks.
    //we want to instead use U+0022, which is the normal neutral quotation mark
    //and U+2001, U+2002 and U+2003 should all be normal space (U+0020), instead of em space, em quad space etc..

    script = string_replace(script,"\u201D","\"");
    script = string_replace(script,"\u202D","\"");
    script = string_replace(script,"\u2003"," ");
    script = string_replace(script,"\u2002"," ");
    script = string_replace(script,"\u2001"," ");

    //remove all newline (except for comment lines) and spaces that are more than one
    //within our scripting language, this allows for easier processing
    //there is an exception later we must account for, which is the switch statements, which are dependent on formatting with tabs
    std::regex rews("\\s+");
    std::regex rewnl("\\r?\\n");

    bool is_quote_0 = false;
    bool is_commentline = false;
    bool is_commentlong0 = false;
    for(int i = 0; i < script.size();i++)
    {
        std::string si;
        si.push_back(script.at(i));
        std::string next = std::string("-");
        bool has_next = true;
        if( i == script.size()-1)
        {
            has_next = false;
        }else
        {
            next = std::string(script.substr(i+1,1));
        }
        if(si == "\"")
        {
            is_quote_0 = !is_quote_0;
        }

        if((std::regex_match(si,rewnl) || si == "\n" || si == "\r\n")&& !is_quote_0)
        {
            if(!is_commentline && !is_commentlong0)
            {
                script.erase(i,1);
                script.insert(i," ");
            }
            is_commentline = false;

        }
        if((std::string(si) == std::string("/") && std::string(next) == std::string("/")) && !is_quote_0)
        {
            is_commentline = true;
        }
        if((std::string(si) == std::string("/")  && std::string(next)  == std::string("*")) && !is_quote_0)
        {
            is_commentlong0 = true;
        }
        if((std::string(si) == std::string("*") && std::string(next) == std::string("/")) && is_commentlong0)
        {
            is_commentlong0 = false;
        }
    }

    //remove newlines, replace with spaces
    //script.replace(rewnl," ");

    //remove any space that is more than one in sequence, and not within quotes
    bool is_quote_1 = false;
    bool last_space = false;
    bool this_space = false;
    for(int i = 0; i < script.size();i++)
    {
        std::string si;
        si.push_back(script.at(i));
        if(si == "\"")
        {
            is_quote_1 = !is_quote_1;
        }
        if(std::regex_match(si,rews) && !(std::regex_match(si,rewnl) || si == "\n" || si == "\r\n"))
        {
            this_space = true;
        }else
        {
            this_space = false;
        }
        if((!is_quote_1) && (this_space && last_space))
        {
            script.erase(i,1);
            i -=1;
        }
        last_space = this_space;
    }
    bool is_quote = false;
    bool is_for = false;
    bool is_switch = false;
    bool assign_bracket = false;
    int brackets_since_assign = 0;
    bool is_comment = false;
    bool is_commentlong = true;
    int bracket_count = 0;
    int scope_count = 0;
    std::vector<int> scope_end_index;
    std::vector<bool> scope_end_index_contains_expression;
    int length_change = 0;

    FF::cout << script << std::endl;
    FF::cout << std::endl;

    //first replace all non-standard versions of white-space and newline with standard ones

    int i = 0;
    while(i < script.size())
    {
        std::string chari = script.substr(i,1);
        int length_remain = script.size() - i;

        int length_prev_change = 0;
        int length_next_change = 0;
        int jumplength = 0;
        bool jumpword = false;
        std::string token;
        int token_length = 0;

        std::string next;
        std::string prev;
        bool has_prev = true;
        bool has_next = true;
        if(i == 0)
        {
            has_prev = false;
        }else
        {
            prev = script.substr(i-1,1);
        }
        if( i == script.size()-1)
        {
            has_next = false;

        }else
        {

            next = script.substr(i+1,1);
        }

        for(int j = i; j < script.size(); j++)
        {
            std::string charj = script.substr(j,1);
            std::string t; t = t + charj;
            if(std::regex_match(t,rews) || charj == "=" || charj == " " || charj == "!" ||
                    charj == "@" || charj == "#" || charj == "$" ||
                    charj == "%" || charj == "^" || charj == "&" ||
                charj == "*" || charj == "(" || charj == ")" ||
                        charj == "{" || charj == "}" || charj == "[" ||
                        charj == "]" || charj == "erase(" || charj == "\"" ||
                        charj == "<" || charj == ">" || charj == "!" ||
                        charj == "\\" || charj == "|" || charj == "/" ||
                        charj == "," || charj == "." || charj == "+" ||
                        charj == "~" || charj == "`" || charj == ";"
                    || j == script.size() -1)
            {
                if(j == i)
                {
                    token_length =1;
                    token = chari;

                }else
                {
                }

                break;
            }else
            {
                token_length += 1;
                token += charj;
            }
        }

        if(token_length > 1)
        {
            if( i + token_length == script.size()-1)
            {
                has_next = false;

            }else
            {

                next = script.at(i+token_length);
            }
        }
        jumplength = token_length;
        jumpword = true;
        if(chari == "\"")
        {
            is_quote = !is_quote;
        }
        if(!is_quote)
        {
            if(chari == "/" && has_next && next == "/")
            {
                script.insert(i-1,"\n");
                length_prev_change += 1;
                i = i +1;
            }
            if(chari == "/" && has_next && next == "/" && !is_comment)
            {
                is_comment = true;
                is_commentlong = false;
            }
            if(chari == "/" && has_next && next == "*" && !is_comment)
            {
                is_comment = true;
                is_commentlong = true;

            }
            if(is_comment && is_commentlong)
            {
                if(chari == "*" && has_next && next == "/")
                {
                    is_comment = false;
                    is_commentlong = false;

                }
            }


            if(token =="\n")
            {
                //do nothing for now
                if(is_comment && !is_commentlong)
                {
                    is_comment = false;
                }

                if(has_next && (next == " " || next == "\t"))
                {
                    script.erase(i+1,1);
                    length_change -= 1;
                    if(i == script.size()-1)
                    {
                        has_next = false;
                    }else
                    {
                        next = script.at(i+1);
                    }

                }


                //add proper number of tabs
                for(int k = 0; k < scope_count; k++)
                {
                    script.insert(i+token_length + length_next_change,"\t");
                    length_next_change += 1;
                }
                length_change += scope_count;
                jumplength += scope_count;


            }

            if(!is_comment)
            {
                if(chari == "(")
                {
                    if(is_for && !is_comment)
                    {
                        bracket_count += 1;
                    }

                }
                if(chari == ")")
                {
                    if(is_for && !is_comment)
                    {
                        bracket_count -= 1;
                        if(bracket_count == 0)
                        {
                            is_for = false;
                        }
                        bracket_count = std::max(0,bracket_count);
                    }
                }
            }


            if(!is_comment)
            {
                if(chari == "{")
                {
                    FF::cout << "bracket " << has_prev << " " << prev << std::endl;
                    //if the previous is a closing bracket ")", we have to add a newline and some tabs

                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }
                    //check if previous characters are newlines, otherwise add them
                    if(has_prev && prev == ")")
                    {


                        script.insert(i,"\n");
                        length_prev_change += 1;
                        i = i +1;

                        for(int k = 0; k < scope_count; k++)
                        {
                            script.insert(i,"\t");
                            length_prev_change += 1;
                            i = i+1;
                        }
                        length_change += 1 + scope_count;

                    }
                    //add a scope level, and indent level

                    scope_count += 1;
                    //find the closing bracket for this one, and keep track if there is a statement in-between

                    //add a newline with the proper number of tabs

                    if(!(has_prev && prev == "="))
                    {
                        if(assign_bracket)
                        {
                            brackets_since_assign += 1;
                        }
                        //add newline with propert number of tabs
                        script.insert(i+token_length,"\n");
                        length_next_change +=1;
                        for(int k = 0; k < scope_count; k++)
                        {
                            script.insert(i+token_length + length_next_change,"\t");
                            length_next_change += 1;
                        }
                        length_change += 1 + scope_count;
                        jumplength += 1 + scope_count;
                    }else
                    {
                        assign_bracket = true;
                        brackets_since_assign = 0;
                    }

                }
                if(token == "}")
                {
                    //add a newline with the propert number of tabs
                    //and another newline with the proper number of tabs

                    bool dont_newline = false;
                    if(assign_bracket)
                    {
                        brackets_since_assign -= 1;
                        if(brackets_since_assign == 0)
                        {
                             dont_newline = true;
                             assign_bracket = false;
                        }
                        brackets_since_assign = std::max(0,brackets_since_assign);
                    }
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                    if(has_next && next == " ")
                    {
                        script.erase(i+1,1);
                        length_change -= 1;
                        if(i == script.size()-1)
                        {
                            has_next = false;
                        }else
                        {
                            next = script.at(i+1);
                        }

                    }



                    if(!dont_newline)
                     {
                        script.insert(i,"\n");
                        length_prev_change += 1;
                        i = i +1;
                        for(int k = 0; k < scope_count-1; k++)
                        {
                            script.insert(i,"\t");
                            length_prev_change += 1;
                            i = i+1;
                        }

                        scope_count -= 1;
                        scope_count = std::max(0,scope_count);

                        //add newline with propert number of tabs
                        script.insert(i+token_length,"\n");
                        length_next_change +=1;
                        for(int k = 0; k < scope_count-1; k++)
                        {
                            script.insert(i+token_length + length_next_change,"\t");
                            length_next_change += 1;
                        }
                        length_change += 1 + scope_count-1;
                        jumplength += 1 + scope_count-1;
                    }
                }
                if(token== "class" || token== "enum" || token== "namespace " || token== "else" || token== "try" || token== "catch"|| token== "do")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                    //remove any spaces and newlines
                    //add one newline
                    //check if next character is opening brace
                    //add one newline
                    script.insert(i+token_length,"\n");
                    length_next_change +=1;
                    for(int k = 0; k < scope_count; k++)
                    {
                        script.insert(i+token_length + length_next_change,"\t");
                        length_next_change += 1;
                    }
                    length_change += 1 + scope_count;
                    jumplength += 1 + scope_count;

                }
                if(token == ";")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                    if(has_next && next == " ")
                    {
                        script.erase(i+1,1);
                        length_change -= 1;
                        if(i == script.size()-1)
                        {
                            has_next = false;
                        }else
                        {
                            next = script.at(i+1);
                        }

                    }

                    //add newline with propert number of tabs
                    if(!is_for)
                    {
                        script.insert(i+token_length,"\n");
                        length_next_change +=1;
                        for(int k = 0; k < scope_count; k++)
                        {
                            script.insert(i+token_length + length_next_change,"\t");
                            length_next_change += 1;
                        }
                        length_change += 1 + scope_count;
                        jumplength += 1 + scope_count;
                    }else
                    {
                        script.insert(i+token_length," ");
                        length_next_change +=1;
                    }
                }

                if(token == "break")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                    //if next one is space, remove
                    if(has_next && next == " ")
                    {
                        script.erase(i+token_length,1);
                        if(script.size() > i+token_length)
                        {
                            next = script.at(i+token_length);
                        }else
                        {
                            has_next = false;
                        }
                         length_change -= 1;
                    }
                    //if next one is ";", keep
                    if(has_next && next == ";")
                    {

                    }else
                    {
                        script.insert(i + token_length,";");
                        length_next_change += 1;
                        jumplength += 1;
                    }
                    //add newline with propert number of tabs
                    script.insert(i +token_length + length_next_change,"\n");
                    length_next_change += 1;
                    for(int i = 0; i < scope_count; i++)
                    {
                        script.insert(i +token_length+length_next_change,"\t");
                        length_next_change += 1;
                    }
                    length_change += 1 + scope_count;
                    jumplength += 1 + scope_count;
                }
                if(token== "defeault")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                    //if next one is space, remove
                    if(has_next && next == " ")
                    {
                        script.erase(i+token_length,1);
                        if(script.size() > i+token_length)
                        {
                            next = script.at(i+token_length);
                        }else
                        {
                            has_next = false;
                        }
                         length_change -= 1;
                    }
                    //if next one is ";", keep
                    if(has_next && next == ":")
                    {

                    }else
                    {
                        script.insert(i + token_length,":");
                        length_next_change += 1;
                        jumplength += 1;
                    }
                    //add newline with propert number of tabs
                    script.insert(i +token_length + length_next_change,"\n");
                    length_next_change += 1;
                    for(int i = 0; i < scope_count; i++)
                    {
                        script.insert(i +token_length+length_next_change,"\t");
                        length_next_change += 1;
                    }
                    length_change += 1 + scope_count;
                    jumplength += 1 + scope_count;
                }
                if(token == "for")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                    //get starting parenthesis, and remove any spaces
                    is_for = true;
                }
                if(token== "while" || token== "if " || token == "else if" || token== "switch")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                    //we go directly to the closing parenthesis, check if the next character is opening braces
                    //if so, remove
                    //add newline, proper tabs, opening brace, newline, proper tabs
                }
                if(token== "return")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                }
                if(token== "switch")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                    //this one is more complex, get the full switch statement, then get the cases/defeaults within that, add spaces after
                    //then add a space before the ":", and finally a newline with proper tabs after that.

                }
                if(token== "case")
                {
                    if(has_prev && prev == " ")
                    {
                        script.erase(i-1,1);
                        i = i-1;
                        length_change -= 1;
                        if(i == 0)
                        {
                            has_prev = false;
                        }else
                        {
                            prev = script.at(i-1);
                        }

                    }

                }
            }


        }

        FF::cout << "jump token: " << is_quote << " " << is_comment << " " << is_for << " " <<  jumplength << " " << token_length << " " << token << std::endl;
        if(jumpword)
        {
           i = i + jumplength;
        }else
        {
           i++;
        }

    }

    return script;

}

#include <string>
#include <vector>
#include <cctype>

// The function that processes the input text and replaces file references.
inline std::string replaceFileReferences(
    const std::string& text,
    const std::vector<std::vector<std::string>>& fileExtensions,
    const std::vector<std::string>& functionNames)
{
    // Define possible parser states.
    enum State { Normal, InString, InChar, InLineComment, InBlockComment };
    State state = Normal;
    std::string result;
    size_t i = 0;

    while (i < text.size()) {
        if (state == Normal) {
            // Check for entering a string literal.
            if (text[i] == '"') {
                state = InString;
                result.push_back(text[i]);
                ++i;
                continue;
            }
            // Check for entering a character literal.
            if (text[i] == '\'') {
                state = InChar;
                result.push_back(text[i]);
                ++i;
                continue;
            }
            // Check for line comment start.
            if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '/') {
                state = InLineComment;
                result.append("//");
                i += 2;
                continue;
            }
            // Check for block comment start.
            if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '*') {
                state = InBlockComment;
                result.append("/*");
                i += 2;
                continue;
            }

            // When in code, check if this may be the start of a file reference.
            if (std::isalnum(text[i]) || text[i] == '_' || text[i] == '-') {
                size_t j = i;
                // Accept alphanumeric, underscore, dash, or dot characters.
                while (j < text.size() && (std::isalnum(text[j]) ||
                       text[j] == '_' || text[j] == '-' || text[j] == '.'))
                {
                    ++j;
                }
                std::string token = text.substr(i, j - i);
                // Look for the last dot in the token.
                size_t dotPos = token.rfind('.');
                if (dotPos != std::string::npos && dotPos < token.size() - 1) {
                    std::string ext = token.substr(dotPos + 1);
                    int groupIndex = -1;
                    // Search through each group of allowed extensions.
                    for (size_t g = 0; g < fileExtensions.size(); ++g) {
                        for (const auto& candidateExt : fileExtensions[g]) {
                            if (candidateExt == ext) {
                                groupIndex = static_cast<int>(g);
                                break;
                            }
                        }
                        if (groupIndex != -1)
                            break;
                    }
                    // If a matching extension is found and a corresponding function exists,
                    // replace token with functionName("token").
                    if (groupIndex != -1 && static_cast<size_t>(groupIndex) < functionNames.size()) {
                        result.append(functionNames[groupIndex] + "(\"" + token + "\")");
                        i = j;
                        continue;
                    }
                }
                // No matching file reference: just copy the token.
                result.append(token);
                i = j;
                continue;
            }
            // For any other character in normal code, simply copy it.
            result.push_back(text[i]);
            ++i;
        }
        else if (state == InString) {
            // Inside a string literal: copy until an unescaped quote is found.
            result.push_back(text[i]);
            if (text[i] == '\\' && i + 1 < text.size()) {
                result.push_back(text[i + 1]);
                i += 2;
                continue;
            }
            if (text[i] == '"') {
                state = Normal;
            }
            ++i;
        }
        else if (state == InChar) {
            // Inside a character literal: similar handling as strings.
            result.push_back(text[i]);
            if (text[i] == '\\' && i + 1 < text.size()) {
                result.push_back(text[i + 1]);
                i += 2;
                continue;
            }
            if (text[i] == '\'') {
                state = Normal;
            }
            ++i;
        }
        else if (state == InLineComment) {
            // In a line comment: copy until the end-of-line.
            result.push_back(text[i]);
            if (text[i] == '\n') {
                state = Normal;
            }
            ++i;
        }
        else if (state == InBlockComment) {
            // In a block comment: copy until the closing "*/" is encountered.
            if (text[i] == '*' && i + 1 < text.size() && text[i + 1] == '/') {
                result.append("*/");
                i += 2;
                state = Normal;
                continue;
            }
            result.push_back(text[i]);
            ++i;
        }
    }

    return result;
}
// This function replaces file references with function calls based on context.
// - `text`: the source code to process.
// - `fileExtensions`: a vector of groups of file extensions (e.g., for raster files).
// - `loadFunctionNames`: corresponding load function names for each group.
// - `saveFunctionNames`: corresponding save function names for each group (used when the file is on the right-hand side of an assignment).
inline std::string replaceFileReferences2(
    const std::string& text,
    const std::vector<std::vector<std::string>>& fileExtensions,
    const std::vector<std::string>& loadFunctionNames,
    const std::vector<std::string>& saveFunctionNames)
{
    // Define parser states.
    enum State { Normal, InString, InChar, InLineComment, InBlockComment };
    State state = Normal;
    std::string result;
    size_t i = 0;

    while (i < text.size()) {
        if (state == Normal) {
            // Check for string literal start.
            if (text[i] == '"') {
                state = InString;
                result.push_back(text[i]);
                ++i;
                continue;
            }
            // Check for character literal start.
            if (text[i] == '\'') {
                state = InChar;
                result.push_back(text[i]);
                ++i;
                continue;
            }
            // Check for line comment start.
            if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '/') {
                state = InLineComment;
                result.append("//");
                i += 2;
                continue;
            }
            // Check for block comment start.
            if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '*') {
                state = InBlockComment;
                result.append("/*");
                i += 2;
                continue;
            }

            // If we see an alphanumeric character or one of '_' or '-' we might have a file token.
            if (std::isalnum(text[i]) || text[i] == '_' || text[i] == '-') {
                size_t j = i;
                // Consume characters that could belong to a filename.
                while (j < text.size() && (std::isalnum(text[j]) ||
                       text[j] == '_' || text[j] == '-' || text[j] == '.'))
                {
                    ++j;
                }
                std::string token = text.substr(i, j - i);
                // Check if token contains a dot and a potential extension.
                size_t dotPos = token.rfind('.');
                if (dotPos != std::string::npos && dotPos < token.size() - 1) {
                    std::string ext = token.substr(dotPos + 1);
                    int groupIndex = -1;
                    // Search through each group of allowed extensions.
                    for (size_t g = 0; g < fileExtensions.size(); ++g) {
                        for (const auto& candidateExt : fileExtensions[g]) {
                            if (candidateExt == ext) {
                                groupIndex = static_cast<int>(g);
                                break;
                            }
                        }
                        if (groupIndex != -1)
                            break;
                    }
                    // If a matching extension is found and a corresponding function exists...
                    if (groupIndex != -1 &&
                        static_cast<size_t>(groupIndex) < loadFunctionNames.size() &&
                        static_cast<size_t>(groupIndex) < saveFunctionNames.size())
                    {
                        // the file is assigned to when the next sign after it is = (not ==) or a compound assignment
                        bool assignmentContext = false;
                        size_t pos = j;
                        while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t'))
                        {
                            pos++;
                        }
                        if (pos < text.size())
                        {
                            char c0 = text[pos];
                            char c1 = pos + 1 < text.size()? text[pos + 1] : 0;
                            char c2 = pos + 2 < text.size()? text[pos + 2] : 0;
                            if (c0 == '=' && c1 != '=')
                            {
                                assignmentContext = true;
                            }else if ((c0 == '+' || c0 == '-' || c0 == '*' || c0 == '/' || c0 == '%' || c0 == '&' || c0 == '|' || c0 == '^') && c1 == '=')
                            {
                                assignmentContext = true;
                            }else if ((c0 == '<' && c1 == '<' && c2 == '=') || (c0 == '>' && c1 == '>' && c2 == '='))
                            {
                                assignmentContext = true;
                            }
                        }
                        //a file name can not follow a dot (member access: a.b.tif is not a file) or be a number
                        if (i > 0 && (text[i - 1] == '.' || std::isdigit((unsigned char)(token[0]))))
                        {
                            result.append(token);
                            i = j;
                            continue;
                        }

                        // Use the appropriate function name.
                        const std::string& funcName = assignmentContext ?
                            saveFunctionNames[groupIndex] : loadFunctionNames[groupIndex];

                        result.append(funcName + "(\"" + token + "\")");
                        i = j;
                        continue;
                    }
                }
                // No valid file reference found; simply append the token.
                result.append(token);
                i = j;
                continue;
            }
            // For any other character in normal code, simply copy it.
            result.push_back(text[i]);
            ++i;
        }
        else if (state == InString) {
            // Copy string literal content; handle escaped quotes.
            result.push_back(text[i]);
            if (text[i] == '\\' && i + 1 < text.size()) {
                result.push_back(text[i + 1]);
                i += 2;
                continue;
            }
            if (text[i] == '"') {
                state = Normal;
            }
            ++i;
        }
        else if (state == InChar) {
            // Copy character literal content; handle escapes similarly.
            result.push_back(text[i]);
            if (text[i] == '\\' && i + 1 < text.size()) {
                result.push_back(text[i + 1]);
                i += 2;
                continue;
            }
            if (text[i] == '\'') {
                state = Normal;
            }
            ++i;
        }
        else if (state == InLineComment) {
            // Copy until the end-of-line.
            result.push_back(text[i]);
            if (text[i] == '\n') {
                state = Normal;
            }
            ++i;
        }
        else if (state == InBlockComment) {
            // Copy until the closing "*/" is found.
            if (text[i] == '*' && i + 1 < text.size() && text[i + 1] == '/') {
                result.append("*/");
                i += 2;
                state = Normal;
                continue;
            }
            result.push_back(text[i]);
            ++i;
        }
    }

    return result;
}

inline std::vector<std::string> RemoveStartingDots(std::vector<std::string> exts)
{
    std::vector<std::string> res;
    for(size_t i = 0; i < exts.size(); i++)
    {
        if(exts[i].starts_with("."))
        {
            res.push_back(exts[i].substr(1));
        }else
        {
            res.push_back(exts[i]);
        }

    }
    return res;
}
inline static std::string PreProcessScript(std::string script)
{

    //the preprocessor simplifies simple calculations in the scripting environment
    //it changes simple map names to the appropriate loading and saving functions
    //example:
    // save a.map = b.map + c.map;
    // is converted to
    // SaveThisMap("a.map") = LoadMap("b.map") + LoadMap("c.map");
    //
    // The SaveThisMap function returns a temporary map object that will store when the assignment operator is called
    // afterwards, its references are automatically deleted
    // however, a.map is not stored in memory

    //std::stringList sl = script.split(QRegExp("[\r\n]"),std::string::SkipEmptyParts);

    //it also prevents some unicode confusion
    //word uses U+201C and U+201D left and right quotation marks.
    //we want to instead use U+0022, which is the normal neutral quotation mark
    //and U+2001, U+2002 and U+2003 should all be normal space (U+0020), instead of em space, em quad space etc..

    script = string_replace(script,"\u201D","\"");
    script = string_replace(script,"\u202D","\"");
    script = string_replace(script,"\u2003"," ");
    script = string_replace(script,"\u2002"," ");
    script = string_replace(script,"\u2001"," ");


    std::vector<std::string> list_namesload;
    std::vector<std::string> list_namessave;

    std::vector<int> reparg1;
    std::vector<int> reparg2;
    std::vector<std::string> reparg3;
    std::vector<int> reparg4;

    std::string output;

    std::vector<std::string> mapexts = RemoveStartingDots(GetMapExtensions());
    std::vector<std::string> shapeexts = RemoveStartingDots(GetShapeExtensions());
    std::vector<std::string> tableexts = RemoveStartingDots(GetTableExtensions());
    std::vector<std::string> pointexts = RemoveStartingDots(GetPointCloudExtensions());
    std::vector<std::string> modelexts = RemoveStartingDots(GetModelExtensions());
    std::vector<std::string> fieldexts = RemoveStartingDots(GetFieldExtensions());

    //file names as values: maps, vectors and tables; a file that is assigned to is saved (a.tif = b.tif * 2.0;)
    return replaceFileReferences2(script,{mapexts,shapeexts},{"LoadMap","LoadVector"},{"SaveThisMap","SaveThisVector"});

    std::vector<std::string> exts;
    std::vector<bool> shape;
    std::vector<bool> table;
    std::vector<bool> pointcloud;
    std::vector<bool> map;
    std::vector<bool> model;
    std::vector<bool> field;

    for(int i = 0; i < mapexts.size(); i++)
    {
        exts.push_back(mapexts.at(i));
        shape.push_back(false);
        table.push_back(false);
        pointcloud.push_back(false);
        map.push_back(true);
        model.push_back(false);
        field.push_back(false);
    }

    for(int i = 0; i < shapeexts.size(); i++)
    {
        exts.push_back(shapeexts.at(i));
        shape.push_back(true);
        table.push_back(false);
        pointcloud.push_back(false);
        map.push_back(false);
        model.push_back(false);
         field.push_back(false);
    }

    for(int i = 0; i < pointexts.size(); i++)
    {
        exts.push_back(pointexts.at(i));
        shape.push_back(false);
        table.push_back(false);
        pointcloud.push_back(true);
        map.push_back(false);
        model.push_back(false);
         field.push_back(false);
    }
    for(int i = 0; i < tableexts.size(); i++)
    {
        exts.push_back(tableexts.at(i));
        shape.push_back(false);
        table.push_back(true);
        pointcloud.push_back(false);
        map.push_back(false);
        model.push_back(false);
         field.push_back(false);
    }


    for(int i = 0; i < modelexts.size(); i++)
    {
        exts.push_back(modelexts.at(i));
        shape.push_back(false);
        table.push_back(false);
        pointcloud.push_back(false);
        map.push_back(false);
        model.push_back(true);
         field.push_back(false);
    }

    for(int i = 0; i < fieldexts.size(); i++)
    {
        exts.push_back(fieldexts.at(i));
        shape.push_back(false);
        table.push_back(false);
        pointcloud.push_back(false);
        map.push_back(false);
        model.push_back(false);
         field.push_back(true);
    }

    /*std::stringList exts = {".map",".tif",".asc",".shp",".gpkg",".osm",".csv",".tbl",".las"};
    bool shape[9] = {false,false,false,true,true,true,false,false,false};
    bool table[9] = {false,false,false,false,false,false,true,true,false};
    bool pointcloud[9] = {false,false,false,false,false,false,false,false,true};
    bool map[9] = {true,true,true,false,false,false,false,false,false};*/




    //allowed character for name of maps
    std::regex re("[A-Za-z0-9]");
    std::regex rews("\\s+");

    //for(int j = 0; j < sl.size();j++)
    {
        std::string scriptline = script;//sl.at(j);

        std::string outline = scriptline;
        for(int i = 0; i < exts.size();i++)
        {

            reparg1.clear();
            reparg2.clear();
            reparg3.clear();
            reparg4.clear();

            //find areas that are part of strings, those we do not reinterpret
            std::regex reSQ("(\"([^\"]|\"\")*\")");


            int *is_q = new int[scriptline.size()];

            for(int i = 0; i < scriptline.size();i++)
            {
                is_q[i] = 0;
            }

            //std::vector<int> qbegin;
            //std::vector<int> qend;
            for(std::sregex_iterator i = std::sregex_iterator(scriptline.begin(), scriptline.end(), reSQ);
                                        i != std::sregex_iterator();
                                        ++i )
            {
                std::smatch m = *i;
                //qbegin.push_back(m.begin());
                //qend.push_back(m.end());

                for(size_t i = m.position(); i < m.position() + m.size(); i++)
                {
                    is_q[i] = 1;
                }
            }



            std::string sstring = exts.at(i);
            bool is_shape = shape[i];
            bool is_table = table[i];
            bool is_pointcloud = pointcloud[i];
            bool is_map = map[i];
            bool is_model = model[i];
            bool is_field = field[i];

            size_t loc = scriptline.find_first_of(sstring,0);

            while(loc > -1)
            {
                //oke, we found a map extension
                //find beginning and ending of the map name
                int end = loc +exts.at(i).size();
                int begin = loc;
                for(int k = loc-1; k > -1; k--)
                {
                    const char  ch =scriptline.at(k);

                    //we detect special characters, but exclude some like '_'
                    //since these are allowed in file names and have
                    //no meaning in the scripting language

                    if(!(ch == '_'))
                    {
                        std::string t; t.push_back(ch);

                        if(std::regex_match(t,re)==false)
                        {
                            begin = k+1;
                            break;
                        }
                    }
                }

                bool is_assign = false;
                char  nch = 'a';
                bool table_has_index = false;
                //now find the next non-whitespace character
                for(int k = end; k < scriptline.size(); k++)
                {
                    const char  ch =scriptline.at(k);
                    std::string t; t.push_back(ch);


                    if(table_has_index)
                    {
                        if(!(std::regex_match(t,rews)))
                        {
                            nch = ch;
                            if(nch == ']' && is_q[k] == 0)
                            {
                                table_has_index = false;
                                continue;
                            }
                        }
                    }else {
                        if(!(std::regex_match(t,rews)))
                        {

                            nch = ch;
                            if(nch == '=' )
                            {

                                if(k +1<scriptline.size())
                                {
                                    char  nnch = scriptline.at(k+1);

                                    if(nnch == '=')
                                    {
                                        is_assign = false;
                                    }else {
                                        is_assign = true;
                                    }
                                }else
                                {
                                    is_assign = true;
                                }
                            }else if(nch == '+' || nch == '-' || nch == '/' || nch == '*' || nch == '&' || nch == '|' || nch == '^'|| nch == '%' )
                            {

                                if(k +1<scriptline.size())
                                {
                                    char  nnch = scriptline.at(k+1);

                                    if(nnch == '=')
                                    {
                                        is_assign = true;
                                    }else {
                                        is_assign = false;
                                    }
                                }else
                                {
                                    is_assign = true;
                                }
                            }else if(nch == '*')
                            {

                                if(k +2<scriptline.size())
                                {
                                    char  nnch = scriptline.at(k+1);
                                    char  nnnch = scriptline.at(k+2);
                                    if(nnch == '*' && nnnch == '=')
                                    {
                                        is_assign = false;
                                    }else {
                                        is_assign = true;
                                    }
                                }else
                                {
                                    is_assign = true;
                                }

                            }else if((is_table || is_shape || is_map) && nch == '[' && is_q[k] == 0)
                            {
                                table_has_index = true;
                                continue;
                            }else{
                                is_assign = false;
                            }

                            break;
                        }

                    }

                }


                //the full name of the map is
                std::string fullname = scriptline.substr(begin,end-begin);

                int locp =0;

                int add_search = 0;

                if(!is_q[end-2])
                {
                    //depending on wether there is assignment,replace
                    if(!is_shape && !is_table && !is_field && !is_pointcloud && !is_model)
                    {
                        if(is_assign)
                        {
                             std::string replace = "SaveThisMap(\"" + fullname + "\")";
                             //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                             list_namessave.push_back(fullname);

                             reparg1.push_back((int)begin);
                             reparg2.push_back((int)(end-begin));
                             reparg3.push_back(replace);
                             reparg4.push_back(15);
                             add_search += 15 + fullname.size();
                        }else
                        {
                            std::string replace = "LoadMap(\"" + fullname + "\")";
                            //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                            list_namesload.push_back(fullname);

                            reparg1.push_back((int)begin);
                            reparg2.push_back((int)(end-begin));
                            reparg3.push_back(replace);
                            reparg4.push_back(11);
                            add_search += 11 + fullname.size();
                        }
                    }
                    if(is_field)
                    {
                        if(is_assign)
                        {
                             std::string replace = "SaveThisField(\"" + fullname + "\")";
                             //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                             list_namessave.push_back(fullname);

                             reparg1.push_back((int)begin);
                             reparg2.push_back((int)(end-begin));
                             reparg3.push_back(replace);
                             reparg4.push_back(17);
                             add_search += 17 + fullname.size();
                        }else
                        {
                            std::string replace = "LoadField(\"" + fullname + "\")";
                            //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                            list_namesload.push_back(fullname);

                            reparg1.push_back((int)begin);
                            reparg2.push_back((int)(end-begin));
                            reparg3.push_back(replace);
                            reparg4.push_back(13);
                            add_search += 13 + fullname.size();
                        }


                    }if(is_shape)
                    {
                        if(is_assign)
                        {
                             std::string replace = "SaveThisVector(\"" + fullname + "\")";
                             //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                             list_namessave.push_back(fullname);

                             reparg1.push_back((int)begin);
                             reparg2.push_back((int)(end-begin));
                             reparg3.push_back(replace);
                             reparg4.push_back(18);
                             add_search += 18 + fullname.size();
                        }else
                        {
                            std::string replace = "LoadVector(\"" + fullname + "\")";
                            //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                            list_namesload.push_back(fullname);

                            reparg1.push_back((int)begin);
                            reparg2.push_back((int)(end-begin));
                            reparg3.push_back(replace);
                            reparg4.push_back(14);
                            add_search += 14 + fullname.size();
                        }

                    }else if(is_table){
                        if(is_assign)
                        {
                             std::string replace = "SaveThisTable(\"" + fullname + "\")";
                             //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                             list_namessave.push_back(fullname);

                             reparg1.push_back((int)begin);
                             reparg2.push_back((int)(end-begin));
                             reparg3.push_back(replace);
                             reparg4.push_back(17);
                             add_search += 17 + fullname.size();
                        }else
                        {
                            std::string replace = "LoadTable(\"" + fullname + "\")";
                            //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                            list_namesload.push_back(fullname);

                            reparg1.push_back((int)begin);
                            reparg2.push_back((int)(end-begin));
                            reparg3.push_back(replace);
                            reparg4.push_back(13);
                            add_search += 13 + fullname.size();
                        }

                    }else if(is_pointcloud)
                    {
                        if(is_assign)
                        {
                             std::string replace = "SaveThisPointCloud(\"" + fullname + "\")";
                             //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                             list_namessave.push_back(fullname);

                             reparg1.push_back((int)begin);
                             reparg2.push_back((int)(end-begin));
                             reparg3.push_back(replace);
                             reparg4.push_back(22);
                             add_search += 22 + fullname.size();
                        }else
                        {
                            std::string replace = "LoadPointCloud(\"" + fullname + "\")";
                            //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                            list_namesload.push_back(fullname);

                            reparg1.push_back((int)begin);
                            reparg2.push_back((int)(end-begin));
                            reparg3.push_back(replace);
                            reparg4.push_back(18);
                            add_search += 18 + fullname.size();
                        }
                    }else if(is_model)
                    {
                        if(is_assign)
                        {
                             std::string replace = "SaveThisObject(\"" + fullname + "\")";
                             //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                             list_namessave.push_back(fullname);

                             reparg1.push_back((int)begin);
                             reparg2.push_back((int)(end-begin));
                             reparg3.push_back(replace);
                             reparg4.push_back(18);
                             add_search += 18 + fullname.size();
                        }else
                        {
                            std::string replace = "LoadObject(\"" + fullname + "\")";
                            //scriptline.replace((int)begin,(int)(end-begin+1),replace);
                            list_namesload.push_back(fullname);

                            reparg1.push_back((int)begin);
                            reparg2.push_back((int)(end-begin));
                            reparg3.push_back(replace);
                            reparg4.push_back(14);
                            add_search += 14 + fullname.size();
                        }


                    }
                }

                //find new location
                loc = scriptline.find_first_of(sstring,loc + sstring.size() );
            }

            delete[] is_q;


            int add = 0;
            for(int i = reparg1.size()-1; i >-1 ;i--)
            {

                scriptline.replace(reparg1.at(i)+add,reparg2.at(i)+add,reparg3.at(i));
                //add = add + reparg4.at(i);
            }

        }

        output += scriptline + "\n";


    }

    FF::cout << "preprocessed:  " << output << std::endl;
    return output;
}




#endif // SCRIPTPREPROCESSOR_H
