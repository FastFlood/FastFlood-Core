#ifndef ANGELSCRIPT_PARSER_HPP
#define ANGELSCRIPT_PARSER_HPP
#if FF_HAS_SCRIPT

#include <string>
#include <string_view>
#include <vector>
#include <functional>
#include <cctype>
#include <mutex>
#include <atomic>

namespace AngelScript {

//-----------------------------------------------------------
// Tokenizer
//-----------------------------------------------------------
struct Token {
    std::string_view text;
    size_t index;
    size_t line;
    size_t col;
};

/// Iterate over all tokens in [source]. The callback is invoked for every token
/// with parameters: token (as a string_view reference), its starting index, line, and column.
inline void IterateOverTokens(std::string_view source,
    const std::function<void(std::string_view&, size_t, size_t, size_t)>& callback)
{
    size_t index = 0;
    size_t line = 1;
    size_t col = 1;
    const char* str = source.data();

    auto advance = [&](size_t n = 1) {
        while (n-- && index < source.size()) {
            if (str[index] == '\n') {
                ++line;
                col = 1;
            } else {
                ++col;
            }
            ++index;
        }
    };

    while (index < source.size()) {
        // Skip white-space.
        while (index < source.size() && std::isspace(static_cast<unsigned char>(str[index])))
            advance();
        if (index >= source.size())
            break;

        size_t token_start = index;
        size_t token_line = line;
        size_t token_col = col;
        std::string_view token;
        char c = str[index];

        // Identifier or keyword.
        if (std::isalpha(c) || c == '_') {
            while (index < source.size() &&
                   (std::isalnum(static_cast<unsigned char>(str[index])) || str[index] == '_'))
                advance();
            token = std::string_view(str + token_start, index - token_start);
        }
        // Numeric literal.
        else if (std::isdigit(c)) {
            while (index < source.size() &&
                   std::isdigit(static_cast<unsigned char>(str[index])))
                advance();
            // Handle possible fractional part.
            if (index < source.size() && str[index] == '.') {
                advance();
                while (index < source.size() &&
                       std::isdigit(static_cast<unsigned char>(str[index])))
                    advance();
            }
            token = std::string_view(str + token_start, index - token_start);
        }
        // Comments.
        else if (c == '/' && index + 1 < source.size() &&
                 (str[index + 1] == '/' || str[index + 1] == '*'))
        {
            if (str[index + 1] == '/') {
                advance(2);
                while (index < source.size() && str[index] != '\n')
                    advance();
                token = std::string_view(str + token_start, index - token_start);
            } else {
                advance(2);
                while (index < source.size() &&
                       !(str[index - 1] == '*' && str[index] == '/'))
                    advance();
                if (index < source.size())
                    advance(); // consume '/'
                token = std::string_view(str + token_start, index - token_start);
            }
        }
        // String or character literal.
        else if (c == '"' || c == '\'') {
            char quote = c;
            advance(); // skip opening quote.
            while (index < source.size()) {
                if (str[index] == '\\') {
                    advance(2);
                } else if (str[index] == quote) {
                    advance(); // consume closing quote.
                    break;
                } else {
                    advance();
                }
            }
            token = std::string_view(str + token_start, index - token_start);
        }
        // Operators and punctuation.
        else {
            if (index + 1 < source.size()) {
                std::string_view twoChar(str + index, 2);
                if (twoChar == "==" || twoChar == "!=" || twoChar == "<=" || twoChar == ">=" ||
                    twoChar == "&&" || twoChar == "||" || twoChar == "++" || twoChar == "--" ||
                    twoChar == "+=" || twoChar == "-=" || twoChar == "*=" || twoChar == "/=" ||
                    twoChar == "%=" || twoChar == "&=" || twoChar == "|=" || twoChar == "^=" ||
                    twoChar == "->")
                {
                    advance(2);
                    token = std::string_view(str + token_start, 2);
                    goto emit_token;
                }
            }
            advance();
            token = std::string_view(str + token_start, 1);
        }
    emit_token:
        {
            std::string_view token_copy = token;
            callback(token_copy, token_start, token_line, token_col);
        }
    }
}

//-----------------------------------------------------------
// Definitions for classes, variables, and functions
//-----------------------------------------------------------
struct Scope {
    size_t start_line, start_col;
    size_t end_line, end_col;
};

struct VariableDef {
    std::string name;
    std::string type;
    bool isHandle = false; // '@'
    bool isRef = false;    // '&'
    bool isConst = false;
    std::string sub_type;  // For templated types (e.g., Array<Map<float>>)
    size_t defined_line;
    Scope scope;
    std::string full_definition;
    std::string ns;
};

/// Represents a function/method definition (as used in interfaces and classes).
struct FunctionDef {
    std::string name;                     // Function name.
    int defined_line;                     // Line where the function is defined.
    std::string return_type;              // Return type. For constructors this will be empty.
    std::string ns;                       // Namespace (or enclosing type) of the function.
    Scope scope;                          // Scope (start and end positions) in the source.
    std::string full_definition;          // Full text of the function declaration/definition.
    std::vector<std::string> argument_types; // List of argument types.
    bool isConstructor = false;           // True if this function is a constructor.
};

/// Represents an interface definition.
struct InterfaceDef {
    std::string name;                     // Name of the interface.
    int defined_line;                     // Line number where the interface is defined.
    std::string ns;                       // Namespace the interface belongs to.
    Scope scope;                          // Source code scope for the interface (from '{' to '}').
    std::string full_definition;          // The full source code text of the interface definition.
    std::vector<FunctionDef> methods;     // Methods declared within the interface.
};

/// Represents a class definition with members.
struct ClassDef {
    std::string name;
    size_t defined_line;
    Scope scope;
    std::vector<std::string> inherited;   // Inherited classes.
    std::string full_definition;
    std::string ns;                       // Namespace ("global" if not in a namespace).
    std::string template_params;
    // Member lists:
    std::vector<VariableDef> member_variables;
    std::vector<FunctionDef> member_functions;
};


//-----------------------------------------------------------
// Parser
//-----------------------------------------------------------
class Parser {
private:
    int m_UID = 0;
    std::string m_FileName;
    std::string source_temp;
    std::atomic<bool> m_IsDone{false};
    std::atomic<bool> m_IsStarted{false};
public:
    /// Construct a parser for the given source.
    Parser(std::string source, int uid = 0, std::string filename = "")
        : parsing_error_(false), m_UID(uid), m_FileName(filename)
    {
        source_temp = source;
        source_ = source_temp;
    }

