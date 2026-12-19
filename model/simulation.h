#ifndef SIMULATION_H
#define SIMULATION_H

/*
 * Interactive simulations
 *
 * A Simulation is a model that advances in time step by step (for example the dynamic FullFlood model). It is set up
 * from the parameters of a tool, and has a number of live maps (water height, velocity, ...) that can be shown while it
 * runs. SimulationRunner runs a simulation in a background thread that can be paused, stepped, slowed down and stopped,
 * and keeps a copy of the live maps (a snapshot) that the user interface can take at any moment without waiting for the
 * model.
 *
 * Every simulation type is registered once (RegisterSimulationType) and then
 *  - can be started interactively from the simulation panel,
 *  - is also a normal tool (it runs to the end, its final maps are added to the data catalog), so it can be used from
 *    scripts and the toolbox.
 */

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <thread>
#include <atomic>
#include <functional>
#include <chrono>
#include <condition_variable>
#include <limits>
#include <cmath>
#include "../common/registry/toolregistry.h"
#include "../geospatial/map/map.h"

struct SimulationMap
{
    std::string name;          // Water height, Velocity, ...
    std::string unit;
    GeoMapf * map = nullptr;    // owned by the simulation, only read while the simulation is not stepping
};

class Simulation
{
public:
    virtual ~Simulation() {}

    // set up the simulation from the parameters, false with an error in ctx.error when it can not
    virtual bool Init(ToolContext & ctx) = 0;
    // advance one step, false when the simulation can not continue (error in ctx.error)
    virtual bool Step(ToolContext & ctx) = 0;

    virtual double Time() const = 0;       // current time (seconds)
    virtual double EndTime() const = 0;    // time at which the simulation is done (seconds)
    virtual bool Done() const { return Time() >= EndTime(); }

    // maps that can be shown while the simulation runs
    virtual std::vector<SimulationMap> LiveMaps() = 0;
    // the live maps that are kept over time for the time slider (empty: the first live map), known once Init is done
    virtual std::vector<std::string> HistoryMaps() { return {}; }
    // statistics shown in the panel (name, value)
    virtual std::vector<std::pair<std::string,std::string>> Statistics() { return {}; }
    // the water balance now (name with its unit, value), drawn over time in the interface
    virtual std::vector<std::pair<std::string,double>> Balance() { return {}; }
    // vector data the simulation uses, for the interface to show on request (name, file): boundary conditions, rivers,
    // culverts; known once Init is done
    virtual std::vector<std::pair<std::string,std::string>> InputFiles() { return {}; }
    // brings the live maps up to date before they are read (for simulations that keep their state elsewhere, a GPU)
    virtual void Sync() {}
    // the results at the end (or when stopped), as outputs of the tool
    virtual void Finish(ToolContext & ctx) = 0;
};

struct SimulationType
{
    ToolInfo tool;                                          // parameters, description; tool.run is set when registering
    std::function<std::unique_ptr<Simulation>()> create;
};

inline std::vector<SimulationType> & GetSimulationTypes()
{
    static std::vector<SimulationType> types;
    return types;
}

inline const SimulationType * FindSimulationType(const std::string & id)
{
    for(const SimulationType & t : GetSimulationTypes())
    {
        if(t.tool.id == id)
        {
            return &t;
        }
    }
    return nullptr;
}

// copy of the live maps of a simulation at one moment
struct SimulationSnapshot
{
    size_t version = 0;
    double time = 0.0;
    double end_time = 0.0;
    std::vector<std::string> names;
    std::vector<std::string> units;
    std::vector<std::shared_ptr<GeoMapf>> maps;
    std::vector<std::pair<std::string,std::string>> stats;
    std::vector<std::pair<std::string,double>> balance;
};

class SimulationRunner
{
public:
    enum class State
    {
        Idle = 0,
        Running = 1,
        Paused = 2,
        Done = 3,
        Failed = 4,
        Stopped = 5,
        Starting = 6
    };

private:
    std::unique_ptr<Simulation> m_Sim;
    std::shared_ptr<ToolContext> m_Ctx;
    std::string m_TypeId;
    std::thread m_Thread;
    std::mutex m_Mutex;
    std::condition_variable m_Cond;
    std::atomic<int> m_State{(int)(State::Idle)};
    std::atomic<bool> m_Stop{false};
    std::atomic<bool> m_RunAfterInit{true};
    std::atomic<int> m_StepRequests{0};
    std::atomic<double> m_Delay{0.0};          // seconds to wait after each step (to slow down a fast simulation)
    std::atomic<double> m_SnapshotInterval{0.25};
    std::atomic<size_t> m_Steps{0};
    std::atomic<double> m_StepSeconds{0.0};
    bool m_FinishOnStop = true;

