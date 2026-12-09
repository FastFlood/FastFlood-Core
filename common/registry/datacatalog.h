#ifndef DATACATALOG_H
#define DATACATALOG_H

/*
 * Data catalog
 *
 * Every dataset the application works with (rasters, vector layers, tables, text, simulation states, ...) is a DataItem in
 * the catalog: a named, categorized, tagged and searchable handle to the data, with a description, the source it came from
 * and free metadata. The data itself is held through TypedDataItem<T>, so any type can be stored without the catalog
 * knowing it.
 *
 * What can be done with a type of data (loading, saving in which formats, a short description) is registered once per type
 * in the DataTypeRegistry (see DataTypeInfo). The file formats come from GDAL for rasters and vector data (see datasetio.h),
 * other types register their own. A new kind of data is supported by registering a DataTypeInfo for it, nothing else in
 * the catalog, the scripting or the user interface needs to change.
 *
 * Objects derived from Object (maps, shapes) are reference counted by the scripting engine as well, the catalog holds them
 * with Ref<T> so a script releasing its handle does not delete data that is still in the catalog. Other types are held with
 * std::shared_ptr.
 */

#include <string>
#include <vector>
#include <map>
#include <deque>
#include <memory>
#include <mutex>
#include <functional>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <type_traits>
#include <typeindex>
#include <cctype>
#include "../object.h"

// broad kind of a dataset, used for grouping, icons and the choice of file formats
enum class DataKind
{
    Raster = 0,
    Vector = 1,
    Table = 2,
    Text = 3,
    State = 4,
    Other = 5
};

inline const char * DataKindName(DataKind k)
{
    switch(k)
    {
        case DataKind::Raster: return "Raster";
        case DataKind::Vector: return "Vector";
        case DataKind::Table: return "Table";
        case DataKind::Text: return "Text";
        case DataKind::State: return "Simulation state";
        default: return "Other";
    }
}

// a file format in which a type of data can be saved or from which it can be loaded
struct DataFormat
{
    std::string driver;      // driver name (GDAL short name for rasters and vectors, for example GTiff, COG, GPKG)
    std::string name;        // long name shown to the user
    std::string extension;   // main file extension, without dot
    bool can_read = true;
    bool can_write = true;
};

// --- holders of the data -----------------------------------------------------------------------------------------------

// how a type is held: with Ref<T> for objects that are reference counted (derived from Object), otherwise std::shared_ptr
template<typename T, bool IS_OBJECT = std::is_base_of_v<Object,T>>
struct DataHolder
{
    std::shared_ptr<T> ptr;
    DataHolder() = default;
    explicit DataHolder(T * p) : ptr(p) {}
    explicit DataHolder(std::shared_ptr<T> p) : ptr(std::move(p)) {}
    T * Get() const { return ptr.get(); }
};

template<typename T>
struct DataHolder<T,true>
{
    Ref<T> ptr;
    DataHolder() = default;
    explicit DataHolder(T * p) : ptr(p) {}
    T * Get() const { return const_cast<T*>(ptr.Get()); }
};

// --- data items --------------------------------------------------------------------------------------------------------

class DataItem
{
protected:
    std::string m_Name;
    std::string m_Category;
    std::string m_Description;
    std::string m_Source;
    std::vector<std::string> m_Tags;
    std::map<std::string,std::string> m_Meta;
    std::type_index m_Type = std::type_index(typeid(void));
    std::string m_TypeName;
    DataKind m_Kind = DataKind::Other;
    std::chrono::system_clock::time_point m_Created = std::chrono::system_clock::now();
    bool m_Modified = false;

public:
    virtual ~DataItem() = default;

    const std::string & Name() const { return m_Name; }
    const std::string & Category() const { return m_Category; }
    const std::string & Description() const { return m_Description; }
    const std::string & Source() const { return m_Source; }
    const std::vector<std::string> & Tags() const { return m_Tags; }
    const std::map<std::string,std::string> & Meta() const { return m_Meta; }
    std::type_index Type() const { return m_Type; }
    const std::string & TypeName() const { return m_TypeName; }
    DataKind Kind() const { return m_Kind; }
    std::chrono::system_clock::time_point Created() const { return m_Created; }
    bool IsModified() const { return m_Modified; }

