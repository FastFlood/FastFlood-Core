#include "table.h"
#include "stringutil.h"
#include <fstream>
#include <sstream>
#include <algorithm>

//splits one line of a table in values, double quotes group a value that contains the separator ("" is a quote)
static std::vector<std::string> TableSplitLine(const std::string &line, const std::string &sep)
{
    std::vector<std::string> ret;
    std::string cur;
    bool in_quote = false;
    for(size_t i = 0; i < line.size(); i++)
    {
        char c = line[i];
        if(in_quote)
        {
            if(c == '"')
            {
                if(i + 1 < line.size() && line[i+1] == '"')
                {
                    cur += '"';
                    i++;
                }else
                {
                    in_quote = false;
                }
            }else
            {
                cur += c;
            }
        }else if(c == '"' && cur.empty())
        {
            in_quote = true;
        }else if(!sep.empty() && line.compare(i,sep.size(),sep) == 0)
        {
            ret.push_back(cur);
            cur.clear();
            i += sep.size() - 1;
        }else
        {
            cur += c;
        }
    }
    ret.push_back(cur);
    return ret;
}

//function to load the table from string data, using seperator for new columns, and newline for new rows.
//the number of columns is the maximum of the header and all rows, all unspecified cells are filled with String("")
bool Table::LoadFromData(const std::string &tabledatastring, const std::string &sep, bool has_headertop)
{
    std::vector<String> colnames = {};
    std::vector<std::vector<std::string>> rows = {};

    size_t pos = 0;
    bool first = true;
    while(pos < tabledatastring.size())
    {
        size_t e = tabledatastring.find('\n',pos);
        std::string line = tabledatastring.substr(pos,e == std::string::npos? std::string::npos : e - pos);
        pos = e == std::string::npos? tabledatastring.size() : e + 1;
        if(!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        if(line.empty() && pos >= tabledatastring.size())
        {
            break;
        }
        std::vector<std::string> values = TableSplitLine(line,sep);
        if(first && has_headertop)
        {
            for(const std::string & v : values)
            {
                colnames.push_back(String(v));
            }
        }else
        {
            rows.push_back(values);
        }
        first = false;
    }

    size_t ncols = colnames.size();
    for(const auto & r : rows)
    {
        ncols = std::max(ncols,r.size());
    }
    while(colnames.size() < ncols)
    {
        colnames.push_back(String(""));
    }
    std::vector<std::vector<String>> data(ncols,std::vector<String>(rows.size(),String("")));
    for(size_t r = 0; r < rows.size(); r++)
    {
        for(size_t c = 0; c < rows[r].size(); c++)
        {
            data[c][r] = rows[r][c];
        }
    }

    m_Data =std::move(data);
    m_ColumnTitles = std::move(colnames);
    m_Cols = m_Data.size();
    m_Rows = rows.size();
    return true;
}

bool Table::LoadFromFile(std::string path, std::string sep)
{
    std::ifstream f(path,std::ios::binary);
    if(!f.good())
    {
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return LoadFromData(ss.str(),sep,true);
}

//writes the table with a header line, values that contain the separator, a quote or a newline are quoted
bool Table::SaveToFile(std::string path, std::string sep) const
{
    std::ofstream f(path,std::ios::binary);
    if(!f.good())
    {
        return false;
    }
    auto write_value = [&f, &sep](const std::string & v)
    {
        if(v.find(sep) != std::string::npos || v.find('"') != std::string::npos || v.find('\n') != std::string::npos)
        {
            std::string q = "\"";
            for(char c : v)
            {
                if(c == '"')
                {
                    q += '"';
                }
                q += c;
            }
            q += "\"";
            f << q;
        }else
        {
            f << v;
        }
    };
    size_t ncols = std::max(m_Data.size(),m_ColumnTitles.size());
    for(size_t c = 0; c < ncols; c++)
    {
        if(c > 0)
        {
            f << sep;
        }
        write_value(c < m_ColumnTitles.size()? m_ColumnTitles[c].value : std::string(""));
    }
    f << "\n";
    size_t nrows = GetNumberOfRows();
    for(size_t r = 0; r < nrows; r++)
    {
        for(size_t c = 0; c < ncols; c++)
        {
            if(c > 0)
            {
                f << sep;
            }
            write_value((c < m_Data.size() && r < m_Data[c].size())? m_Data[c][r].value : std::string(""));
        }
        f << "\n";
    }
    return f.good();
}

size_t Table::GetNumberOfRows() const
{
    size_t n = 0;
    for(const auto & c : m_Data)
    {
        n = std::max(n,c.size());
    }
    return n;
}

size_t Table::GetNumberOfCols() const
{
    return std::max(m_Data.size(),m_ColumnTitles.size());
}

std::vector<String> &Table::GetCol(size_t c)
{
    if( c < m_Cols)
    {
        return m_Data[c];
    }
    throw -1;
}

std::vector<std::string> Table::GetColC(size_t c) const
{
    if( c < m_Cols)
    {
        std::vector<std::string> ret = {};
        for(int i = 0; i < m_Data[c].size(); i++)
        {
            ret.push_back(m_Data[c][i]);
        }
        return ret;
    }
    return {};
}
