#include "physics.hpp"
namespace solar {
namespace {
struct FluidCell { double stress=0, available=0, blocked=0; };
// Reduced free-surface Lagrangian release model. Each compressive pair impulse
// acts along the centre line. Pay its exact kinetic work from sensible enthalpy.
FluidCell state(const Body& b){
    FluidCell f;
    if(!b.fragment||!b.exposed)return f;
    for(auto& p:b.contents){
        auto s=substance(p.layer);auto phase_state=phase(p.layer,p.interior_h);
        double hot=std::max(0.,p.interior_h-s.cp*s.melt)*(p.mass-p.skin_mass);
        f.available+=hot;
        f.stress+=hot*(phase_state.liquid+phase_state.vapor);
    }
    f.stress*=0.08*b.density()/b.mass;
    return f;
}
void consume(Body& b,double work,double budget){
    if(work<=0||budget<=0)return;
    for(auto& p:b.contents){
        auto s=substance(p.layer);
        p.interior_h-=std::max(0.,p.interior_h-s.cp*s.melt)*(work/budget);
    }
}
}
void System::cool_surfaces(double dt){
    if(dt<=0)return;
    bool exposed=false;for(auto& b:bodies_)exposed|=b.exposed;
    if(!exposed)return;
    std::vector<FluidCell> cells;cells.reserve(bodies_.size());
    for(auto& b:bodies_)cells.push_back(state(b));
    for(size_t i=0;i<bodies_.size();++i)for(size_t j=0;j<i;++j){
        auto& a=bodies_[i];auto& b=bodies_[j];
        auto r=b.position-a.position;double d=r.norm(),h=1.55*(a.radius+b.radius);
        if(d>=h||d<=0)continue;
        auto& u=cells[i];auto& v=cells[j];
        u.blocked+=0.25*std::pow(b.radius/d,2);v.blocked+=0.25*std::pow(a.radius/d,2);
        if(!a.fragment||!b.fragment||u.stress+v.stress<=0)continue;
        Vec3 n=r/d;double speed=(b.velocity-a.velocity).dot(n);
        if(speed<0)continue; // approaching solid contacts use the swept solver
        double area=PI*std::pow(std::min(a.radius,b.radius),2);
        double reduced=(a.mass/(a.mass+b.mass))*b.mass;
        double budget=u.available+v.available;
        double impulse=dt*area*0.5*(u.stress+v.stress)*std::pow(1-d/h,2);
        if(budget<=0)continue;
        impulse=std::min(impulse,2*budget/(speed+std::sqrt(speed*speed+2*budget/reduced)));
        // Pressure release cannot outrun the local acoustic rarefaction.
        // This also prevents a coarse hot packet accelerating a tiny droplet
        // by its entire thermal budget during one large orbital timestep.
        double acoustic=std::sqrt(u.stress/a.density()+v.stress/b.density());
        impulse=std::min(impulse,reduced*std::max(0.0,2*acoustic-speed));
        double work=impulse*(speed+0.5*impulse/reduced);
        consume(a,work*u.available/budget,u.available);consume(b,work*v.available/budget,v.available);
        a.velocity-=n*(impulse/a.mass);b.velocity+=n*(impulse/b.mass);
        auto ua=state(a),vb=state(b);ua.blocked=u.blocked;vb.blocked=v.blocked;u=ua;v=vb;
    }
    for(size_t i=0;i<bodies_.size();++i){
        auto& b=bodies_[i];if(!b.exposed)continue;
        double area=4*PI*b.radius*b.radius;
        double exposed_mass=b.mass;
        Layer surface_layer=b.contents.empty()?Layer::Crust:b.contents.front().layer;
        if(!b.fragment){
            exposed_mass=0;
            for(const auto& p:b.contents)if(p.layer==surface_layer)exposed_mass+=p.mass;
        }
        for(auto& p:b.contents){
            if(!b.fragment && p.layer!=surface_layer)continue;
            double surface=area*(p.mass/exposed_mass);
            double depth=p.skin_mass/(surface*b.density());
            radiation_+=cool(p,surface,dt,depth,std::exp(-cells[i].blocked));
        }
    }
}
}