    void SetName(const std::string & s) { m_Name = s; }
    void SetCategory(const std::string & s) { m_Category = s; }
    void SetDescription(const std::string & s) { m_Description = s; }
    void SetSource(const std::string & s) { m_Source = s; }
    void SetTags(const std::vector<std::string> & t) { m_Tags = t; }
    void AddTag(const std::string & t)
    {
        if(std::find(m_Tags.begin(),m_Tags.end(),t) == m_Tags.end())
        {
            m_Tags.push_back(t);
        }
    }
    void SetMeta(const std::string & key, const std::string & value) { m_Meta[key] = value; }
    std::string GetMeta(const std::string & key, const std::string & def = "") const
    {
        auto it = m_Meta.find(key);
        return it == m_Meta.end()? def : it->second;
    }
    void SetModified(bool m) { m_Modified = m; }

    // pointer to the data (the type is Type())
    virtual void * Raw() const = 0;

    // the data as type T, or nullptr when it holds another type
    template<typename T>
    T * As() const
    {
        if(m_Type != std::type_index(typeid(T)))
        {
            return nullptr;
        }
        return static_cast<T*>(Raw());
    }

    template<typename T>
    bool Is() const { return m_Type == std::type_index(typeid(T)); }

    // does the item match the search text: every word of it must be found (case insensitive) in the name, category,
    // type, description, tags or source
    bool Matches(const std::string & query) const
    {
        auto lower = [](std::string s){ std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); }); return s; };
        std::string hay = lower(m_Name + " " + m_Category + " " + m_TypeName + " " + DataKindName(m_Kind) + " " + m_Description + " " + m_Source);
        for(const std::string & t : m_Tags)
        {
            hay += " " + lower(t);
        }
        std::string q = lower(query);
        size_t pos = 0;
        while(pos < q.size())
        {
            size_t end = q.find(' ',pos);
            if(end == std::string::npos)
            {
                end = q.size();
            }
            std::string word = q.substr(pos,end-pos);
            if(!word.empty() && hay.find(word) == std::string::npos)
            {
                return false;
            }
            pos = end + 1;
        }
        return true;
    }
};

template<typename T>
class TypedDataItem : public DataItem
{
    DataHolder<T> m_Data;

public:
    TypedDataItem(DataHolder<T> data, const std::string & type_name, DataKind kind) : m_Data(std::move(data))
    {
        m_Type = std::type_index(typeid(T));
        m_TypeName = type_name;
        m_Kind = kind;
    }

    void * Raw() const override { return m_Data.Get(); }
    T * Data() const { return m_Data.Get(); }
};

// --- data types --------------------------------------------------------------------------------------------------------

// what can be done with one type of data, registered once per type (see RegisterDataType)
struct DataTypeInfo
{
    std::type_index type = std::type_index(typeid(void));
    std::string name;                 // type name (also the name of the type in the scripting language, Map, Shapes, ...)
    DataKind kind = DataKind::Other;

    // formats it can be read from and saved in (asked when needed, GDAL drivers can be added at run time)
    std::function<std::vector<DataFormat>()> formats;
    // load a file into a new item (nullptr when it can not), and save an item to a file with the given format driver
    // (empty: from the extension)
    std::function<std::shared_ptr<DataItem>(const std::string & path)> load;
    std::function<bool(const DataItem & item, const std::string & path, const std::string & driver)> save;
    // short description of the contents (size, extent, statistics), for the user interface
    std::function<std::string(const DataItem & item)> describe;
    // an item around a pointer to data of this type (for data that comes from the scripting language)
    std::function<std::shared_ptr<DataItem>(void * raw)> wrap;
    // the georeference of an output that an algorithm left without one, from an input on the same grid (out and like
    // are of this type; returns whether it was taken). Called for the outputs of every tool, see ToolContext::Output.
    std::function<bool(void * out, const void * like)> inherit_reference;
};

