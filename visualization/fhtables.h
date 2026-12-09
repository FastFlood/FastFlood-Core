#ifndef FHTABLES_H
#define FHTABLES_H
/*
 * Tables in scripts:
 *  - Table: rows and named columns of text and numbers; t[row, "column"] and t[row, col] (from 0) read and write a
 *    cell, t.Number(row, "column") as a number, t.Column("column") all its numbers
 *  - files: CSV (the separator , ; tab or | is found), and spreadsheets through the drivers of GDAL: Excel (.xlsx; .xls
 *    when GDAL has the FreeXL driver) and OpenDocument (.ods); sheet= picks a sheet
 *  - making and editing: new tables, columns and rows added, removed and renamed, cells set
 *  - SQL of SQLite on a table (named t): Filter("depth > 2 AND land = 'urban'"), Calculate("volume", "area * depth"),
 *    Query("SELECT land, avg(depth) AS depth FROM t GROUP BY land"), sorting
 *  - statistics: Stat(column, mean|median|sum|min|max|std|var|count|p90 ...), Describe() (per numeric column),
 *    Correlation(a, b)
 *  - attributes of shapes as a table and back; FeaturesWhere(shapes, sql) gives the features for MapSelectFeatures
 */
#include <string>
#include <vector>
#include <map>
#include <atomic>
#include <cmath>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <numeric>
#include <filesystem>
#include <limits>
#include <ogrsf_frmts.h>
#include <gdal_priv.h>
#include "../external/angelscript/scriptarray.h"
#include "../scripting/scriptengine.h"
#include "../scripting/workingdirectory.h"
#include "../util/platform/pathutils.h"
#include "../geospatial/shape/shapefile.h"
#include "fhscriptcall.h"

class FHTable
{
    mutable std::atomic<int> m_Ref{1};
public:
    std::vector<std::string> cols;
    std::vector<std::vector<std::string>> rows;

    FHTable() {}
    FHTable(const FHTable & o) : cols(o.cols), rows(o.rows) {}
    FHTable & operator=(const FHTable & o) { cols = o.cols; rows = o.rows; return *this; }

    void AddRef() const { m_Ref++; }
    void Release() const { if(--m_Ref == 0) delete this; }

    int Col(const std::string & name) const
    {
        for(size_t i = 0; i < cols.size(); i++) if(cols[i] == name) return (int)(i);
        //(without regard to case)
        auto low = [](std::string s){ for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; };
        for(size_t i = 0; i < cols.size(); i++) if(low(cols[i]) == low(name)) return (int)(i);
        return -1;
    }
    int NeedCol(const std::string & name) const;
    std::string & Cell(int r, int c);
};