    std::mutex m_SnapMutex;
    SimulationSnapshot m_Snapshot;
    std::mutex m_BalanceMutex;
    std::vector<double> m_BalanceTimes;
    std::vector<std::string> m_BalanceNames;
    std::vector<std::vector<double>> m_BalanceValues;

    // history: copies of maps over time, to scroll through the results and to make time series of a point
    std::mutex m_HistMutex;
    std::vector<std::string> m_HistoryNames;                       // maps that are kept (empty: the first live map)
    std::vector<double> m_HistoryTimes;
    std::vector<std::vector<std::shared_ptr<GeoMapf>>> m_HistoryFrames;   // [frame][map]
    double m_HistoryInterval = 0.0;                                // seconds of simulation time (0: every step)
    double m_HistoryBudgetMB = 1500.0;
    double m_LastHistoryTime = -1e30;

    inline void RecordHistory(bool force)
    {
        double t = m_Sim->Time();
        if(!force && t < m_LastHistoryTime + m_HistoryInterval)
        {
            return;
        }
        m_Sim->Sync();
        std::vector<SimulationMap> live = m_Sim->LiveMaps();
        std::vector<std::shared_ptr<GeoMapf>> frame;
        std::lock_guard<std::mutex> lock(m_HistMutex);
        if(m_HistoryNames.empty() && !live.empty())
        {
            m_HistoryNames.push_back(live[0].name);
        }
        double bytes = 0.0;
        for(const std::string & n : m_HistoryNames)
        {
            std::shared_ptr<GeoMapf> m;
            for(const SimulationMap & l : live)
            {
                if(l.name == n && l.map != nullptr)
                {
                    m = std::shared_ptr<GeoMapf>(l.map->GetCopy());
                    bytes += (double)(m->nrRows()) * (double)(m->nrCols()) * 4.0;
                }
            }
            frame.push_back(m);
        }
        m_HistoryTimes.push_back(t);
        m_HistoryFrames.push_back(frame);
        m_LastHistoryTime = t;
        //over the memory budget: keep every second frame (the first and the last stay), and record half as often
        if(bytes * (double)(m_HistoryFrames.size()) > m_HistoryBudgetMB * 1024.0 * 1024.0 && m_HistoryFrames.size() > 4)
        {
            std::vector<double> times;
            std::vector<std::vector<std::shared_ptr<GeoMapf>>> frames;
            for(size_t i = 0; i < m_HistoryFrames.size(); i++)
            {
                if(i % 2 == 0 || i + 1 == m_HistoryFrames.size())
                {
                    times.push_back(m_HistoryTimes[i]);
                    frames.push_back(m_HistoryFrames[i]);
                }
            }
            m_HistoryTimes.swap(times);
            m_HistoryFrames.swap(frames);
            m_HistoryInterval = std::max(m_HistoryInterval * 2.0,1.0);
        }
    }

    inline void TakeSnapshot()
    {
        m_Sim->Sync();
        std::vector<SimulationMap> live = m_Sim->LiveMaps();
        SimulationSnapshot s;
        s.time = m_Sim->Time();
        s.end_time = m_Sim->EndTime();
        s.stats = m_Sim->Statistics();
        s.balance = m_Sim->Balance();
        if(!s.balance.empty())
        {
            std::lock_guard<std::mutex> lock(m_BalanceMutex);
            if(m_BalanceTimes.empty() || s.time > m_BalanceTimes.back())
            {
                m_BalanceTimes.push_back(s.time);
                m_BalanceNames.clear();
                for(size_t i = 0; i < s.balance.size(); i++)
                {
                    m_BalanceNames.push_back(s.balance[i].first);
                    if(m_BalanceValues.size() <= i) m_BalanceValues.resize(i + 1);
                    m_BalanceValues[i].resize(m_BalanceTimes.size() - 1,0.0);
                    m_BalanceValues[i].push_back(s.balance[i].second);
                }
            }
        }
        s.stats.insert(s.stats.begin(),std::pair<std::string,std::string>("Steps",std::to_string((size_t)m_Steps)));
        for(const SimulationMap & m : live)
        {
            if(m.map == nullptr)
            {
                continue;
            }
            s.names.push_back(m.name);
            s.units.push_back(m.unit);
            s.maps.push_back(std::shared_ptr<GeoMapf>(m.map->GetCopy()));
        }
        std::lock_guard<std::mutex> lock(m_SnapMutex);
        s.version = m_Snapshot.version + 1;
        m_Snapshot = std::move(s);
    }