    /// Construct a parser for the given source.
    Parser(std::string_view source, int uid = 0, std::string filename = "")
        : source_(source), parsing_error_(false), m_UID(uid), m_FileName(filename)
    {
    }

    /// Default constructor.
    Parser() { }

    ~Parser() {}

    /// Mark the parsing as done.
    inline void SetDone(){
        m_IsDone = true;
    }
    /// Check if parsing is done.
    inline bool IsDone()
    {
        return m_IsDone;
    }
    /// Mark the parsing as started.
    inline void SetStarted()
    {
        m_IsStarted = true;
    }
    /// Check if parsing has started.
    inline bool IsStarted()
    {
        return m_IsStarted;
    }

    /// Reset the parser with new source text.
    inline void set(std::string_view source, int uid = 0, std::string filename = "")
    {
        source_ = source;
        parsing_error_ = false;
        m_UID = uid;
        m_FileName = filename;
    }

    /// Parse the token list to build definitions.
    /// If expected tokens are missing, sets an error flag and attempts to recover.
    void Parse() {
        Tokenize();
        size_t token_count = tokens_.size();
        size_t i = 0;
        // The current namespace context (e.g. "global", then class/interface names)
        std::vector<std::string> current_namespace;

        // Main loop.
        while (i < token_count && !parsing_error_) {
            const Token &tok = tokens_[i];

            if (tok.text == "class") {
                ParseClass(i, token_count, current_namespace);
                continue;
            }
            if (tok.text == "interface") {
                ParseInterface(i, token_count, current_namespace);
                continue;
            }
            if (IsDeclarationStart(tok)) {
                // Global-level declaration.
                ParseDeclaration(i, token_count, current_namespace);
                continue;
            }
            // Otherwise, skip the token.
            ++i;
        }
    }

    /// Check if the token could be the start of a declaration.
    bool IsDeclarationStart(const Token &tok) {
        return (tok.text == "const" || std::isalpha(static_cast<unsigned char>(tok.text[0])) ||
                tok.text == "@" || tok.text == "&");
    }