class DataTypeRegistry
{
    std::mutex m_Mutex;
    //(a deque: the pointers returned by Find stay valid when more types are registered)
    std::deque<DataTypeInfo> m_Types;

public:
    static DataTypeRegistry & Get()
    {
        static DataTypeRegistry reg;
        return reg;
    }

    void Register(const DataTypeInfo & info)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(DataTypeInfo & t : m_Types)
        {
            if(t.type == info.type)
            {
                t = info;
                return;
            }
        }
        m_Types.push_back(info);
    }

    const DataTypeInfo * Find(std::type_index type)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(const DataTypeInfo & t : m_Types)
        {
            if(t.type == type)
            {
                return &t;
            }
        }
        return nullptr;
    }

    const DataTypeInfo * FindByName(const std::string & name)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(const DataTypeInfo & t : m_Types)
        {
            if(t.name == name)
            {
                return &t;
            }
        }
        return nullptr;
    }

    std::vector<DataTypeInfo> All()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return std::vector<DataTypeInfo>(m_Types.begin(),m_Types.end());
    }
};

// type information with the type, name, kind and wrap function of T filled in (formats, load, save and describe are added
// by the caller)
template<typename T>
inline DataTypeInfo MakeDataTypeInfo(const std::string & name, DataKind kind)
{
    DataTypeInfo info;
    info.type = std::type_index(typeid(T));
    info.name = name;
    info.kind = kind;
    info.wrap = [name, kind](void * raw) -> std::shared_ptr<DataItem> {
        if(raw == nullptr)
        {
            return nullptr;
        }
        if constexpr(std::is_base_of_v<Object,T>)
        {
            return std::make_shared<TypedDataItem<T>>(DataHolder<T>(static_cast<T*>(raw)),name,kind);
        }else
        {
            //not reference counted: the item does not own the data
            return std::make_shared<TypedDataItem<T>>(DataHolder<T>(std::shared_ptr<T>(static_cast<T*>(raw),[](T*){})),name,kind);
        }
    };
    return info;
}

// name and kind of a type known at compile time (specialized next to the type, see datasetio.h), so tools can be
// registered before the data types are
template<typename T>
struct DataTypeDefaultName
{
    static const char * Name() { return nullptr; }
    static DataKind Kind() { return DataKind::Other; }
};

// name and kind of a type, from its registration, or its default name, or the C++ type name
template<typename T>
inline std::pair<std::string,DataKind> DataTypeNameKind()
{
    const DataTypeInfo * info = DataTypeRegistry::Get().Find(std::type_index(typeid(T)));
    if(info != nullptr)
    {
        return {info->name,info->kind};
    }
    if(DataTypeDefaultName<T>::Name() != nullptr)
    {
        return {DataTypeDefaultName<T>::Name(),DataTypeDefaultName<T>::Kind()};
    }
    return {typeid(T).name(),DataKind::Other};
}

// --- the catalog -------------------------------------------------------------------------------------------------------

class DataCatalog
{
    mutable std::recursive_mutex m_Mutex;
    std::vector<std::shared_ptr<DataItem>> m_Items;
    std::atomic<size_t> m_Version{0};
    std::map<size_t,std::function<void()>> m_Listeners;
    size_t m_NextListener = 1;

    void Changed()
    {
        m_Version++;
        std::map<size_t,std::function<void()>> listeners;
        {
            std::lock_guard<std::recursive_mutex> lock(m_Mutex);
            listeners = m_Listeners;
        }
        for(auto & l : listeners)
        {
            l.second();
        }
    }

    std::string UniqueNameLocked(const std::string & name) const
    {
        std::string base = name.empty()? std::string("data") : name;
        auto exists = [this](const std::string & n){
            for(const auto & it : m_Items)
            {
                if(it->Name() == n)
                {
                    return true;
                }
            }
            return false;
        };
        if(!exists(base))
        {
            return base;
        }
        for(int i = 2; ; i++)
        {
            std::string n = base + " (" + std::to_string(i) + ")";
            if(!exists(n))
            {
                return n;
            }
        }
    }

public:
    static DataCatalog & Get()
    {
        static DataCatalog cat;
        return cat;
    }