    inline void Loop()
    {
        auto last_snap = std::chrono::steady_clock::now();
        while(!m_Stop)
        {
            {
                std::unique_lock<std::mutex> lock(m_Mutex);
                m_Cond.wait(lock,[this]()
                {
                    return m_Stop || (State)(m_State.load()) == State::Running || m_StepRequests > 0;
                });
            }
            if(m_Stop)
            {
                break;
            }
            bool single = (State)(m_State.load()) != State::Running;
            if(single)
            {
                m_StepRequests--;
            }

            auto t0 = std::chrono::steady_clock::now();
            bool ok = false;
            try
            {
                ok = m_Sim->Step(*m_Ctx);
            }catch(std::exception & e)
            {
                m_Ctx->error = e.what();
            }catch(...)
            {
                m_Ctx->error = "Unknown error in the simulation step";
            }
            auto t1 = std::chrono::steady_clock::now();
            m_StepSeconds = std::chrono::duration<double>(t1 - t0).count();
            m_Steps++;
            if(m_Sim->EndTime() > 0.0)
            {
                m_Ctx->Progress(m_Sim->Time()/m_Sim->EndTime());
            }

            RecordHistory(false);
            bool done = m_Sim->Done();
            if(!ok || done || single || std::chrono::duration<double>(t1 - last_snap).count() >= m_SnapshotInterval)
            {
                TakeSnapshot();
                last_snap = t1;
            }
            if(!ok)
            {
                m_Ctx->Log("Simulation stopped: " + m_Ctx->error);
                m_State = (int)(State::Failed);
                break;
            }
            if(done)
            {
                m_Ctx->Log("Simulation done");
                m_Sim->Finish(*m_Ctx);
                m_State = (int)(State::Done);
                break;
            }
            double delay = m_Delay;
            if(delay > 0.0)
            {
                std::unique_lock<std::mutex> lock(m_Mutex);
                m_Cond.wait_for(lock,std::chrono::duration<double>(delay),[this](){ return m_Stop.load(); });
            }
        }
        if(m_Stop && m_FinishOnStop && (State)(m_State.load()) != State::Done && (State)(m_State.load()) != State::Failed)
        {
            m_Ctx->Log("Simulation stopped at " + std::to_string(m_Sim->Time()/3600.0) + " hours");
            m_Sim->Finish(*m_Ctx);
            TakeSnapshot();
            m_State = (int)(State::Stopped);
        }
    }

public:
    inline ~SimulationRunner()
    {
        m_FinishOnStop = false;
        Stop();
    }