    /// Parse an interface definition.
    void ParseInterface(size_t &i, size_t token_count, std::vector<std::string>& current_namespace) {
        // Expect tokens_[i] == "interface"
        InterfaceDef iface;
        iface.defined_line = tokens_[i].line;
        size_t iface_def_start = tokens_[i].index;
        ++i; // Skip 'interface'

        if (i < token_count) {
            iface.name = std::string(tokens_[i].text);
            ++i;
        } else {
            parsing_error_ = true;
            return;
        }

        // (For now, assume interfaces don’t use templates.)
        // Expect '{' to start the interface body.
        if (i < token_count && tokens_[i].text == "{") {
            iface.ns = current_namespace.empty() ? "global" : current_namespace.back();
            current_namespace.push_back(iface.name);
            namespace_stack_.push_back(iface.name);

            int brace_count = 0;
            do {
                if (tokens_[i].text == "{")
                    brace_count++;
                else if (tokens_[i].text == "}")
                    brace_count--;
                ++i;
                if (i >= token_count && brace_count > 0) {
                    parsing_error_ = true;
                    return;
                }
            } while (brace_count > 0);
            size_t body_end = tokens_[i - 1].index + tokens_[i - 1].text.size();
            iface.scope = { tokens_[iface_def_start].line, tokens_[iface_def_start].col,
                            tokens_[i - 1].line, tokens_[i - 1].col };
            iface.full_definition = source_.substr(iface_def_start, body_end - iface_def_start);
            interfaces_.push_back(iface);

            // Exit the interface namespace.
            current_namespace.pop_back();
            namespace_stack_.pop_back();
        } else {
            parsing_error_ = true;
            return;
        }
    }

