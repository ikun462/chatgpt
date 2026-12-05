#include "physics.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <map>
using namespace solar;
void check(bool test,const char* message){if(!test)throw std::runtime_error(message);}
using Inventory=std::map<std::pair<uint64_t,int>,long double>;
Inventory inventory(const System& s){
    Inventory result;
    for(auto& b:s.bodies()){long double m=0;for(auto& p:b.contents){result[{p.source,int(p.layer)}]+=p.mass;m+=p.mass;}
        check(std::abs(m/b.mass-1)<1e-10,"body material mass");
    }return result;
}
long double heat(const std::vector<Body>& bodies){long double e=0;for(auto& b:bodies)for(auto& p:b.contents)e+=p.heat();return e;}
long double mechanical(const std::vector<Body>& bodies){
    long double e=0;
    for(size_t i=0;i<bodies.size();++i){
        const auto& b=bodies[i];
        e+=0.5L*b.mass*b.velocity.dot(b.velocity)+b.spin_angular_momentum.dot(b.spin_angular_momentum)/(2.L*b.inertia_factor*b.mass*b.radius*b.radius);
        e+=b.binding_correction-0.6L*G*b.mass*b.mass/b.radius;
        for(size_t j=0;j<i;++j)e-=(long double)G*b.mass*bodies[j].mass/(b.position-bodies[j].position).norm();
    }
    return e;
}
void exercise(int scene,int count,double speed){
    System s;s.reset_collision_demo(scene,speed);s.set_fragment_count(count);
    auto init=inventory(s);auto diag=s.diagnostics();long double initial_heat=heat(s.bodies());
    double mass=0;for(auto& b:s.bodies())mass+=b.mass;
    long double at_contact=0;
    s.contact_observer=[&](const CollisionEvent&,const std::vector<Body>& pre,const std::vector<Body>&){at_contact=mechanical(pre)+heat(pre);};
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<20000&&s.events().empty();++i)s.step(0.1);
    check(!s.events().empty(),"contact");
    auto event=s.events().front();
    for(int i=0;i<10;++i)s.step(0.1);
    double closure=(mechanical(s.bodies())+heat(s.bodies())+s.radiated()+0.85*event.dissipated-at_contact)/event.impact_energy;
    check(std::abs(closure)<1e-5,"mechanical + thermal + radiation + fracture");
    auto result=inventory(s);long double error=0;
    for(auto entry:init)error=std::max(error,std::abs(result[entry.first]-entry.second)/entry.second);
    check(error<1e-10,"layer/source balance");
    double eject=0,melt=0,mantle=0,remnant=0,spread=0;
    uint64_t tracer=0;
    for(const auto& b:s.bodies()){
        if(!b.fragment){remnant+=b.mass;continue;}
        eject+=b.mass;spread+=b.mass*(b.position-event.contact).norm();
        for(auto& p:b.contents){
            auto st=phase(p.layer,p.interior_h,p.pressure);melt+=p.mass*st.liquid;
            if(p.layer==Layer::Mantle&&p.source==1){mantle+=p.mass;if(b.radius<0.1)tracer=b.id;}
        }
    }
    auto final=s.diagnostics();
    double dp=(final.momentum-diag.momentum).norm()/(mass*speed);
    double dl=(final.angular_momentum-diag.angular_momentum).norm()/(mass*speed*1e7);
    check(dp<1e-9&&dl<1e-9,"P/L");
    std::cout<<"scene="<<scene<<" n="<<count<<" t="<<event.time<<" remnant="<<remnant<<" eject="<<eject<<" melt_kg="<<melt<<" target_mantle="<<mantle<<" mean_distance="<<spread/std::max(1.,eject)<<" energy_rel="<<closure<<" source_rel="<<error<<" P_rel="<<dp<<" L_rel="<<dl<<" thermal_gain="<<heat(s.bodies())-initial_heat<<" dissipated="<<event.dissipated<<" radiation="<<s.radiated()<<" wall_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<"\n";
    if(scene==7){check(mantle>0&&melt>0&&tracer,"mantle melt");}
    if(scene==8){
        check(tracer,"tracer");
        bool frozen=false;
        for(int t=0;t<=1800;++t){
            if(t%100==0)for(auto& b:s.bodies())if(b.id==tracer)
                for(auto& p:b.contents)if(p.layer==Layer::Mantle){
                    frozen |= phase(p.layer,p.interior_h).liquid==0 && phase(p.layer,p.interior_h).temperature<1750;
                    std::cout<<"trace id="<<b.id<<" t="<<s.time()<<" r="<<b.position.norm()<<" v="<<b.velocity.norm()<<" skin_K="<<phase(p.layer,p.skin_h).temperature<<" surface_liquid="<<phase(p.layer,p.skin_h).liquid<<" interior_K="<<phase(p.layer,p.interior_h).temperature<<" tracer_radiated_J="<<p.emitted<<" radiated_system_J="<<s.radiated()<<"\n";
            }
            if(t<1800)s.step(1);
        }
        check(frozen,"tracked droplet solidification");
    }
}
void contact_regressions(){
    System s;s.enable_collisions(true);
    s.set_bodies({{1,"A",1e20,2e5,1,{-200100,0,0},{15,-60,0},true,{0,0,1e27}},
                  {2,"B",1e20,2e5,1,{200100,0,0},{-15,60,0},true,{0,0,1e27}}});
    for(int i=0;i<120000;++i)s.step(0.1);
    check(s.bodies().size()==1 && s.events().size()<40,"bound contacts settle");
    std::cout<<"bound_events="<<s.events().size()<<" last="<<s.events().back().outcome<<" end_s="<<s.time()<<"\n";
    s.set_bodies({{1,"a",1000,1,1,{-1.1,0,0},{1,0,0}},{2,"b",1000,1,1,{1.1,0,0},{-1,0,0}},
                  {3,"third",1,0.3,1,{0,1.35,0},{0,1,0}}});
    double minimum=1e99;
    s.contact_observer=[&](auto&,auto&,const std::vector<Body>& out){
        for(size_t i=0;i<out.size();++i)for(size_t j=0;j<i;++j)
            minimum=std::min(minimum,(out[i].position-out[j].position).norm()-out[i].radius-out[j].radius);
    };
    for(int i=0;i<20;++i)s.step(0.1);
    check(!s.events().empty() && minimum>=-1e-9,"third-body overlap");
    std::cout<<"third_min_gap_m="<<minimum<<"\n";
}
void cooling_study(){
    auto cooled=[](double radius,double dt){
        double m=4*PI/3*std::pow(radius,3)*3600,area=4*PI*radius*radius;
        Parcel p{1,Layer::Mantle,m,0.1*m,2.9e6,2.9e6,0};
        for(int i=0;i<int(200/dt);++i)cool(p,area,dt,radius/30);
        return p.heat()/p.mass;
    };
    double coarse=cooled(0.02,1),mid=cooled(0.02,0.5),fine=cooled(0.02,0.25);
    check(std::abs(mid-fine)<std::abs(coarse-mid) && fine<cooled(0.2,0.25),"size and timestep convergence");
    std::cout<<"cooling_J_per_kg dt_1="<<coarse<<" dt_half="<<mid<<" dt_quarter="<<fine<<" radius_10x="<<cooled(0.2,0.25)<<"\n";
}
int main(){try{
    contact_regressions();cooling_study();
    auto s=substance(Layer::Mantle);
    check(std::abs(phase(Layer::Mantle,s.cp*s.melt+s.fusion*0.5).liquid-0.5)<1e-12,"latent plateau");
    Parcel p{3,Layer::Mantle,1,0.2,3e6,3e6,0};
    double t=phase(p.layer,p.skin_h).temperature,h=p.heat();
    double expected=.88*5.670374419e-8*.01*(std::pow(t,4)-81)*1e-4;
    double rad=cool(p,.01,1e-4,.02);
    check(std::abs(rad/expected-1)<1e-4&&std::abs(h-p.heat()-rad)<1e-8,"radiation vs independent flux");
    for(int scene:{4,5,6,7,8,9})exercise(scene,100,scene==5?15000:scene==7||scene==8?15000:scene==9?6:8000);
    for(int n:{500,1000})exercise(7,n,15000);
    System quiet;quiet.set_bodies({{1,"rock",5.97e24,6371000,86400,{},{}}});
    auto initial=heat(quiet.bodies());for(int i=0;i<500;++i)quiet.step(10);
    check(quiet.bodies()[0].position.norm()==0&&heat(quiet.bodies())==initial,"isolated equilibrium");
    std::cout<<"FINAL_MATERIAL_TESTS_PASSED\n";
}catch(std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
