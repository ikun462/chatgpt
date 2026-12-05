#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace solar {
// Effective material properties for the reduced, condensed-phase model (SI).
enum class Layer { Crust, Mantle, OuterCore, InnerCore };
struct Substance { double rho, cp, melt, fusion, boil, evaporation, conductivity, modulus, strength; };
inline Substance substance(Layer k) {
    switch(k){
    case Layer::Mantle:return {3600,1100,1750,450000,3600,1.0e7,4,1.3e11,1.5e8};
    case Layer::OuterCore:return {9900,800,1810,250000,3150,6.1e6,40,1.7e11,2e8};
    case Layer::InnerCore:return {12500,780,1900,270000,3300,6.2e6,55,2.0e11,3e8};
    default:return {2800,950,1450,400000,3300,9e6,2,7e10,8e7};
    }
}
struct Phase { double temperature, liquid, vapor; };
inline Phase phase(Layer layer,double h,double pressure=0) {
    auto s=substance(layer);
    double tm=s.melt+std::min(4000.,pressure*1.5e-8);
    double tb=std::max(tm+500.,s.boil);
    double m=h-s.cp*tm,v=h-s.cp*tb-s.fusion;
    if(m<0)return {h/s.cp,0,0};
    if(m<s.fusion)return {tm,m/s.fusion,0};
    if(v<0)return {(h-s.fusion)/s.cp,1,0};
    if(v<s.evaporation)return {tb,1-v/s.evaporation,v/s.evaporation};
    return {(h-s.fusion-s.evaporation)/s.cp,0,1};
}
// Two finite thermal reservoirs per constituent. Skin mass travels with the parcel.
struct Parcel {
    uint64_t source;
    Layer layer;
    double mass, skin_mass, interior_h, skin_h, pressure;
    double emitted=0;
    double heat()const{return (mass-skin_mass)*interior_h+skin_mass*skin_h;}
};
// Backward Euler solution of the monotone surface enthalpy equation.
// Conduction uses a bounded exchange to avoid crossing thermal equilibrium.
inline double cool(Parcel& p,double area,double dt,double depth,double sky=1,double env=3){
    auto s=substance(p.layer);
    double core_mass=p.mass-p.skin_mass;
    auto core=phase(p.layer,p.interior_h,p.pressure);
    auto skin=phase(p.layer,p.skin_h);
    double flux=s.conductivity*area/std::max(depth,0.001)*(core.temperature-skin.temperature)*dt;
    double limit=s.cp*(core.temperature-skin.temperature)*p.skin_mass*(core_mass/p.mass);
    flux=std::copysign(std::min(std::abs(flux),std::abs(limit)),flux);
    p.interior_h-=flux/core_mass;
    double h=p.skin_h+flux/p.skin_mass;
    double coeff=0.88*5.670374419e-8*area*sky*dt/p.skin_mass;
    double env4=std::pow(env,4), lo=std::min(h,s.cp*env),hi=std::max(h,s.cp*env);
    for(int i=0;i<48;++i){
        double mid=(lo+hi)*0.5,T=phase(p.layer,mid).temperature;
        if(mid+coeff*(T*T*T*T-env4)>h)hi=mid;else lo=mid;
    }
    p.skin_h=(lo+hi)*0.5;
    double emitted=(h-p.skin_h)*p.skin_mass;
    p.emitted+=emitted;return emitted;
}
}