    /// Parse a declaration, which can be either a function or a variable.
    /// The new version takes an optional ClassDef pointer; if non-null, the parsed member
    /// will be added directly to that class (this avoids the issue of not finding the class
    /// in the global list while still parsing its body).
    void ParseDeclaration(size_t &i, size_t token_count, const std::vector<std::string>& current_namespace, ClassDef* currentClass = nullptr) {
        size_t decl_start = i;
        bool isConst = false;
        bool isHandle = false;
        bool isRef = false;
        // Process qualifiers.
        while (i < token_count &&
               (tokens_[i].text == "const" || tokens_[i].text == "@" || tokens_[i].text == "&"))
        {
            if (tokens_[i].text == "const")
                isConst = true;
            if (tokens_[i].text == "@")
                isHandle = true;
            if (tokens_[i].text == "&")
                isRef = true;
            ++i;
        }
        if (i >= token_count)
            return;

        bool isConstructor = false;
        std::string type_name;
        // If we are inside a class and the next token matches the class name,
        // treat this declaration as a constructor (which has no return type).
        if (currentClass && tokens_[i].text == currentClass->name) {
            isConstructor = true;
            type_name = ""; // Constructors do not have a return type.
            ++i; // Skip the class name token.
        } else {
            type_name = std::string(tokens_[i].text);
            ++i;
        }

        std::string sub_type;
        // Parse templated types if present.
        if (i < token_count && tokens_[i].text == "<") {
            int angle_count = 1;
            ++i; // Skip '<'
            size_t sub_type_start = tokens_[i].index;
            while (i < token_count && angle_count > 0) {
                if (tokens_[i].text == "<")
                    angle_count++;
                else if (tokens_[i].text == ">")
                    angle_count--;
                ++i;
            }
            if (angle_count != 0) {
                parsing_error_ = true;
                while (i < token_count && tokens_[i].text != ">" &&
                       tokens_[i].text != ";" && tokens_[i].text != "(" &&
                       tokens_[i].text != "{")
                {
                    ++i;
                }
                if (i < token_count && tokens_[i].text == ">")
                    ++i;
            }
            size_t sub_type_end = (i > 0) ? tokens_[i - 1].index + tokens_[i - 1].text.size() : sub_type_start;
            sub_type = source_.substr(sub_type_start, sub_type_end - sub_type_start - 1);
        }
        if (i >= token_count)
            return;

        // Validate that the next token is a proper identifier.
        if (tokens_[i].text.empty() ||
            (!std::isalpha(static_cast<unsigned char>(tokens_[i].text[0])) &&
             tokens_[i].text[0] != '_'))
        {
            // Likely an expression statement (e.g. "z = x*y;").
            while (i < token_count && tokens_[i].text != ";")
                ++i;
            if (i < token_count && tokens_[i].text == ";")
                ++i;
            return;
        }
        std::string ident = std::string(tokens_[i].text);
        ++i;

        // Decide whether this is a function (if the next token is '(') or a variable declaration.
        if (i < token_count && tokens_[i].text == "(") {
            // Parse a function declaration.
            FunctionDef func;
            func.name = ident;
            func.defined_line = tokens_[decl_start].line;
            func.return_type = type_name;
            // Use the current class name if available; otherwise use the current namespace.
            func.ns = (currentClass ? currentClass->name : (current_namespace.empty() ? "global" : current_namespace.back()));
            func.isConstructor = isConstructor;
            size_t func_def_start = tokens_[decl_start].index;
            ++i; // Skip '('
            int paren_count = 1;
            // Collect the argument types.
            while (i < token_count && paren_count > 0) {
                if (tokens_[i].text == "(")
                    paren_count++;
                else if (tokens_[i].text == ")")
                    paren_count--;
                if (paren_count > 0)
                    func.argument_types.push_back(std::string(tokens_[i].text));
                ++i;
            }
            if (paren_count != 0) {
                parsing_error_ = true;
                while (i < token_count &&
                       tokens_[i].text != "{" &&
                       tokens_[i].text != ";" &&
                       tokens_[i].text != "}")
                {
                    ++i;
                }
            }
            size_t func_def_end = (i > 0) ? tokens_[i - 1].index + tokens_[i - 1].text.size() : func_def_start;
            func.scope = { tokens_[decl_start].line, tokens_[decl_start].col,
                           tokens_[i - 1].line, tokens_[i - 1].col };
            func.full_definition = source_.substr(func_def_start, func_def_end - func_def_start);
            // If we are inside a class, add to its member functions.
            if (currentClass) {
                currentClass->member_functions.push_back(func);
            } else if (current_namespace.empty() || current_namespace.back() == "global") {
                functions_.push_back(func);
            } else {
                for (auto &cls : classes_) {
                    if (cls.name == current_namespace.back()) {
                        cls.member_functions.push_back(func);
                        break;
                    }
                }
            }
            return;
        }
        else {
            // Parse a variable declaration.
            VariableDef var;
            var.name = ident;
            var.type = type_name;
            var.isConst = isConst;
            var.isHandle = isHandle;
            var.isRef = isRef;
            var.sub_type = sub_type;
            var.defined_line = tokens_[decl_start].line;
            size_t var_def_start = tokens_[decl_start].index;
            while (i < token_count && tokens_[i].text != ";") {
                if (tokens_[i].text == "{" || tokens_[i].text == "}" || tokens_[i].text == "(") {
                    parsing_error_ = true;
                    break;
                }
                ++i;
            }
            if (i < token_count && tokens_[i].text == ";")
                ++i;
            size_t var_def_end = (i > 0) ? tokens_[i - 1].index + tokens_[i - 1].text.size() : var_def_start;
            var.scope = { tokens_[decl_start].line, tokens_[decl_start].col,
                          tokens_[i - 1].line, tokens_[i - 1].col };
            var.full_definition = source_.substr(var_def_start, var_def_end - var_def_start);
            var.ns = (currentClass ? currentClass->name : (current_namespace.empty() ? "global" : current_namespace.back()));
            // Add variable to the appropriate list.
            if (currentClass) {
                currentClass->member_variables.push_back(var);
            } else if (current_namespace.empty() || current_namespace.back() == "global") {
                variables_.push_back(var);
            } else {
                for (auto &cls : classes_) {
                    if (cls.name == current_namespace.back()) {
                        cls.member_variables.push_back(var);
                        break;
                    }
                }
            }
            return;
        }
    }

    ////////////////////////////////////////////////////////////////////////
    // Parsing Class Members
    ////////////////////////////////////////////////////////////////////////
    /// Instead of simply consuming the class body, this helper parses the member
    /// declarations inside the class. The current class pointer is passed to ensure
    /// that members are added directly to the class.
    void ParseClassMembers(size_t &i, size_t token_count, ClassDef &cls) {
        while (i < token_count && tokens_[i].text != "}") {
            if (IsDeclarationStart(tokens_[i])) {
                // Pass the current class pointer so that the declaration is added to it.
                ParseDeclaration(i, token_count, { cls.name }, &cls);
            } else {
                ++i;
            }
        }
    }