    // set up a simulation of a type with the parameters in ctx. The parameters are checked here (false when they are
    // not valid), the set up itself is done in the background (state Starting, then Running or Paused, or Failed)
    inline bool Start(const std::string & type_id, std::shared_ptr<ToolContext> ctx, bool run = true)
    {
        Stop();
        const SimulationType * type = FindSimulationType(type_id);
        if(type == nullptr)
        {
            ctx->error = "No simulation " + type_id;
            return false;
        }
        type->tool.ApplyDefaults(ctx->args);
        std::string err = type->tool.Validate(ctx->args);
        if(!err.empty())
        {
            ctx->error = err;
            return false;
        }
        m_TypeId = type_id;
        m_Ctx = ctx;
        if(m_Ctx->output_category.empty())
        {
            m_Ctx->output_category = "Results/" + type->tool.name;
        }
        m_Sim = type->create();
        m_Steps = 0;
        {
            std::lock_guard<std::mutex> lock(m_HistMutex);
            m_HistoryTimes.clear();
            m_HistoryFrames.clear();
            m_LastHistoryTime = -1e30;
        }
        m_Stop = false;
        m_StepRequests = 0;
        m_FinishOnStop = true;
        m_RunAfterInit = run;
        m_State = (int)(State::Starting);
        m_Ctx->Log("Setting up " + type->tool.name);
        m_Thread = FFRunThread([this]()
        {
            bool ok = false;
            try
            {
                ok = m_Sim->Init(*m_Ctx);
            }catch(std::exception & e)
            {
                m_Ctx->error = e.what();
            }catch(...)
            {
                m_Ctx->error = "Unknown error while setting up the simulation";
            }
            if(!ok)
            {
                m_Ctx->Log("Could not set up the simulation: " + m_Ctx->error);
                m_State = (int)(State::Failed);
                return;
            }
            {
                // the maps the interface did not choose: those of the simulation
                std::lock_guard<std::mutex> lock(m_HistMutex);
                if(m_HistoryNames.empty()) m_HistoryNames = m_Sim->HistoryMaps();
            }
            TakeSnapshot();
            RecordHistory(true);
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_State = (int)(m_RunAfterInit? State::Running : State::Paused);
            }
            m_Ctx->Log("Set up done");
            Loop();
        });
        return true;
    }

    inline void Play()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if(GetState() == State::Starting)
            {
                m_RunAfterInit = true;
            }
            if(GetState() == State::Paused)
            {
                m_State = (int)(State::Running);
            }
        }
        m_Cond.notify_all();
    }
    inline void Pause()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(GetState() == State::Starting)
        {
            m_RunAfterInit = false;
        }
        if(GetState() == State::Running)
        {
            m_State = (int)(State::Paused);
        }
    }
    inline void StepOnce()
    {
        if(GetState() == State::Paused || GetState() == State::Starting)
        {
            m_StepRequests++;
            m_Cond.notify_all();
        }
    }
    // stops the simulation, the results so far are added as outputs
    inline void Stop()
    {
        m_Stop = true;
        m_Cond.notify_all();
        if(m_Thread.joinable())
        {
            m_Thread.join();
        }
    }
    inline void SetDelay(double seconds)
    {
        m_Delay = std::max(0.0,seconds);
        m_Cond.notify_all();
    }
    inline double Delay() const { return m_Delay; }

    inline State GetState() const { return (State)(m_State.load()); }
    inline bool Active() const
    {
        State s = GetState();
        return s == State::Running || s == State::Paused || s == State::Starting;
    }
    inline size_t Steps() const { return m_Steps; }
    inline double StepSeconds() const { return m_StepSeconds; }
    inline std::shared_ptr<ToolContext> Context() const { return m_Ctx; }
    inline const std::string & TypeId() const { return m_TypeId; }

    // --- history ---
    // the maps that are kept over time (set before Start, empty: the first live map)
    inline void SetHistoryMaps(const std::vector<std::string> & names)
    {
        std::lock_guard<std::mutex> lock(m_HistMutex);
        m_HistoryNames = names;
    }
    inline void SetHistoryInterval(double seconds) { m_HistoryInterval = std::max(0.0,seconds); }
    inline void SetHistoryBudgetMB(double mb) { m_HistoryBudgetMB = std::max(10.0,mb); }
    inline std::vector<std::string> HistoryNames()
    {
        std::lock_guard<std::mutex> lock(m_HistMutex);
        return m_HistoryNames;
    }
    inline size_t HistoryCount()
    {
        std::lock_guard<std::mutex> lock(m_HistMutex);
        return m_HistoryTimes.size();
    }
    inline std::vector<double> HistoryTimes()
    {
        std::lock_guard<std::mutex> lock(m_HistMutex);
        return m_HistoryTimes;
    }
    // the frame closest to a time (seconds), nullptr when there is none
    inline std::shared_ptr<GeoMapf> HistoryFrame(const std::string & name, double time, double * frame_time = nullptr)
    {
        std::lock_guard<std::mutex> lock(m_HistMutex);
        int mi = -1;
        for(size_t i = 0; i < m_HistoryNames.size(); i++)
        {
            if(m_HistoryNames[i] == name || (name.empty() && i == 0))
            {
                mi = (int)i;
            }
        }
        if(mi < 0 || m_HistoryTimes.empty())
        {
            return nullptr;
        }
        size_t best = 0;
        for(size_t i = 0; i < m_HistoryTimes.size(); i++)
        {
            if(std::fabs(m_HistoryTimes[i] - time) < std::fabs(m_HistoryTimes[best] - time))
            {
                best = i;
            }
        }
        if(frame_time != nullptr)
        {
            *frame_time = m_HistoryTimes[best];
        }
        return m_HistoryFrames[best][mi];
    }
    // values of a map over time at a location (coordinates of the map), nan where outside the map
    inline std::vector<std::pair<double,double>> HistorySeries(const std::string & name, double x, double y)
    {
        std::vector<std::pair<double,double>> ret;
        std::lock_guard<std::mutex> lock(m_HistMutex);
        int mi = -1;
        for(size_t i = 0; i < m_HistoryNames.size(); i++)
        {
            if(m_HistoryNames[i] == name || (name.empty() && i == 0))
            {
                mi = (int)i;
            }
        }
        if(mi < 0)
        {
            return ret;
        }
        for(size_t f = 0; f < m_HistoryFrames.size(); f++)
        {
            const std::shared_ptr<GeoMapf> & m = m_HistoryFrames[f][mi];
            double v = std::numeric_limits<double>::quiet_NaN();
            if(m)
            {
                int c = (int)std::floor((x - m->west())/m->cellSizeX());
                int r = (int)std::floor((y - m->north())/m->cellSizeY());
                if(r >= 0 && c >= 0 && r < m->nrRows() && c < m->nrCols() && !pcr::isMV(m->data[r][c]))
                {
                    v = m->data[r][c];
                }
            }
            ret.push_back({m_HistoryTimes[f],v});
        }
        return ret;
    }

    // the water balance over time: the times (s), the names, and per name the values
    inline void BalanceHistory(std::vector<double> & times, std::vector<std::string> & names, std::vector<std::vector<double>> & values)
    {
        std::lock_guard<std::mutex> lock(m_BalanceMutex);
        times = m_BalanceTimes;
        names = m_BalanceNames;
        values = m_BalanceValues;
    }

    // the vector data of the simulation (boundary conditions, rivers, culverts), once it is set up
    inline std::vector<std::pair<std::string,std::string>> InputFiles()
    {
        State st = (State)(m_State.load());
        if(!m_Sim || st == State::Idle || st == State::Starting) return {};
        return m_Sim->InputFiles();
    }

    inline size_t SnapshotVersion()
    {
        std::lock_guard<std::mutex> lock(m_SnapMutex);
        return m_Snapshot.version;
    }
    inline SimulationSnapshot Snapshot()
    {
        std::lock_guard<std::mutex> lock(m_SnapMutex);
        return m_Snapshot;
    }
};