    // incremented on every change, the user interface compares it to know when to refresh
    size_t Version() const { return m_Version; }

    // called after every change (from the thread that made the change)
    size_t AddListener(std::function<void()> f)
    {
        std::lock_guard<std::recursive_mutex> lock(m_Mutex);
        size_t id = m_NextListener++;
        m_Listeners[id] = std::move(f);
        return id;
    }
    void RemoveListener(size_t id)
    {
        std::lock_guard<std::recursive_mutex> lock(m_Mutex);
        m_Listeners.erase(id);
    }

    std::string UniqueName(const std::string & name) const
    {
        std::lock_guard<std::recursive_mutex> lock(m_Mutex);
        return UniqueNameLocked(name);
    }

    // add an item, with a unique name (an existing name gets a number)
    std::shared_ptr<DataItem> Add(std::shared_ptr<DataItem> item)
    {
        if(!item)
        {
            return item;
        }
        {
            std::lock_guard<std::recursive_mutex> lock(m_Mutex);
            item->SetName(UniqueNameLocked(item->Name()));
            m_Items.push_back(item);
        }
        Changed();
        return item;
    }

    // add data of any type (T * of a reference counted object is taken over, its count is increased)
    template<typename T>
    std::shared_ptr<DataItem> Add(T * data, const std::string & name, const std::string & category = "", const std::string & description = "", const std::string & source = "")
    {
        if(data == nullptr)
        {
            return nullptr;
        }
        auto nk = DataTypeNameKind<T>();
        auto item = std::make_shared<TypedDataItem<T>>(DataHolder<T>(data),nk.first,nk.second);
        item->SetName(name);
        item->SetCategory(category);
        item->SetDescription(description);
        item->SetSource(source);
        return Add(item);
    }

    // add or replace the data of an item with this name (keeps the category, tags and description of the old item)
    template<typename T>
    std::shared_ptr<DataItem> Set(T * data, const std::string & name, const std::string & category = "")
    {
        std::shared_ptr<DataItem> old = Find(name);
        if(old)
        {
            auto nk = DataTypeNameKind<T>();
            auto item = std::make_shared<TypedDataItem<T>>(DataHolder<T>(data),nk.first,nk.second);
            item->SetName(name);
            item->SetCategory(category.empty()? old->Category() : category);
            item->SetDescription(old->Description());
            item->SetSource(old->Source());
            item->SetTags(old->Tags());
            {
                std::lock_guard<std::recursive_mutex> lock(m_Mutex);
                for(auto & it : m_Items)
                {
                    if(it == old)
                    {
                        it = item;
                    }
                }
            }
            Changed();
            return item;
        }
        return Add<T>(data,name,category);
    }

    bool Remove(const std::string & name)
    {
        bool removed = false;
        {
            std::lock_guard<std::recursive_mutex> lock(m_Mutex);
            auto it = std::remove_if(m_Items.begin(),m_Items.end(),[&](const std::shared_ptr<DataItem> & i){ return i->Name() == name; });
            removed = it != m_Items.end();
            m_Items.erase(it,m_Items.end());
        }
        if(removed)
        {
            Changed();
        }
        return removed;
    }

    bool Rename(const std::string & name, const std::string & new_name)
    {
        std::shared_ptr<DataItem> item = Find(name);
        if(!item || new_name.empty())
        {
            return false;
        }
        {
            std::lock_guard<std::recursive_mutex> lock(m_Mutex);
            item->SetName(UniqueNameLocked(new_name));
        }
        Changed();
        return true;
    }

    // update the properties of an item (the change is shown everywhere the catalog is shown)
    void Update(const std::shared_ptr<DataItem> & item, const std::function<void(DataItem &)> & f)
    {
        if(!item)
        {
            return;
        }
        {
            std::lock_guard<std::recursive_mutex> lock(m_Mutex);
            f(*item);
        }
        Changed();
    }

    void Clear()
    {
        {
            std::lock_guard<std::recursive_mutex> lock(m_Mutex);
            m_Items.clear();
        }
        Changed();
    }