namespace fhtable
{

inline void Fail(const std::string & msg)
{
    if(asIScriptContext * ctx = asGetActiveContext()) ctx->SetException(msg.c_str());
}
inline std::string Path(const std::string & f) { return PathUtils::isRelativePath(f)? GetWorkingDir() + f : f; }
inline std::string Lower(std::string s) { for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; }
inline std::string Trim(const std::string & x)
{
    size_t a = x.find_first_not_of(" \t\r\n");
    size_t b = x.find_last_not_of(" \t\r\n");
    return a == std::string::npos? std::string() : x.substr(a,b - a + 1);
}
// a number of text (NaN when the text is not a number)
inline double Num(const std::string & s)
{
    std::string t = Trim(s);
    if(t.empty()) return std::numeric_limits<double>::quiet_NaN();
    char * end = nullptr;
    double v = std::strtod(t.c_str(),&end);
    if(end == t.c_str() || *end != 0) return std::numeric_limits<double>::quiet_NaN();
    return v;
}
inline std::string Text(double v)
{
    if(std::isnan(v)) return "";
    if(v == std::floor(v) && std::fabs(v) < 1e15) return std::to_string((long long)(v));
    char b[64];
    std::snprintf(b,sizeof(b),"%.10g",v);
    return b;
}
inline std::map<std::string,std::string> Opts(const std::string & s)
{
    std::map<std::string,std::string> o;
    std::stringstream ss(s);
    std::string part;
    while(std::getline(ss,part,';'))
    {
        size_t eq = part.find('=');
        if(eq == std::string::npos) continue;
        o[Lower(Trim(part.substr(0,eq)))] = Trim(part.substr(eq + 1));
    }
    return o;
}
// a column is numeric when every value that is not empty is a number
inline bool Numeric(const FHTable & t, int c)
{
    bool any = false;
    for(const auto & r : t.rows)
    {
        const std::string & v = r[(size_t)(c)];
        if(Trim(v).empty()) continue;
        if(std::isnan(Num(v))) return false;
        any = true;
    }
    return any;
}

// --- CSV ---------------------------------------------------------------------------------------------------------------

inline std::vector<std::string> SplitCsvLine(const std::string & line, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    bool q = false;
    for(size_t i = 0; i < line.size(); i++)
    {
        char ch = line[i];
        if(q)
        {
            if(ch == '"') { if(i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; i++; } else q = false; }
            else cur += ch;
        }else
        {
            if(ch == '"') q = true;
            else if(ch == sep) { out.push_back(cur); cur.clear(); }
            else if(ch != '\r') cur += ch;
        }
    }
    out.push_back(cur);
    return out;
}
inline bool ReadCsv(const std::string & file, FHTable & t, const std::map<std::string,std::string> & o, std::string & err)
{
    std::ifstream f(file,std::ios::binary);
    if(!f) { err = "Can not open " + file; return false; }
    std::vector<std::string> lines;
    std::string line, rec;
    //(records: a quoted value may hold line breaks)
    while(std::getline(f,line))
    {
        rec += (rec.empty()? "" : "\n") + line;
        size_t qn = std::count(rec.begin(),rec.end(),'"');
        if(qn % 2 == 0) { lines.push_back(rec); rec.clear(); }
    }
    if(!rec.empty()) lines.push_back(rec);
    if(!lines.empty() && lines[0].size() >= 3 && (unsigned char)(lines[0][0]) == 0xEF) lines[0] = lines[0].substr(3);
    while(!lines.empty() && Trim(lines.back()).empty()) lines.pop_back();
    if(lines.empty()) return true;
    char sep = ',';
    auto so = o.find("separator");
    if(so != o.end() && !so->second.empty()) sep = so->second == "tab"? '\t' : so->second[0];
    else
    {
        size_t best = 0;
        for(char s : {',',';','\t','|'}) { size_t n = SplitCsvLine(lines[0],s).size(); if(n > best) { best = n; sep = s; } }
    }
    bool header = !(o.count("header") && (o.at("header") == "false" || o.at("header") == "0" || o.at("header") == "no"));
    size_t start = 0;
    if(header) { t.cols = SplitCsvLine(lines[0],sep); for(auto & c : t.cols) c = Trim(c); start = 1; }
    for(size_t i = start; i < lines.size(); i++)
    {
        std::vector<std::string> v = SplitCsvLine(lines[i],sep);
        if(v.size() > t.cols.size()) for(size_t k = t.cols.size(); k < v.size(); k++) { t.cols.push_back("column" + std::to_string(k + 1)); for(auto & r : t.rows) r.push_back(""); }
        v.resize(t.cols.size());
        t.rows.push_back(v);
    }
    return true;
}
inline std::string Quote(const std::string & v, char sep)
{
    if(v.find(sep) == std::string::npos && v.find('"') == std::string::npos && v.find('\n') == std::string::npos) return v;
    std::string o = "\"";
    for(char c : v) { if(c == '"') o += "\"\""; else o += c; }
    return o + "\"";
}
inline bool WriteCsv(const std::string & file, const FHTable & t, char sep, std::string & err)
{
    std::ofstream f(file,std::ios::binary);
    if(!f) { err = "Can not write " + file; return false; }
    for(size_t c = 0; c < t.cols.size(); c++) f << (c? std::string(1,sep) : "") << Quote(t.cols[c],sep);
    f << "\n";
    for(const auto & r : t.rows)
    {
        for(size_t c = 0; c < t.cols.size(); c++) f << (c? std::string(1,sep) : "") << Quote(c < r.size()? r[c] : "",sep);
        f << "\n";
    }
    return (bool)(f);
}

// --- spreadsheets and SQL through OGR -----------------------------------------------------------------------------------

inline void FromLayer(OGRLayer * l, FHTable & t)
{
    OGRFeatureDefn * d = l->GetLayerDefn();
    for(int i = 0; i < d->GetFieldCount(); i++) t.cols.push_back(d->GetFieldDefn(i)->GetNameRef());
    l->ResetReading();
    OGRFeature * f;
    while((f = l->GetNextFeature()) != nullptr)
    {
        std::vector<std::string> r((size_t)(d->GetFieldCount()));
        for(int i = 0; i < d->GetFieldCount(); i++) if(f->IsFieldSetAndNotNull(i)) r[(size_t)(i)] = f->GetFieldAsString(i);
        t.rows.push_back(r);
        OGRFeature::DestroyFeature(f);
    }
}
inline bool ToLayer(GDALDataset * ds, const std::string & name, const FHTable & t, std::string & err)
{
    OGRLayer * l = ds->CreateLayer(name.c_str(),nullptr,wkbNone,nullptr);
    if(l == nullptr) { err = "Can not make the sheet " + name; return false; }
    std::vector<bool> num(t.cols.size());
    for(size_t c = 0; c < t.cols.size(); c++)
    {
        num[c] = Numeric(t,(int)(c));
        OGRFieldDefn fd(t.cols[c].c_str(),num[c]? OFTReal : OFTString);
        if(l->CreateField(&fd) != OGRERR_NONE) { err = "Can not make the column " + t.cols[c]; return false; }
    }
    for(const auto & r : t.rows)
    {
        OGRFeature * f = OGRFeature::CreateFeature(l->GetLayerDefn());
        for(size_t c = 0; c < t.cols.size(); c++)
        {
            const std::string & v = c < r.size()? r[c] : std::string();
            if(Trim(v).empty()) continue;
            if(num[c]) f->SetField((int)(c),Num(v)); else f->SetField((int)(c),v.c_str());
        }
        bool ok = l->CreateFeature(f) == OGRERR_NONE;
        OGRFeature::DestroyFeature(f);
        if(!ok) { err = "Can not write a row"; return false; }
    }
    return true;
}
inline bool ReadSheet(const std::string & file, FHTable & t, const std::map<std::string,std::string> & o, std::string & err)
{
    std::string ext = Lower(std::filesystem::path(file).extension().string());
    if(ext == ".xls" && GetGDALDriverManager()->GetDriverByName("XLS") == nullptr) { err = "This build of GDAL has no driver for .xls files (FreeXL); save the sheet as .xlsx or .csv"; return false; }
    //(the first row is the header)
    CPLSetThreadLocalConfigOption("OGR_XLSX_HEADERS",o.count("header") && o.at("header") == "false"? "DISABLE" : "FORCE");
    CPLSetThreadLocalConfigOption("OGR_ODS_HEADERS",o.count("header") && o.at("header") == "false"? "DISABLE" : "FORCE");
    CPLSetThreadLocalConfigOption("OGR_XLS_HEADERS",o.count("header") && o.at("header") == "false"? "DISABLE" : "FORCE");
    GDALDataset * ds = (GDALDataset *)(GDALOpenEx(file.c_str(),GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
    CPLSetThreadLocalConfigOption("OGR_XLSX_HEADERS",nullptr);
    CPLSetThreadLocalConfigOption("OGR_ODS_HEADERS",nullptr);
    CPLSetThreadLocalConfigOption("OGR_XLS_HEADERS",nullptr);
    if(ds == nullptr) { err = "Can not open " + file; return false; }
    OGRLayer * l = nullptr;
    auto it = o.find("sheet");
    if(it != o.end() && !it->second.empty())
    {
        l = ds->GetLayerByName(it->second.c_str());
        if(l == nullptr && !std::isnan(Num(it->second))) l = ds->GetLayer((int)(Num(it->second)) - 1);
    }else l = ds->GetLayer(0);
    if(l == nullptr) { GDALClose(ds); err = "No sheet " + (it == o.end()? std::string("1") : it->second) + " in " + file; return false; }
    FromLayer(l,t);
    GDALClose(ds);
    return true;
}
inline bool WriteSheet(const std::string & file, const FHTable & t, const std::string & driver, const std::string & sheet, std::string & err)
{
    GDALDriver * drv = GetGDALDriverManager()->GetDriverByName(driver.c_str());
    if(drv == nullptr) { err = "This build of GDAL can not write " + driver; return false; }
    std::error_code ec;
    std::filesystem::remove(file,ec);
    GDALDataset * ds = drv->Create(file.c_str(),0,0,0,GDT_Unknown,nullptr);
    if(ds == nullptr) { err = "Can not write " + file; return false; }
    bool ok = ToLayer(ds,sheet.empty()? std::string("Sheet1") : sheet,t,err);
    GDALClose(ds);
    return ok;
}
// SQL of SQLite on the table (named t)
// SQL on tables uses the SQLite dialect of GDAL: GDAL needs to be built with SQLite
inline bool HasSql() { return GetGDALDriverManager()->GetDriverByName("SQLite") != nullptr; }

inline FHTable * Sql(const FHTable & t, const std::string & sql, std::string & err)
{
    if(!HasSql()) { err = "SQL on tables needs GDAL with SQLite (this GDAL is built without it)"; return nullptr; }
    //(a driver in memory that can hold layers: Memory before GDAL 3.11, MEM after; MEM of older versions has rasters only)
    GDALDriver * drv = nullptr;
    for(const char * n : {"Memory","MEM"})
    {
        GDALDriver * d = GetGDALDriverManager()->GetDriverByName(n);
        if(d != nullptr && d->GetMetadataItem(GDAL_DCAP_VECTOR) != nullptr) { drv = d; break; }
    }
    if(drv == nullptr) { err = "No memory driver for tables in GDAL"; return nullptr; }
    GDALDataset * ds = drv->Create("",0,0,0,GDT_Unknown,nullptr);
    if(ds == nullptr || !ToLayer(ds,"t",t,err)) { if(ds) GDALClose(ds); if(err.empty()) err = "Can not make the table"; return nullptr; }
    CPLErrorReset();
    OGRLayer * r = ds->ExecuteSQL(sql.c_str(),nullptr,"SQLite");
    if(r == nullptr)
    {
        err = std::string("SQL: ") + (CPLGetLastErrorMsg()[0]? CPLGetLastErrorMsg() : "the query failed") + " (" + sql + ")";
        GDALClose(ds);
        return nullptr;
    }
    FHTable * o = new FHTable();
    FromLayer(r,*o);
    ds->ReleaseResultSet(r);
    GDALClose(ds);
    return o;
}

// --- statistics ----------------------------------------------------------------------------------------------------------

inline std::vector<double> Values(const FHTable & t, int c)
{
    std::vector<double> v;
    for(const auto & r : t.rows) { double x = Num(r[(size_t)(c)]); if(!std::isnan(x)) v.push_back(x); }
    return v;
}
inline double StatOf(std::vector<double> v, const std::string & stat_in, std::string & err)
{
    std::string s = Lower(Trim(stat_in));
    double nan = std::numeric_limits<double>::quiet_NaN();
    if(s == "count") return (double)(v.size());
    if(v.empty()) return nan;
    double sum = std::accumulate(v.begin(),v.end(),0.0), mean = sum / v.size();
    if(s == "sum") return sum;
    if(s == "mean" || s == "average") return mean;
    if(s == "min" || s == "minimum") return *std::min_element(v.begin(),v.end());
    if(s == "max" || s == "maximum") return *std::max_element(v.begin(),v.end());
    if(s == "var" || s == "variance" || s == "std" || s == "stddev")
    {
        if(v.size() < 2) return 0.0;
        double q = 0;
        for(double x : v) q += (x - mean) * (x - mean);
        q /= (v.size() - 1);
        return (s == "var" || s == "variance")? q : std::sqrt(q);
    }
    double p = -1;
    if(s == "median") p = 50;
    else if(s == "q25" || s == "q1") p = 25;
    else if(s == "q75" || s == "q3") p = 75;
    else if(s.size() > 1 && s[0] == 'p' && !std::isnan(Num(s.substr(1)))) p = Num(s.substr(1));
    if(p >= 0 && p <= 100)
    {
        std::sort(v.begin(),v.end());
        double h = (v.size() - 1) * p / 100.0;
        size_t lo = (size_t)(std::floor(h)), hi = std::min(v.size() - 1,lo + 1);
        return v[lo] + (h - lo) * (v[hi] - v[lo]);
    }
    err = "Unknown statistic " + stat_in + " (count, sum, mean, median, min, max, std, var, q25, q75, p90, ...)";
    return nan;
}

// --- the script functions ------------------------------------------------------------------------------------------------

inline FHTable * Make() { return new FHTable(); }
inline FHTable * MakeCols(const CScriptArray * cols)
{
    FHTable * t = new FHTable();
    for(asUINT i = 0; cols && i < cols->GetSize(); i++) t->cols.push_back(*(const std::string *)(cols->At(i)));
    return t;
}
inline CScriptArray * StrArray(const std::vector<std::string> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    asITypeInfo * ti = ctx->GetEngine()->GetTypeInfoByDecl("array<string>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(std::string *)(a->At((asUINT)(i))) = v[i];
    return a;
}
inline CScriptArray * NumArray(const std::vector<double> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    asITypeInfo * ti = ctx->GetEngine()->GetTypeInfoByDecl("array<double>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(double *)(a->At((asUINT)(i))) = v[i];
    return a;
}
inline CScriptArray * IntArray(const std::vector<int> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    asITypeInfo * ti = ctx->GetEngine()->GetTypeInfoByDecl("array<int>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(int *)(a->At((asUINT)(i))) = v[i];
    return a;
}

inline FHTable * Load(const std::string & file_in, const std::string & options)
{
    std::string file = Path(file_in);
    auto o = Opts(options);
    FHTable * t = new FHTable();
    std::string err;
    std::string ext = Lower(std::filesystem::path(file).extension().string());
    bool ok = (ext == ".xlsx" || ext == ".xlsm" || ext == ".xls" || ext == ".ods")? ReadSheet(file,*t,o,err) : ReadCsv(file,*t,o,err);
    if(!ok) { t->Release(); Fail(err); return nullptr; }
    return t;
}
inline bool Save(const FHTable & t, const std::string & file_in, const std::string & options)
{
    std::string file = Path(file_in);
    auto o = Opts(options);
    std::string err;
    std::string ext = Lower(std::filesystem::path(file).extension().string());
    bool ok;
    if(ext == ".xlsx") ok = WriteSheet(file,t,"XLSX",o.count("sheet")? o["sheet"] : "",err);
    else if(ext == ".ods") ok = WriteSheet(file,t,"ODS",o.count("sheet")? o["sheet"] : "",err);
    else if(ext == ".xls") { ok = false; err = "Writing .xls is not possible; save as .xlsx"; }
    else
    {
        char sep = ext == ".tsv"? '\t' : ',';
        if(o.count("separator") && !o["separator"].empty()) sep = o["separator"] == "tab"? '\t' : o["separator"][0];
        ok = WriteCsv(file,t,sep,err);
    }
    if(!ok) Fail(err);
    return ok;
}

inline int Rows(const FHTable * t) { return (int)(t->rows.size()); }
inline int Cols(const FHTable * t) { return (int)(t->cols.size()); }
inline CScriptArray * Columns(const FHTable * t) { return StrArray(t->cols); }
inline bool HasColumn(const std::string & c, const FHTable * t) { return t->Col(c) >= 0; }

inline bool RowOk(const FHTable * t, int r) { if(r < 0 || r >= (int)(t->rows.size())) { Fail("Row " + std::to_string(r) + " is not in the table (0 to " + std::to_string((int)(t->rows.size()) - 1) + ")"); return false; } return true; }
inline bool ColOk(const FHTable * t, int c) { if(c < 0 || c >= (int)(t->cols.size())) { Fail("Column " + std::to_string(c) + " is not in the table (0 to " + std::to_string((int)(t->cols.size()) - 1) + ")"); return false; } return true; }

static std::string g_dummy;
inline std::string & IndexRC(int r, int c, FHTable * t) { if(!RowOk(t,r) || !ColOk(t,c)) return g_dummy; return t->Cell(r,c); }
inline std::string & IndexRN(int r, const std::string & name, FHTable * t) { int c = t->NeedCol(name); if(c < 0 || !RowOk(t,r)) return g_dummy; return t->Cell(r,c); }
inline std::string GetRC(int r, int c, const FHTable * t) { return (RowOk(t,r) && ColOk(t,c))? t->rows[(size_t)(r)][(size_t)(c)] : std::string(); }
inline std::string GetRN(int r, const std::string & name, const FHTable * t) { int c = t->NeedCol(name); return (c >= 0 && RowOk(t,r))? t->rows[(size_t)(r)][(size_t)(c)] : std::string(); }
inline double NumRC(int r, int c, const FHTable * t) { return Num(GetRC(r,c,t)); }
inline double NumRN(int r, const std::string & name, const FHTable * t) { return Num(GetRN(r,name,t)); }
inline void SetRCs(int r, int c, const std::string & v, FHTable * t) { if(RowOk(t,r) && ColOk(t,c)) t->Cell(r,c) = v; }
inline void SetRNs(int r, const std::string & name, const std::string & v, FHTable * t) { int c = t->NeedCol(name); if(c >= 0 && RowOk(t,r)) t->Cell(r,c) = v; }
inline void SetRCd(int r, int c, double v, FHTable * t) { SetRCs(r,c,Text(v),t); }
inline void SetRNd(int r, const std::string & name, double v, FHTable * t) { SetRNs(r,name,Text(v),t); }

inline CScriptArray * ColumnNums(const std::string & name, const FHTable * t)
{
    int c = t->NeedCol(name);
    std::vector<double> v;
    if(c >= 0) for(const auto & r : t->rows) v.push_back(Num(r[(size_t)(c)]));
    return NumArray(v);
}
inline CScriptArray * ColumnTexts(const std::string & name, const FHTable * t)
{
    int c = t->NeedCol(name);
    std::vector<std::string> v;
    if(c >= 0) for(const auto & r : t->rows) v.push_back(r[(size_t)(c)]);
    return StrArray(v);
}
inline CScriptArray * RowTexts(int r, const FHTable * t) { return StrArray(RowOk(t,r)? t->rows[(size_t)(r)] : std::vector<std::string>{}); }

inline void AddColumnS(const std::string & name, const std::string & fill, FHTable * t)
{
    if(t->Col(name) >= 0) { Fail("The table has a column " + name); return; }
    t->cols.push_back(name);
    for(auto & r : t->rows) r.push_back(fill);
}
inline void AddColumnN(const std::string & name, const CScriptArray * v, FHTable * t)
{
    if(t->Col(name) >= 0) { Fail("The table has a column " + name); return; }
    if(v->GetSize() != t->rows.size() && !t->rows.empty()) { Fail(std::to_string(v->GetSize()) + " values for " + std::to_string(t->rows.size()) + " rows"); return; }
    if(t->rows.empty()) t->rows.resize(v->GetSize(),std::vector<std::string>(t->cols.size()));
    t->cols.push_back(name);
    for(size_t i = 0; i < t->rows.size(); i++) t->rows[i].push_back(Text(*(const double *)(v->At((asUINT)(i)))));
}
inline void AddColumnT(const std::string & name, const CScriptArray * v, FHTable * t)
{
    if(t->Col(name) >= 0) { Fail("The table has a column " + name); return; }
    if(v->GetSize() != t->rows.size() && !t->rows.empty()) { Fail(std::to_string(v->GetSize()) + " values for " + std::to_string(t->rows.size()) + " rows"); return; }
    if(t->rows.empty()) t->rows.resize(v->GetSize(),std::vector<std::string>(t->cols.size()));
    t->cols.push_back(name);
    for(size_t i = 0; i < t->rows.size(); i++) t->rows[i].push_back(*(const std::string *)(v->At((asUINT)(i))));
}
inline void RemoveColumn(const std::string & name, FHTable * t)
{
    int c = t->NeedCol(name);
    if(c < 0) return;
    t->cols.erase(t->cols.begin() + c);
    for(auto & r : t->rows) r.erase(r.begin() + c);
}
inline void RenameColumn(const std::string & a, const std::string & b, FHTable * t) { int c = t->NeedCol(a); if(c >= 0) t->cols[(size_t)(c)] = b; }
inline int AddRowEmpty(FHTable * t) { t->rows.push_back(std::vector<std::string>(t->cols.size())); return (int)(t->rows.size()) - 1; }
inline int AddRowValues(const CScriptArray * v, FHTable * t)
{
    std::vector<std::string> r(t->cols.size());
    for(asUINT i = 0; i < v->GetSize() && i < r.size(); i++) r[i] = *(const std::string *)(v->At(i));
    if(v->GetSize() > t->cols.size()) { Fail(std::to_string(v->GetSize()) + " values for " + std::to_string(t->cols.size()) + " columns"); return -1; }
    t->rows.push_back(r);
    return (int)(t->rows.size()) - 1;
}
inline void RemoveRow(int r, FHTable * t) { if(RowOk(t,r)) t->rows.erase(t->rows.begin() + r); }

inline FHTable * SqlS(const std::string & sql, const FHTable * t) { std::string err; FHTable * o = Sql(*t,sql,err); if(!o) Fail(err); return o; }
inline FHTable * FilterS(const std::string & where, const FHTable * t) { return SqlS("SELECT * FROM t WHERE " + where,t); }
inline void CalculateS(const std::string & column, const std::string & expr, FHTable * t)
{
    std::string err;
    std::unique_ptr<FHTable, void(*)(FHTable *)> o(Sql(*t,"SELECT (" + expr + ") AS v FROM t",err),[](FHTable * x){ if(x) x->Release(); });
    if(!o) { Fail(err); return; }
    int c = t->Col(column);
    if(c < 0) { t->cols.push_back(column); for(auto & r : t->rows) r.push_back(""); c = (int)(t->cols.size()) - 1; }
    for(size_t i = 0; i < t->rows.size() && i < o->rows.size(); i++) t->rows[i][(size_t)(c)] = o->rows[i][0];
}
inline FHTable * SortS(const std::string & column, bool ascending, const FHTable * t)
{
    int c = t->NeedCol(column);
    if(c < 0) return nullptr;
    FHTable * o = new FHTable(*t);
    bool num = Numeric(*t,c);
    std::stable_sort(o->rows.begin(),o->rows.end(),[&](const std::vector<std::string> & a, const std::vector<std::string> & b)
    {
        if(num)
        {
            double x = Num(a[(size_t)(c)]), y = Num(b[(size_t)(c)]);
            if(std::isnan(x)) return false;
            if(std::isnan(y)) return true;
            return ascending? x < y : x > y;
        }
        return ascending? a[(size_t)(c)] < b[(size_t)(c)] : a[(size_t)(c)] > b[(size_t)(c)];
    });
    return o;
}
inline FHTable * SelectS(const CScriptArray * columns, const FHTable * t)
{
    FHTable * o = new FHTable();
    std::vector<int> idx;
    for(asUINT i = 0; i < columns->GetSize(); i++) { int c = t->NeedCol(*(const std::string *)(columns->At(i))); if(c < 0) { o->Release(); return nullptr; } idx.push_back(c); o->cols.push_back(t->cols[(size_t)(c)]); }
    for(const auto & r : t->rows) { std::vector<std::string> x; for(int c : idx) x.push_back(r[(size_t)(c)]); o->rows.push_back(x); }
    return o;
}
inline CScriptArray * WhereS(const std::string & where, const FHTable * t)
{
    //(the row numbers: a column of them goes through the query)
    FHTable tmp = *t;
    tmp.cols.push_back("fh_row__");
    for(size_t i = 0; i < tmp.rows.size(); i++) tmp.rows[i].push_back(std::to_string(i));
    std::string err;
    FHTable * o = Sql(tmp,"SELECT fh_row__ FROM t WHERE " + where,err);
    if(!o) { Fail(err); return IntArray({}); }
    std::vector<int> v;
    for(const auto & r : o->rows) v.push_back((int)(Num(r[0])));
    o->Release();
    return IntArray(v);
}
inline double StatS(const std::string & column, const std::string & stat, const FHTable * t)
{
    int c = t->NeedCol(column);
    if(c < 0) return std::numeric_limits<double>::quiet_NaN();
    std::string err;
    double v = StatOf(Values(*t,c),stat,err);
    if(!err.empty()) Fail(err);
    return v;
}
inline FHTable * DescribeS(const FHTable * t)
{
    FHTable * o = new FHTable();
    o->cols = {"column","count","mean","std","min","q25","median","q75","max"};
    std::string err;
    for(size_t c = 0; c < t->cols.size(); c++)
    {
        if(!Numeric(*t,(int)(c))) continue;
        std::vector<double> v = Values(*t,(int)(c));
        std::vector<std::string> r = {t->cols[c]};
        for(const char * s : {"count","mean","std","min","q25","median","q75","max"}) r.push_back(Text(StatOf(v,s,err)));
        o->rows.push_back(r);
    }
    return o;
}
inline double CorrelationS(const std::string & a, const std::string & b, const FHTable * t)
{
    int ca = t->NeedCol(a), cb = t->NeedCol(b);
    if(ca < 0 || cb < 0) return std::numeric_limits<double>::quiet_NaN();
    double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0, n = 0;
    for(const auto & r : t->rows)
    {
        double x = Num(r[(size_t)(ca)]), y = Num(r[(size_t)(cb)]);
        if(std::isnan(x) || std::isnan(y)) continue;
        sx += x; sy += y; sxx += x * x; syy += y * y; sxy += x * y; n++;
    }
    double vx = sxx - sx * sx / n, vy = syy - sy * sy / n;
    return (n < 2 || vx <= 0 || vy <= 0)? std::numeric_limits<double>::quiet_NaN() : (sxy - sx * sy / n) / std::sqrt(vx * vy);
}
inline FHTable * GroupByS(const std::string & key, const std::string & column, const std::string & stat, const FHTable * t)
{
    int ck = t->NeedCol(key), cv = t->NeedCol(column);
    if(ck < 0 || cv < 0) return nullptr;
    std::map<std::string,std::vector<double>> g;
    std::vector<std::string> order;
    for(const auto & r : t->rows)
    {
        const std::string & k = r[(size_t)(ck)];
        if(!g.count(k)) order.push_back(k);
        double x = Num(r[(size_t)(cv)]);
        auto & v = g[k];
        if(!std::isnan(x)) v.push_back(x);
    }
    FHTable * o = new FHTable();
    o->cols = {t->cols[(size_t)(ck)],column + "_" + stat};
    std::string err;
    for(const std::string & k : order) o->rows.push_back({k,Text(StatOf(g[k],stat,err))});
    if(!err.empty()) { o->Release(); Fail(err); return nullptr; }
    return o;
}
inline FHTable * JoinS(const FHTable & other, const std::string & key, const std::string & other_key, const FHTable * t)
{
    int ca = t->NeedCol(key), cb = other.NeedCol(other_key);
    if(ca < 0 || cb < 0) return nullptr;
    std::map<std::string,size_t> idx;
    for(size_t i = 0; i < other.rows.size(); i++) idx.emplace(other.rows[i][(size_t)(cb)],i);
    FHTable * o = new FHTable(*t);
    for(size_t c = 0; c < other.cols.size(); c++) if((int)(c) != cb) o->cols.push_back(o->Col(other.cols[c]) >= 0? other.cols[c] + "_2" : other.cols[c]);
    for(auto & r : o->rows)
    {
        auto it = idx.find(r[(size_t)(ca)]);
        for(size_t c = 0; c < other.cols.size(); c++) if((int)(c) != cb) r.push_back(it == idx.end()? std::string() : other.rows[it->second][c]);
    }
    return o;
}
inline std::string ToText(int max_rows, const FHTable * t)
{
    std::vector<size_t> w(t->cols.size());
    size_t n = max_rows <= 0? t->rows.size() : std::min(t->rows.size(),(size_t)(max_rows));
    for(size_t c = 0; c < t->cols.size(); c++) { w[c] = t->cols[c].size(); for(size_t r = 0; r < n; r++) w[c] = std::max(w[c],t->rows[r][c].size()); w[c] = std::min<size_t>(w[c],40); }
    auto cell = [&](const std::string & s, size_t c) { std::string x = s.size() > 40? s.substr(0,37) + "..." : s; return x + std::string(w[c] - std::min(w[c],x.size()),' '); };
    std::string o;
    for(size_t c = 0; c < t->cols.size(); c++) o += (c? " | " : "") + cell(t->cols[c],c);
    o += "\n";
    for(size_t c = 0; c < t->cols.size(); c++) o += (c? "-+-" : "") + std::string(w[c],'-');
    for(size_t r = 0; r < n; r++)
    {
        o += "\n";
        for(size_t c = 0; c < t->cols.size(); c++) o += (c? " | " : "") + cell(t->rows[r][c],c);
    }
    if(n < t->rows.size()) o += "\n... " + std::to_string(t->rows.size() - n) + " more rows";
    return o;
}
inline FHTable * Copy(const FHTable * t) { return new FHTable(*t); }
inline FHTable & Assign(const FHTable & o, FHTable * t) { t->cols = o.cols; t->rows = o.rows; return *t; }

// --- attributes of shapes ------------------------------------------------------------------------------------------------

inline FHTable * AttributesOf(ShapeFile * s)
{
    FHTable * t = new FHTable();
    if(s == nullptr || s->GetLayerCount() == 0) return t;
    ShapeLayer * l = s->GetLayer(0);
    int na = l->GetNumberOfAttributes();
    for(int a = 0; a < na; a++) t->cols.push_back(l->GetAttributeName(a));
    for(int f = 0; f < l->GetFeatureCount(); f++)
    {
        std::vector<std::string> r((size_t)(na));
        for(int a = 0; a < na; a++) r[(size_t)(a)] = l->GetAttributeValue(a,f);
        t->rows.push_back(r);
    }
    return t;
}
inline bool SetAttributesOf(ShapeFile * s, const FHTable & t)
{
    if(s == nullptr || s->GetLayerCount() == 0) { Fail("No shapes"); return false; }
    ShapeLayer * l = s->GetLayer(0);
    if((int)(t.rows.size()) != l->GetFeatureCount()) { Fail(std::to_string(t.rows.size()) + " rows for " + std::to_string(l->GetFeatureCount()) + " features"); return false; }
    for(size_t c = 0; c < t.cols.size(); c++)
    {
        bool num = Numeric(t,(int)(c));
        if(l->GetAttributeIndex(t.cols[c]) < 0) { if(num) l->AddAttribute(t.cols[c],ATTRIBUTE_TYPE_FLOAT64); else l->AddAttribute(t.cols[c],ATTRIBUTE_TYPE_STRING); }
        for(size_t f = 0; f < t.rows.size(); f++)
        {
            if(num) { double v = Num(t.rows[f][c]); if(!std::isnan(v)) l->SetFeatureAttribute((int)(f),t.cols[c],v); }
            else l->SetFeatureAttribute((int)(f),t.cols[c],t.rows[f][c]);
        }
    }
    return true;
}
inline FHTable * AttributesS(const ShapeFile & s) { return AttributesOf(const_cast<ShapeFile *>(&s)); }
inline bool SetAttributesS(ShapeFile & s, const FHTable & t) { return SetAttributesOf(&s,t); }
inline CScriptArray * FeaturesWhereS(const ShapeFile & s, const std::string & where)
{
    FHTable * t = AttributesOf(const_cast<ShapeFile *>(&s));
    CScriptArray * a = WhereS(where,t);
    t->Release();
    return a;
}

} // namespace fhtable

inline int FHTable::NeedCol(const std::string & name) const
{
    int c = Col(name);
    if(c < 0)
    {
        std::string all;
        for(const std::string & x : cols) all += (all.empty()? "" : ", ") + x;
        fhtable::Fail("No column " + name + " (the columns: " + all + ")");
    }
    return c;
}
inline std::string & FHTable::Cell(int r, int c)
{
    std::vector<std::string> & row = rows[(size_t)(r)];
    if(row.size() < cols.size()) row.resize(cols.size());
    return row[(size_t)(c)];
}

// registers the type Table and its functions; reg adds the documentation of the global functions
template<typename REG>
inline void FHRegisterTableScripting(asIScriptEngine * engine, const REG & reg)
{
    using namespace fhtable;
    int r = engine->RegisterObjectType("Table",0,asOBJ_REF); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Table",asBEHAVE_FACTORY,"Table@ f()",FH_SCRIPT_FUNCTION(Make)); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Table",asBEHAVE_FACTORY,"Table@ f(const array<string> &in columns)",FH_SCRIPT_FUNCTION(MakeCols)); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Table",asBEHAVE_ADDREF,"void f()",FH_SCRIPT_METHOD(FHTable,AddRef)); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Table",asBEHAVE_RELEASE,"void f()",FH_SCRIPT_METHOD(FHTable,Release)); assert(r >= 0);
    auto m = [&](const char * decl, const asSFuncPtr & f)
    {
        int q = engine->RegisterObjectMethod("Table",decl,f,FH_SCRIPT_CONV_OBJLAST);
        assert(q >= 0);
        (void)(q);
    };
    m("Table & opAssign(const Table &in other)",FH_SCRIPT_PTR_OBJLAST(Assign));
    m("int Rows() const",FH_SCRIPT_PTR_OBJLAST(Rows));
    m("int Cols() const",FH_SCRIPT_PTR_OBJLAST(Cols));
    m("array<string>@ Columns() const",FH_SCRIPT_PTR_OBJLAST(Columns));
    m("bool HasColumn(const string &in column) const",FH_SCRIPT_PTR_OBJLAST(HasColumn));
    m("string & opIndex(int row, int column)",FH_SCRIPT_PTR_OBJLAST(IndexRC));
    m("string & opIndex(int row, const string &in column)",FH_SCRIPT_PTR_OBJLAST(IndexRN));
    m("string Get(int row, int column) const",FH_SCRIPT_PTR_OBJLAST(GetRC));
    m("string Get(int row, const string &in column) const",FH_SCRIPT_PTR_OBJLAST(GetRN));
    m("double Number(int row, int column) const",FH_SCRIPT_PTR_OBJLAST(NumRC));
    m("double Number(int row, const string &in column) const",FH_SCRIPT_PTR_OBJLAST(NumRN));
    m("void Set(int row, int column, const string &in value)",FH_SCRIPT_PTR_OBJLAST(SetRCs));
    m("void Set(int row, const string &in column, const string &in value)",FH_SCRIPT_PTR_OBJLAST(SetRNs));
    m("void Set(int row, int column, double value)",FH_SCRIPT_PTR_OBJLAST(SetRCd));
    m("void Set(int row, const string &in column, double value)",FH_SCRIPT_PTR_OBJLAST(SetRNd));
    m("array<double>@ Column(const string &in column) const",FH_SCRIPT_PTR_OBJLAST(ColumnNums));
    m("array<string>@ ColumnText(const string &in column) const",FH_SCRIPT_PTR_OBJLAST(ColumnTexts));
    m("array<string>@ Row(int row) const",FH_SCRIPT_PTR_OBJLAST(RowTexts));
    m("void AddColumn(const string &in column, const string &in fill = \"\")",FH_SCRIPT_PTR_OBJLAST(AddColumnS));
    m("void AddColumn(const string &in column, const array<double> &in values)",FH_SCRIPT_PTR_OBJLAST(AddColumnN));
    m("void AddColumn(const string &in column, const array<string> &in values)",FH_SCRIPT_PTR_OBJLAST(AddColumnT));
    m("void RemoveColumn(const string &in column)",FH_SCRIPT_PTR_OBJLAST(RemoveColumn));
    m("void RenameColumn(const string &in column, const string &in new_name)",FH_SCRIPT_PTR_OBJLAST(RenameColumn));
    m("int AddRow()",FH_SCRIPT_PTR_OBJLAST(AddRowEmpty));
    m("int AddRow(const array<string> &in values)",FH_SCRIPT_PTR_OBJLAST(AddRowValues));
    m("void RemoveRow(int row)",FH_SCRIPT_PTR_OBJLAST(RemoveRow));
    m("Table@ Query(const string &in sql) const",FH_SCRIPT_PTR_OBJLAST(SqlS));
    m("Table@ Filter(const string &in where) const",FH_SCRIPT_PTR_OBJLAST(FilterS));
    m("array<int>@ Where(const string &in where) const",FH_SCRIPT_PTR_OBJLAST(WhereS));
    m("void Calculate(const string &in column, const string &in expression)",FH_SCRIPT_PTR_OBJLAST(CalculateS));
    m("Table@ Sort(const string &in column, bool ascending = true) const",FH_SCRIPT_PTR_OBJLAST(SortS));
    m("Table@ Select(const array<string> &in columns) const",FH_SCRIPT_PTR_OBJLAST(SelectS));
    m("double Stat(const string &in column, const string &in statistic = \"mean\") const",FH_SCRIPT_PTR_OBJLAST(StatS));
    m("Table@ Describe() const",FH_SCRIPT_PTR_OBJLAST(DescribeS));
    m("double Correlation(const string &in a, const string &in b) const",FH_SCRIPT_PTR_OBJLAST(CorrelationS));
    m("Table@ GroupBy(const string &in key, const string &in column, const string &in statistic = \"mean\") const",FH_SCRIPT_PTR_OBJLAST(GroupByS));
    m("Table@ Join(const Table &in other, const string &in key, const string &in other_key) const",FH_SCRIPT_PTR_OBJLAST(JoinS));
    m("Table@ Copy() const",FH_SCRIPT_PTR_OBJLAST(Copy));
    m("string ToText(int max_rows = 20) const",FH_SCRIPT_PTR_OBJLAST(ToText));
    reg("Table@ LoadTable(const string &in file, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(Load),"Data/Tables","A table from a CSV file (the separator , ; tab or | is found; options header=false, separator=;) or a spreadsheet: Excel .xlsx (.xls when GDAL has its driver) or .ods (options sheet=name or number). The first row has the names of the columns. t[row, \"column\"] or t[row, column] (from 0) is a cell, t.Number(row, \"column\") a number, t.Column(\"column\") all numbers of a column.");
    reg("bool SaveTable(const Table &in table, const string &in file, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(Save),"Data/Tables","Saves a table as CSV (.csv, .tsv; options separator=;) or a spreadsheet (.xlsx, .ods; options sheet=name). Columns of numbers are numbers in a spreadsheet.");
    reg("Table@ AttributeTable(const Shapes &in shapes)",FH_SCRIPT_PTR_FUNCTION(AttributesS),"Data/Tables","The attributes of shapes as a table (a row per feature, of the first layer).");
    reg("bool SetAttributeTable(Shapes &inout shapes, const Table &in table)",FH_SCRIPT_PTR_FUNCTION(SetAttributesS),"Data/Tables","Writes the columns of a table into the attributes of shapes (a row per feature, in the same order); new columns become new attributes.");
    reg("array<int>@ FeaturesWhere(const Shapes &in shapes, const string &in where)",FH_SCRIPT_PTR_FUNCTION(FeaturesWhereS),"Data/Tables","The features (from 0) whose attributes match an SQL condition (SQLite: traffic > 500 AND type = 'primary'); MapSelectFeatures(layer, FeaturesWhere(shapes, where)) selects them on the map.");
}

#endif // FHTABLES_H