inline const char * SimulationStateName(SimulationRunner::State s)
{
    switch(s)
    {
        case SimulationRunner::State::Idle: return "Idle";
        case SimulationRunner::State::Running: return "Running";
        case SimulationRunner::State::Paused: return "Paused";
        case SimulationRunner::State::Done: return "Done";
        case SimulationRunner::State::Failed: return "Failed";
        case SimulationRunner::State::Stopped: return "Stopped";
        case SimulationRunner::State::Starting: return "Setting up";
    }
    return "";
}

// the live form of a tool that is already registered (and runs to the end on its own): only the simulation type, the
// tool (and its script function) is not registered again
inline void RegisterLiveForm(const ToolInfo & tool, std::function<std::unique_ptr<Simulation>()> create)
{
    std::vector<SimulationType> & types = GetSimulationTypes();
    for(SimulationType & t : types)
    {
        if(t.tool.id == tool.id)
        {
            t.tool = tool;
            t.create = create;
            return;
        }
    }
    types.push_back(SimulationType{tool,create});
}

// registers a simulation type, also as a tool that runs the simulation to the end
inline void RegisterSimulationType(ToolInfo tool, std::function<std::unique_ptr<Simulation>()> create)
{
    auto create_c = create;
    tool.run = [create_c](ToolContext & ctx) -> bool
    {
        std::unique_ptr<Simulation> sim = create_c();
        if(!sim->Init(ctx))
        {
            return false;
        }
        while(!sim->Done())
        {
            if(ctx.Cancelled())
            {
                ctx.Log("Cancelled, the results so far are kept");
                break;
            }
            if(!sim->Step(ctx))
            {
                return false;
            }
            if(sim->EndTime() > 0.0)
            {
                ctx.Progress(sim->Time()/sim->EndTime());
            }
        }
        sim->Finish(ctx);
        return true;
    };
    if(tool.origin.empty())
    {
        tool.origin = "Simulation";
    }
    std::vector<SimulationType> & types = GetSimulationTypes();
    for(SimulationType & t : types)
    {
        if(t.tool.id == tool.id)
        {
            t.tool = tool;
            t.create = create;
            GetToolRegistry().Register(tool);
            return;
        }
    }
    types.push_back(SimulationType{tool,create});
    GetToolRegistry().Register(tool);
}

#endif // SIMULATION_H