    std::shared_ptr<DataItem> Find(const std::string & name) const
    {
        std::lock_guard<std::recursive_mutex> lock(m_Mutex);
        for(const auto & it : m_Items)
        {
            if(it->Name() == name)
            {
                return it;
            }
        }
        return nullptr;
    }

    // the data of an item as type T (nullptr when it is not there or of another type)
    template<typename T>
    T * FindData(const std::string & name) const
    {
        std::shared_ptr<DataItem> it = Find(name);
        return it? it->As<T>() : nullptr;
    }

    std::vector<std::shared_ptr<DataItem>> Items() const
    {
        std::lock_guard<std::recursive_mutex> lock(m_Mutex);
        return m_Items;
    }

    // items of one type
    template<typename T>
    std::vector<std::shared_ptr<DataItem>> ItemsOfType() const
    {
        std::vector<std::shared_ptr<DataItem>> ret;
        for(const auto & it : Items())
        {
            if(it->Is<T>())
            {
                ret.push_back(it);
            }
        }
        return ret;
    }

    // items that match a search text (see DataItem::Matches), optionally only of one kind
    std::vector<std::shared_ptr<DataItem>> Search(const std::string & query, int kind = -1) const
    {
        std::vector<std::shared_ptr<DataItem>> ret;
        for(const auto & it : Items())
        {
            if((kind < 0 || (int)(it->Kind()) == kind) && it->Matches(query))
            {
                ret.push_back(it);
            }
        }
        return ret;
    }

    // all categories in use, sorted (an item without category is in "Other")
    std::vector<std::string> Categories() const
    {
        std::vector<std::string> ret;
        for(const auto & it : Items())
        {
            std::string c = it->Category().empty()? std::string("Other") : it->Category();
            if(std::find(ret.begin(),ret.end(),c) == ret.end())
            {
                ret.push_back(c);
            }
        }
        std::sort(ret.begin(),ret.end());
        return ret;
    }

    // --- loading and saving through the registered data types ---

    // read a file with the first data type that can read it, without adding it to the catalog
    static std::shared_ptr<DataItem> Read(const std::string & path, const std::string & name = "", const std::string & category = "")
    {
        for(const DataTypeInfo & t : DataTypeRegistry::Get().All())
        {
            if(!t.load)
            {
                continue;
            }
            std::shared_ptr<DataItem> item = t.load(path);
            if(item)
            {
                if(!name.empty())
                {
                    item->SetName(name);
                }
                if(!category.empty())
                {
                    item->SetCategory(category);
                }
                item->SetSource(path);
                return item;
            }
        }
        return nullptr;
    }

    // load a file with the first data type that can read it (the item is added to the catalog)
    std::shared_ptr<DataItem> Load(const std::string & path, const std::string & name = "", const std::string & category = "")
    {
        std::shared_ptr<DataItem> item = Read(path,name,category);
        return item? Add(item) : nullptr;
    }

    // save an item to a file (driver empty: from the extension of the path)
    bool Save(const std::string & name, const std::string & path, const std::string & driver = "") const
    {
        std::shared_ptr<DataItem> item = Find(name);
        if(!item)
        {
            return false;
        }
        const DataTypeInfo * t = DataTypeRegistry::Get().Find(item->Type());
        if(t == nullptr || !t->save)
        {
            return false;
        }
        return t->save(*item,path,driver);
    }

    std::vector<DataFormat> Formats(const std::string & name) const
    {
        std::shared_ptr<DataItem> item = Find(name);
        if(!item)
        {
            return {};
        }
        const DataTypeInfo * t = DataTypeRegistry::Get().Find(item->Type());
        return (t != nullptr && t->formats)? t->formats() : std::vector<DataFormat>{};
    }

    std::string Describe(const std::shared_ptr<DataItem> & item) const
    {
        if(!item)
        {
            return "";
        }
        const DataTypeInfo * t = DataTypeRegistry::Get().Find(item->Type());
        return (t != nullptr && t->describe)? t->describe(*item) : item->TypeName();
    }
};

inline DataCatalog & GetDataCatalog()
{
    return DataCatalog::Get();
}

#endif // DATACATALOG_H
