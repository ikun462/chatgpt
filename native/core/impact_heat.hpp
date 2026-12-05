#pragma once
#include "physics.hpp"
namespace solar {
// Peel constituents from the outside inward. Carry both accumulated enthalpies.
inline std::vector<Parcel> excavate(std::vector<Parcel>& layers,double requested){
    std::vector<Parcel> cut;
    for(auto& p:layers){
        if(requested<=0)break;
        double m=std::min(p.mass,requested);
        if(m<=0)continue;
        auto q=p;q.mass=m;q.skin_mass=m*(p.skin_mass/p.mass);q.emitted=p.emitted*(m/p.mass);p.emitted-=q.emitted;cut.push_back(q);
        p.skin_mass-=q.skin_mass;p.mass-=m;requested-=m;
    }
    layers.erase(std::remove_if(layers.begin(),layers.end(),[](auto& p){return p.mass<=0;}),layers.end());
    return cut;
}
inline void deposit_heat(std::vector<Body>& products,const Body& target,const Body& shot,
                         double dissipated,double normal_speed,bool rebound){
    if(target.contents.empty()||shot.contents.empty())return;
    auto target_layers=target.contents;
    auto stream=shot.contents;
    double exported=0;
    for(auto& b:products)if(b.id!=target.id)exported+=b.mass;
    if(!rebound){
        auto excavated=excavate(target_layers,std::max(0.,exported-shot.mass));
        if(products.size()>2 && products[1].radius<0.1 && !excavated.empty()){
            auto mantle=std::find_if(excavated.begin(),excavated.end(),[](const Parcel& p){return p.layer==Layer::Mantle;});
            if(mantle!=excavated.end()){
                double m=products[1].mass+products[2].mass;
                auto sample=*mantle;sample.mass=m;sample.skin_mass=m*mantle->skin_mass/mantle->mass;
                sample.emitted=mantle->emitted*(m/mantle->mass);mantle->emitted-=sample.emitted;
                mantle->mass-=m;mantle->skin_mass-=sample.skin_mass;stream.insert(stream.begin(),sample);
            }
        }
        stream.insert(stream.end(),excavated.begin(),excavated.end());
        for(auto& b:products){
            if(b.id==target.id)b.contents=target_layers;
            else b.contents=excavate(stream,b.mass);
        }
        if(products.size()==1)products.front().contents.insert(products.front().contents.end(),stream.begin(),stream.end());
    }
    // Heat only a fraction of the dissipated work. Remaining work is unresolved
    // compaction/fracture. Acoustic impedance weights heating of exposed material.
    const double coupled=dissipated*0.15;
    double weights=0;
    auto weight=[&](const Body& b,const Parcel& p){
        auto s=substance(p.layer);
        double pressure=normal_speed*std::sqrt(s.modulus*s.rho);
        double participating=b.fragment?1.0:std::min(1.0,shot.mass/b.mass);
        if(b.id==target.id && p.layer!=Layer::Crust)participating*=0.015;
        double distance=(b.position-(target.position+(shot.position-target.position)*
            (target.radius/(shot.position-target.position).norm()))).norm();
        double exposure=1/(1+std::pow(distance/std::max(shot.radius,1.),2));
        return p.mass*participating*(0.03+exposure)*std::max(0.001,pressure/(pressure+s.strength));
    };
    for(auto& b:products)for(auto& p:b.contents)weights+=weight(b,p);
    if(weights<=0)return;
    for(auto& b:products){
        b.exposed=true;
        for(auto& p:b.contents){
            double heat=coupled*(weight(b,p)/weights);
            double initial=p.heat()/p.mass;
            // Optically exposed thermal skin of 2 cm, interior retains bulk heat.
            p.skin_mass=p.mass*std::clamp(0.06/b.radius,1e-12,0.25);
            if(b.fragment)p.pressure=0;
            double surface_share=p.skin_mass/p.mass;
            if(!b.fragment && p.layer==Layer::Crust)
                surface_share=std::min(0.02,2.8e6*p.skin_mass/std::max(heat,1.0));
            p.interior_h=initial+heat*(1-surface_share)/(p.mass-p.skin_mass);
            p.skin_h=initial+heat*surface_share/p.skin_mass;
        }
    }
}
}
