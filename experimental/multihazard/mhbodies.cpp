// EXPERIMENTAL: the rigid bodies of the multi-hazard system with Jolt Physics (mhbodies.h)
#include "mhbodies.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/ContactListener.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <thread>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace fhexp
{
namespace multihazard
{

namespace
{
constexpr JPH::ObjectLayer L_STATIC = 0, L_MOVING = 1;
const JPH::BroadPhaseLayer BP_STATIC(0), BP_MOVING(1);

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface
{
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override { return l == L_STATIC? BP_STATIC : BP_MOVING; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char * GetBroadPhaseLayerName(JPH::BroadPhaseLayer l) const override { return l == BP_STATIC? "static" : "moving"; }
#endif
};

class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter
{
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override { return a == L_MOVING || b == BP_MOVING; }
};

class ObjectPairs final : public JPH::ObjectLayerPairFilter
{
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { return a == L_MOVING || b == L_MOVING; }
};

// the user data of the bodies: dynamic bodies their id + 1, structures STRUCT + their index, the terrain 0
constexpr JPH::uint64 STRUCT = JPH::uint64(1) << 40;

// the pairs of a moving body and a structure in contact during a sub-step (called from the threads of Jolt)
class Contacts final : public JPH::ContactListener
{
public:
    std::mutex m;
    std::vector<std::pair<int,int>> pairs;    // (body id, structure index)
    void Note(const JPH::Body & a, const JPH::Body & b)
    {
        JPH::uint64 ua = a.GetUserData(), ub = b.GetUserData();
        if(ua >= STRUCT && ub > 0 && ub < STRUCT) std::swap(ua,ub);
        if(!(ua > 0 && ua < STRUCT && ub >= STRUCT)) return;
        std::lock_guard<std::mutex> l(m);
        pairs.push_back({(int)(ua - 1),(int)(ub - STRUCT)});
    }
    void OnContactAdded(const JPH::Body & a, const JPH::Body & b, const JPH::ContactManifold &, JPH::ContactSettings &) override { Note(a,b); }
    void OnContactPersisted(const JPH::Body & a, const JPH::Body & b, const JPH::ContactManifold &, JPH::ContactSettings &) override { Note(a,b); }
};

void JoltOnce()
{
    static std::once_flag once;
    std::call_once(once,[]
    {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}
}

struct Bodies::Impl
{
    BroadPhaseLayers bpl;
    ObjectVsBroadPhase ovb;
    ObjectPairs op;
    std::unique_ptr<JPH::PhysicsSystem> sys;
    std::unique_ptr<JPH::TempAllocatorImpl> temp;
    std::unique_ptr<JPH::JobSystemThreadPool> jobs;
    int nr = 0, nc = 0;
    double dx = 1, dy = 1, zmin = 0;
    std::vector<double> z;
    struct Info
    {
        JPH::BodyID body;
        BodyKind kind;
        double mass, volume, size;       // size: half the height (for the test whether it is in the flow)
        double peak_force = 0;
        bool in_flow = false;
        std::vector<double> path;
    };
    std::map<int,Info> info;
    struct SInfo { std::string name; double peak = 0, impulse = 0; int touching = 0; double volume = 0; };
    std::vector<SInfo> structs;
    Contacts contacts;
    // a static box of a structure
    void StaticBox(double x, double zz, double half_len, double half_wid, double base, double top, double angle_deg, int sidx, double friction)
    {
        JPH::Ref<JPH::Shape> box = new JPH::BoxShape(JPH::Vec3((float)(std::max(0.05,half_wid)),(float)(std::max(0.05,0.5 * (top - base))),(float)(std::max(0.05,half_len))));
        double th = angle_deg * M_PI / 180.0;
        JPH::BodyCreationSettings bs(box,JPH::RVec3((float)(x),(float)(0.5 * (top + base)),(float)(zz)),JPH::Quat::sRotation(JPH::Vec3::sAxisY(),(float)(M_PI - th)),
                                     JPH::EMotionType::Static,L_STATIC);
        bs.mFriction = (float)(friction);
        bs.mUserData = STRUCT + (JPH::uint64)(sidx);
        sys->GetBodyInterface().CreateAndAddBody(bs,JPH::EActivation::DontActivate);
    }
    int next_id = 0;
    double last_record = -1e30;
    std::vector<double> empty;

    double Ground(double x, double zz) const
    {
        double fc = std::clamp(x / dx,0.0,(double)(nc - 1)), fr = std::clamp(zz / dy,0.0,(double)(nr - 1));
        int c0 = std::min((int)(fc),nc - 2 < 0? 0 : nc - 2), r0 = std::min((int)(fr),nr - 2 < 0? 0 : nr - 2);
        int c1 = std::min(c0 + 1,nc - 1), r1 = std::min(r0 + 1,nr - 1);
        double a = fc - c0, b = fr - r0;
        auto Z = [&](int r, int c) { return z[(size_t)(r) * nc + c]; };
        return (1 - a) * (1 - b) * Z(r0,c0) + a * (1 - b) * Z(r0,c1) + (1 - a) * b * Z(r1,c0) + a * b * Z(r1,c1);
    }

    int Add(JPH::Ref<JPH::Shape> shape, BodyKind kind, double x, double zz, double half_height, JPH::Quat rot, double friction, double restitution,
            double mass_override)
    {
        if(!sys) return -1;
        double y = Ground(x,zz) + half_height + 0.05;
        JPH::BodyCreationSettings s(shape,JPH::RVec3((float)(x),(float)(y),(float)(zz)),rot,JPH::EMotionType::Dynamic,L_MOVING);
        s.mUserData = (JPH::uint64)(next_id + 1);
        s.mFriction = (float)(friction);
        s.mRestitution = (float)(restitution);
        s.mLinearDamping = 0.0f;
        s.mAngularDamping = 0.01f;
        if(mass_override > 0.0)
        {
            s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            s.mMassPropertiesOverride.mMass = (float)(mass_override);
        }
        JPH::BodyInterface & bi = sys->GetBodyInterface();
        JPH::BodyID id = bi.CreateAndAddBody(s,JPH::EActivation::Activate);
        if(id.IsInvalid()) return -1;
        Info in;
        in.body = id;
        in.kind = kind;
        in.volume = shape->GetVolume();
        in.size = half_height;
        {
            JPH::BodyLockRead lock(sys->GetBodyLockInterface(),id);
            in.mass = lock.Succeeded()? 1.0 / lock.GetBody().GetMotionProperties()->GetInverseMass() : mass_override;
        }
        int key = next_id++;
        info[key] = in;
        return key;
    }
};

Bodies::Bodies() : m(new Impl()) {}
Bodies::~Bodies() = default;

bool Bodies::Init(int rows, int cols, double dx, double dy, const std::vector<double> & z, const std::vector<double> & buildings, int max_bodies,
                  const std::vector<int> & building_ids)
{
    JoltOnce();
    m->nr = rows; m->nc = cols; m->dx = dx; m->dy = dy; m->z = z;
    if(rows < 2 || cols < 2 || z.size() != (size_t)(rows) * cols) { error = "The terrain of the bodies has no cells"; return false; }
    m->zmin = *std::min_element(z.begin(),z.end());
    // the scratch memory of a step grows with the contacts it may have
    int contacts = std::max(10240,max_bodies / 2);
    m->temp.reset(new JPH::TempAllocatorImpl((JPH::uint)(16 * 1024 * 1024 + (size_t)(contacts) * 1024)));
    int threads = std::max(1,(int)(std::thread::hardware_concurrency()) - 1);
    m->jobs.reset(new JPH::JobSystemThreadPool(JPH::cMaxPhysicsJobs,JPH::cMaxPhysicsBarriers,threads));
    m->sys.reset(new JPH::PhysicsSystem());
    m->sys->Init((JPH::uint)(max_bodies),0,(JPH::uint)(max_bodies),(JPH::uint)(contacts),m->bpl,m->ovb,m->op);
    m->sys->SetContactListener(&m->contacts);
    m->structs.clear();
    JPH::BodyInterface & bi = m->sys->GetBodyInterface();
    //the terrain: a height field of the cells (samples at the centres, padded to a square of an even size)
    int N = std::max(4,std::max(rows,cols));
    if(N % 2) N++;
    std::vector<float> samples((size_t)(N) * N,JPH::HeightFieldShapeConstants::cNoCollisionValue);
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) samples[(size_t)(r) * N + c] = (float)(z[(size_t)(r) * cols + c]);
    JPH::HeightFieldShapeSettings hs(samples.data(),JPH::Vec3(0,0,0),JPH::Vec3((float)(dx),1.0f,(float)(dy)),(JPH::uint32)(N));
    hs.mBitsPerSample = 16;
    JPH::ShapeSettings::ShapeResult res = hs.Create();
    if(res.HasError()) { error = std::string("The terrain of the bodies: ") + res.GetError().c_str(); return false; }
    JPH::BodyCreationSettings ts(res.Get(),JPH::RVec3(0,0,0),JPH::Quat::sIdentity(),JPH::EMotionType::Static,L_STATIC);
    ts.mFriction = (float)(friction_ground);
    bi.CreateAndAddBody(ts,JPH::EActivation::DontActivate);
    //buildings: a static box per run of building cells along a row (of one building), a structure per building
    std::map<int,int> sidx_of;
    bool ids = building_ids.size() == z.size();
    if(buildings.size() == z.size())
    {
        for(int r = 0; r < rows; r++)
        {
            int c = 0;
            while(c < cols)
            {
                if(buildings[(size_t)(r) * cols + c] <= 0.0) { c++; continue; }
                int c0 = c;
                double top = -1e30, base = 1e30;
                int bid = ids? building_ids[(size_t)(r) * cols + c] : -1;
                while(c < cols && buildings[(size_t)(r) * cols + c] > 0.0 && (!ids || building_ids[(size_t)(r) * cols + c] == bid))
                {
                    size_t i = (size_t)(r) * cols + c;
                    top = std::max(top,z[i] + buildings[i]); base = std::min(base,z[i]);
                    c++;
                }
                base -= 1.0;
                double len = (c - c0) * dx;
                int sidx;
                if(ids && bid >= 0 && sidx_of.count(bid)) sidx = sidx_of[bid];
                else
                {
                    sidx = (int)(m->structs.size());
                    m->structs.push_back({"building " + std::to_string(ids && bid >= 0? bid : sidx)});
                    if(ids && bid >= 0) sidx_of[bid] = sidx;
                }
                // a box along the row: its long axis east, 90 degrees from north
                m->StaticBox((c0 - 0.5) * dx + 0.5 * len,r * dy,0.5 * len,0.5 * dy,base,top,90.0,sidx,0.5);
            }
        }
    }
    m->sys->OptimizeBroadPhase();
    return true;
}

int Bodies::AddStructure(const std::string & name, const std::vector<Box> & boxes)
{
    if(!m->sys || boxes.empty()) return -1;
    int sidx = (int)(m->structs.size());
    m->structs.push_back({name});
    for(const Box & b : boxes) m->StaticBox(b.x,b.z,b.half_len,b.half_wid,b.base,b.top,b.angle_deg,sidx,0.5);
    return sidx;
}

std::vector<StructureState> Bodies::Structures() const
{
    std::vector<StructureState> v;
    for(size_t k = 0; k < m->structs.size(); k++)
    {
        const Impl::SInfo & s = m->structs[k];
        StructureState st;
        st.id = (int)(k); st.name = s.name; st.peak_impact = s.peak; st.impulse = s.impulse; st.touching = s.touching; st.touching_volume = s.volume;
        v.push_back(st);
    }
    return v;
}

std::vector<Footprint> Bodies::Footprints() const
{
    std::vector<Footprint> v;
    if(!m->sys) return v;
    const JPH::BodyLockInterface & li = m->sys->GetBodyLockInterface();
    for(auto & kv : m->info)
    {
        JPH::BodyLockRead lock(li,kv.second.body);
        if(!lock.Succeeded()) continue;
        const JPH::Body & b = lock.GetBody();
        JPH::AABox bb = b.GetWorldSpaceBounds();
        Footprint f;
        f.id = kv.first;
        f.x0 = bb.mMin.GetX(); f.x1 = bb.mMax.GetX(); f.z0 = bb.mMin.GetZ(); f.z1 = bb.mMax.GetZ();
        f.bottom = bb.mMin.GetY(); f.top = bb.mMax.GetY();
        f.vx = b.GetLinearVelocity().GetX(); f.vz = b.GetLinearVelocity().GetZ();
        f.in_flow = kv.second.in_flow;
        v.push_back(f);
    }
    return v;
}

void Bodies::AddImpulse(int id, double ix, double iz)
{
    auto it = m->info.find(id);
    if(it == m->info.end() || !m->sys) return;
    m->sys->GetBodyInterface().AddImpulse(it->second.body,JPH::Vec3((float)(ix),0.0f,(float)(iz)));
}

int Bodies::AddBoulder(double x, double z, double diameter, double density)
{
    double r = std::max(0.05,0.5 * diameter);
    JPH::Ref<JPH::SphereShape> s = new JPH::SphereShape((float)(r));
    s->SetDensity((float)(density));
    return m->Add(JPH::Ref<JPH::Shape>(s.GetPtr()),BodyKind::Boulder,x,z,r,JPH::Quat::sIdentity(),friction_ground,0.2,0.0);
}

int Bodies::AddLog(double x, double z, double length, double diameter, double direction_deg, double density)
{
    double r = std::max(0.02,0.5 * diameter);
    double half = std::max(0.01,0.5 * length - r);
    JPH::Ref<JPH::CapsuleShape> s = new JPH::CapsuleShape((float)(half),(float)(r));
    s->SetDensity((float)(density));
    // the capsule lies along y: turned to lie along z, then to its direction
    double th = direction_deg * M_PI / 180.0;
    JPH::Quat q = JPH::Quat::sRotation(JPH::Vec3::sAxisY(),(float)(M_PI - th)) * JPH::Quat::sRotation(JPH::Vec3::sAxisX(),(float)(0.5 * M_PI));
    return m->Add(JPH::Ref<JPH::Shape>(s.GetPtr()),BodyKind::Log,x,z,r,q,friction_ground,0.1,0.0);
}

int Bodies::AddCar(double x, double z, double direction_deg, double mass, double length, double width, double height)
{
    JPH::Ref<JPH::BoxShape> s = new JPH::BoxShape(JPH::Vec3((float)(0.5 * width),(float)(0.5 * height),(float)(0.5 * length)),0.05f);
    double th = direction_deg * M_PI / 180.0;
    JPH::Quat q = JPH::Quat::sRotation(JPH::Vec3::sAxisY(),(float)(M_PI - th));
    return m->Add(JPH::Ref<JPH::Shape>(s.GetPtr()),BodyKind::Car,x,z,0.5 * height,q,friction_car,0.05,mass);
}

bool Bodies::Remove(int id)
{
    auto it = m->info.find(id);
    if(it == m->info.end() || !m->sys) return false;
    JPH::BodyInterface & bi = m->sys->GetBodyInterface();
    bi.RemoveBody(it->second.body);
    bi.DestroyBody(it->second.body);
    m->info.erase(it);
    return true;
}

void Bodies::Step(double dt, const FluidView * f, std::vector<double> * dmx, std::vector<double> * dmz, double max_sub)
{
    if(!m->sys || dt <= 0.0) return;
    JPH::BodyInterface & bi = m->sys->GetBodyInterface();
    int n = std::max(1,(int)(std::ceil(dt / std::max(1e-4,max_sub) - 1e-9)));
    double h = dt / n;
    const JPH::Vec3 gravity = m->sys->GetGravity();
    std::vector<int> lost;
    for(int s = 0; s < n; s++)
    {
        std::vector<std::pair<int,JPH::Vec3>> v_before;
        v_before.reserve(m->info.size());
        for(auto & kv : m->info)
        {
            Impl::Info & in = kv.second;
            JPH::RVec3 p = bi.GetCenterOfMassPosition(in.body);
            in.in_flow = false;
            if(f != nullptr && f->h != nullptr)
            {
                int c = (int)(std::lround(p.GetX() / f->dx)), r = (int)(std::lround(p.GetZ() / f->dy));
                if(r >= 0 && c >= 0 && r < f->nr && c < f->nc)
                {
                    size_t i = (size_t)(r) * f->nc + c;
                    double d = f->h[i];
                    double surface = f->z[i] + d;
                    if(d > f->min_depth && p.GetY() - in.size < surface)
                    {
                        double u = f->hu[i] / d, v = f->hv[i] / d;
                        double a = f->hs? std::clamp(f->hs[i] / d,0.0,1.0) : 0.0;
                        double rho = f->rho_f + a * (f->rho_s - f->rho_f);
                        double share = in.kind == BodyKind::Car? car_float_share : 1.0;
                        double cd = in.kind == BodyKind::Boulder? drag_boulder : in.kind == BodyKind::Log? drag_log : drag_car;
                        // a sleeping body the flow reaches wakes up
                        bi.ActivateBody(in.body);
                        JPH::BodyLockWrite lock(m->sys->GetBodyLockInterface(),in.body);
                        if(lock.Succeeded())
                        {
                            JPH::Body & b = lock.GetBody();
                            float vt = 0.0f, vs = 0.0f;
                            JPH::Vec3 cob;
                            b.GetSubmergedVolume(JPH::RVec3(p.GetX(),(float)(surface),p.GetZ()),JPH::Vec3::sAxisY(),vt,vs,cob);
                            if(vs > 0.0f && vt > 0.0f)
                            {
                                in.in_flow = true;
                                double frac = std::clamp((double)(vs) / vt,0.0,1.0);
                                //buoyancy at the centre of the submerged volume (Jolt's exact volume of the shape below the surface)
                                JPH::Vec3 up = -gravity * (float)(rho * vs * share * h);
                                b.AddImpulse(up,b.GetCenterOfMassPosition() + cob);
                                //drag of the flow relative to the body: 1/2 rho Cd A |w| w, A the area of its bounds across w times the
                                //submerged share; at most what brings the body to the speed of the flow in this step
                                // also up and down: the water damps the heave of a floating body
                                JPH::Vec3 wrel = JPH::Vec3((float)(u),0.0f,(float)(v)) - b.GetLinearVelocity();
                                float wl = wrel.Length();
                                if(wl > 1e-6f)
                                {
                                    JPH::Vec3 size = b.GetShape()->GetLocalBounds().GetSize();
                                    JPH::Vec3 lw = b.GetRotation().InverseRotate(wrel / wl);
                                    double area = lw.Abs().Dot(JPH::Vec3(size.GetY() * size.GetZ(),size.GetZ() * size.GetX(),size.GetX() * size.GetY())) * frac;
                                    double imp = 0.5 * rho * cd * area * wl * wl * h;
                                    imp = std::min(imp,in.mass * wl);
                                    JPH::Vec3 di = wrel / wl * (float)(imp);
                                    b.AddImpulse(di,b.GetCenterOfMassPosition() + cob);
                                    if(dmx && dmx->size() == (size_t)(f->nr) * f->nc) (*dmx)[i] += di.GetX();
                                    if(dmz && dmz->size() == (size_t)(f->nr) * f->nc) (*dmz)[i] += di.GetZ();
                                }
                                // rotation slowed in the fluid
                                b.SetAngularVelocityClamped(b.GetAngularVelocity() * (float)(std::max(0.0,1.0 - 0.5 * frac * h)));
                            }
                        }
                    }
                }
            }
            v_before.push_back({kv.first,bi.GetLinearVelocity(in.body)});
        }
        m->contacts.pairs.clear();
        m->sys->Update((float)(h),1,m->temp.get(),m->jobs.get());
        time += h;
        // the force of the bodies on the structures they touch: their change of momentum in the step, without gravity
        // and the fluid (given before the step), shared by the structures they touch
        std::map<int,std::vector<int>> touch;
        for(auto & pr : m->contacts.pairs)
        {
            std::vector<int> & v = touch[pr.first];
            if(std::find(v.begin(),v.end(),pr.second) == v.end()) v.push_back(pr.second);
        }
        bool last = s + 1 == n;
        if(last) for(Impl::SInfo & st : m->structs) { st.touching = 0; st.volume = 0; }
        for(auto & q : v_before)
        {
            Impl::Info & in = m->info[q.first];
            JPH::Vec3 v1 = bi.GetLinearVelocity(in.body);
            // the force of everything but gravity on it: the change of momentum over the step, gravity taken out
            JPH::Vec3 dv = v1 - q.second - gravity * (float)(h);
            if(bi.IsActive(in.body)) in.peak_force = std::max(in.peak_force,in.mass * (double)(dv.Length()) / h);
            auto t = touch.find(q.first);
            if(t != touch.end() && !t->second.empty())
            {
                double F = in.mass * (double)(dv.Length()) / h / (double)(t->second.size());
                for(int sidx : t->second)
                {
                    if(sidx < 0 || sidx >= (int)(m->structs.size())) continue;
                    Impl::SInfo & st = m->structs[(size_t)(sidx)];
                    st.peak = std::max(st.peak,F);
                    st.impulse += F * h;
                    if(last) { st.touching++; st.volume += in.volume; }
                }
            }
            if(bi.GetCenterOfMassPosition(in.body).GetY() < m->zmin - 200.0) lost.push_back(q.first);
        }
        for(int id : lost) Remove(id);
        lost.clear();
    }
    if(time - m->last_record >= record_every - 1e-9)
    {
        m->last_record = time;
        for(auto & kv : m->info)
        {
            JPH::RVec3 p = bi.GetCenterOfMassPosition(kv.second.body);
            kv.second.path.insert(kv.second.path.end(),{(double)(p.GetX()),(double)(p.GetY()),(double)(p.GetZ())});
        }
    }
}

int Bodies::Count() const { return (int)(m->info.size()); }

int Bodies::Awake() const
{
    if(!m->sys) return 0;
    int a = 0;
    for(auto & kv : m->info) if(m->sys->GetBodyInterface().IsActive(kv.second.body)) a++;
    return a;
}

BodyState Bodies::State(int id) const
{
    BodyState s;
    auto it = m->info.find(id);
    if(it == m->info.end() || !m->sys) return s;
    const JPH::BodyInterface & bi = m->sys->GetBodyInterface();
    JPH::RVec3 p = bi.GetCenterOfMassPosition(it->second.body);
    JPH::Vec3 v = bi.GetLinearVelocity(it->second.body);
    s.id = id; s.kind = it->second.kind;
    s.x = p.GetX(); s.y = p.GetY(); s.z = p.GetZ();
    s.vx = v.GetX(); s.vy = v.GetY(); s.vz = v.GetZ();
    s.mass = it->second.mass;
    s.peak_force = it->second.peak_force;
    s.awake = bi.IsActive(it->second.body);
    s.in_flow = it->second.in_flow;
    return s;
}

std::vector<BodyState> Bodies::States() const
{
    std::vector<BodyState> v;
    for(auto & kv : m->info) v.push_back(State(kv.first));
    return v;
}

const std::vector<double> & Bodies::Path(int id) const
{
    auto it = m->info.find(id);
    return it == m->info.end()? m->empty : it->second.path;
}

}
}