    ////////////////////////////////////////////////////////////////////////
    // Parse a class definition.
    ////////////////////////////////////////////////////////////////////////
    /// Parses a class definition and its member declarations. The members are directly
    /// added to the class object (via the pointer passed to ParseDeclaration).
    void ParseClass(size_t &i, size_t token_count, std::vector<std::string>& current_namespace) {
        ClassDef cls;
        cls.defined_line = tokens_[i].line;
        size_t class_def_start = tokens_[i].index;
        ++i; // Skip 'class'

        if (i < token_count) {
            cls.name = std::string(tokens_[i].text);
            ++i;
        } else {
            parsing_error_ = true;
            return;
        }

        // Check for template parameters.
        if (i < token_count && tokens_[i].text == "<") {
            int angle_count = 1;
            ++i;
            size_t tmpl_start = tokens_[i].index;
            while (i < token_count && angle_count > 0) {
                if (tokens_[i].text == "<")
                    angle_count++;
                else if (tokens_[i].text == ">")
                    angle_count--;
                ++i;
            }
            if (angle_count != 0) {
                parsing_error_ = true;
                while (i < token_count && tokens_[i].text != "{")
                    ++i;
            }
            size_t tmpl_end = (i > 0) ? tokens_[i - 1].index + tokens_[i - 1].text.size() : tmpl_start;
            cls.template_params = source_.substr(tmpl_start, tmpl_end - tmpl_start - 1);
        }

        // Parse inherited classes if present.
        if (i < token_count && tokens_[i].text == ":") {
            ++i; // Skip ':'
            while (i < token_count && tokens_[i].text != "{") {
                if (tokens_[i].text != ",")
                    cls.inherited.push_back(std::string(tokens_[i].text));
                ++i;
            }
        }

        if (i < token_count && tokens_[i].text == "{") {
            cls.ns = current_namespace.empty() ? "global" : current_namespace.back();
            current_namespace.push_back(cls.name);
            namespace_stack_.push_back(cls.name);

            ++i; // Consume the opening '{'
            // Parse class members and add them directly into 'cls'.
            ParseClassMembers(i, token_count, cls);
            // Expect a closing '}'.
            if (i < token_count && tokens_[i].text == "}")
                ++i;
            else {
                parsing_error_ = true;
                return;
            }
            size_t body_end = tokens_[i - 1].index + tokens_[i - 1].text.size();
            cls.scope = { tokens_[class_def_start].line, tokens_[class_def_start].col,
                          tokens_[i - 1].line, tokens_[i - 1].col };
            cls.full_definition = source_.substr(class_def_start, body_end - class_def_start);
            classes_.push_back(cls);

            current_namespace.pop_back();
            namespace_stack_.pop_back();
        } else {
            parsing_error_ = true;
            return;
        }
    }

    // Getters for the definitions.
    const std::vector<ClassDef>& GetClasses() const { return classes_; }
    const std::vector<VariableDef>& GetVariables() const { return variables_; }
    const std::vector<FunctionDef>& GetFunctions() const { return functions_; }

    inline std::vector<std::pair<std::string,std::string>> GetAllDefinitions()
    {
        std::vector<std::pair<std::string,std::string>> ret;
        for(int i = 0; i < classes_.size();i++)
        {
            ret.push_back(std::pair<std::string,std::string>(classes_[i].name,classes_[i].ns));
        }
        for(int i = 0; i < variables_.size();i++)
        {
            ret.push_back(std::pair<std::string,std::string>( variables_[i].name, variables_[i].ns));
        }
        for(int i = 0; i < classes_.size();i++)
        {
            ret.push_back(std::pair<std::string,std::string>(functions_[i].name,functions_[i].ns));
        }
        return ret;
    }
    // Getter and setter for the parsing error flag.
    bool HasParsingError() const { return parsing_error_; }
    void SetParsingError(bool flag) { parsing_error_ = flag; }

private:
    std::string_view source_;
    std::vector<Token> tokens_;
    // A stack to help track namespace scopes.
    std::vector<std::string> namespace_stack_;
    std::vector<ClassDef> classes_;
    std::vector<InterfaceDef> interfaces_;
    std::vector<VariableDef> variables_;
    std::vector<FunctionDef> functions_;
    bool parsing_error_;

    // Tokenize the source text.
    void Tokenize() {
        IterateOverTokens(source_, [this](std::string_view &token, size_t index, size_t line, size_t col) {
            tokens_.push_back({ token, index, line, col });
        });
    }
};

} // namespace AngelScript

#endif
#endif // ANGELSCRIPT_PARSER_HPP
