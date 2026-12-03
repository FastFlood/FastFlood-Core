#ifndef TABLE_H
#define TABLE_H


#include <iostream>
#include <vector>
#include <string>

#include "timeseries.h"
#include "stringutil.h"

class TableParent
{


};


class TableColumn
{



};

//string subclass that can be assigned and cast to numbers
//does not throw errors, but defaults to empty or 0 string in case of conversion issues
//not
class String
{
public:

    std::string value;

    inline String()
    {
        value = "";
    }

    inline String(std::string x)
    {
        value = x;
    }

    inline std::string &GetStdString()
    {
        return value;
    }

    inline operator int() const { return StringToInt(value); }
    inline operator double() const { return StringToDouble(value); }
    inline operator long() const { return StringToInt(value); }
    inline operator float() const { return StringToDouble(value); }
    inline operator bool() const { return StringToBool(value); }
    inline operator std::string() const { return value; }

    inline String& operator=(const char &C){ value = C; return *this;}
    inline String& operator=(const char * C){ value = C; return *this;}
    inline String& operator=(const std::string& C){ value = C; return *this;}
    inline String& operator=(const double& C){ value = to_string<double>(C); return *this;}
    inline String& operator=(const int& C){ value = to_string<int>(C); return *this;}
    inline String& operator=(const float& C){ value = to_string<float>(C); return *this;}
    inline String& operator=(const long& C){ value = to_string<long>(C); return *this;}
    inline String& operator=(const bool& C){ value = to_string<bool>(C); return *this;}

    inline String& operator+=(const String& C){ value += C.value; return *this;}
    inline String operator+(const String& C){ return value + C.value; }
    inline String& operator+=(const char C){ value.push_back(C); return *this;}

};

class Table : public ElementWiseOperateAble<String>
{
private:

    enum TableDataType
    {
        TABLE_TYPE_UNKNOWN,
        TABLE_TYPE_INT32,
        TABLE_TYPE_INT64,
        TABLE_TYPE_FLOAT64,
        TABLE_TYPE_BOOL,
        TABLE_TYPE_STRING
    };


    std::vector<std::vector<String>> m_Data; //access m_Data[c][r];
    std::vector<String> m_ColumnTitles;
    std::vector<String> m_RowTitles;

    std::vector<TableDataType> m_ColumnDataTypes;
    std::vector<TableDataType> m_RowDataTypes;

    size_t m_Cols = 0;
    size_t m_Rows = 0;

    bool m_HasColumnTypes = false;
    bool m_HasRowTypes = false;

public:
    inline Table()    {    }
    inline ~Table()   {    }

    inline Table(const std::string &tabledatastring, const std::string &sep,bool has_headertop = true)
    {
        LoadFromData(tabledatastring,sep, has_headertop);
    }

    inline operator bool() const{  return m_Data.size() > 0; }

    bool LoadFromData(const std::string & tabledatastring, const std::string & sep, bool has_headertop = true);
    bool LoadFromFile(std::string path, std::string sep);
    bool SaveToFile(std::string path, std::string sep) const;

    size_t GetNumberOfRows() const;
    size_t GetNumberOfCols() const;

    size_t GetColumnFromName(std::string name);
    size_t GetRowFromName(std::string name);

    void SortColumn(size_t column, bool ascending);
    void SortByColumn(size_t column, bool ascending);

    bool VerifyColumnType();
    void SetColumnType();


    template<typename T>
    void InsertColumn(size_t index,std::vector<T> vals);
    template<typename T>
    void InsertRow(size_t index,std::vector<T> vals);
    void ReOrderColumns(std::vector<size_t> new_order);
    void ReOrderRows(std::vector<size_t> new_order);

    template<typename T>
    void AddItem(size_t col, T val);

    void SetNumberOfRows(int r);
    void SetNumberOfCols(int c);

    void SetSize(int r, int c);

    bool IsInRange(int r, int c);

    String m_EmptyString;

    template<typename T>
     String& GetValue(size_t r, size_t c)
    {
         if( c < m_Data.size())
         {
             if(r < m_Data[c].size())
             {
                 return m_Data[c][r];
             }
         }
         return m_EmptyString;
    }


     template<typename T>
      String GetValueConst(size_t r, size_t c) const
     {
          if( c < m_Data.size())
          {
              if(r < m_Data[c].size())
              {
                  return m_Data[c][r];
              }
          }
          return m_EmptyString;
     }


    template<typename T>
    void AddColumn(const T &data, std::string name = "",TableDataType dt = TABLE_TYPE_UNKNOWN);

    template<typename T>
    void AppendColumn(const std::vector<T> &data,std::string name = "",TableDataType dt = TABLE_TYPE_UNKNOWN);

    template<typename T>
    void AppendRow(const std::vector<T> &data, std::string name = "",TableDataType dt = TABLE_TYPE_UNKNOWN);

    template<typename T>
    std::vector<T> GetRow(size_t r);

    std::vector<String> &GetCol(size_t c);

    //template<typename T>
    //std::vector<T> GetColC(size_t c) const;

    std::vector<std::string> GetColC(size_t c) const;


    std::shared_ptr<TableParent> m_Parent = nullptr;
    Table GetSubTableRow(int r);
    Table GetSubTableCol(int c);
    Table GetSubTable(int r, int c, int dr, int dc);

    //ElementWiseOperateable
    inline virtual String& ElementAtFlattened(size_t index) override { size_t r = index /m_Rows; size_t c = index % m_Rows ; return GetValue<String>(r,c);}
    inline virtual size_t ElementCountFlattened() override { return m_Rows* m_Cols;}

    //operators, element wise, according to registered data types



};



#endif // TABLE_H
