#include "physics.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace solar;
using Bodies=std::vector<Body>;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Ledger {
    long double m=0,k=0,spin=0,u=0;
    Vec3 p,L;
    explicit Ledger(const Bodies& v){
        for(size_t i=0;i<v.size();++i){
            const auto& b=v[i];
            m+=b.mass;p+=b.velocity*b.mass;L+=b.position.cross(b.velocity*b.mass)+b.spin_angular_momentum;
            k+=0.5L*b.mass*b.velocity.dot(b.velocity);
            spin+=b.spin_angular_momentum.dot(b.spin_angular_momentum)/(0.8L*b.mass*b.radius*b.radius);
            u+=b.binding_correction-0.6L*G*b.mass*b.mass/b.radius;
            for(size_t j=0;j<i;++j){
                double r=(v[j].position-b.position).norm();
                require(r>=(v[j].radius+b.radius)*(1-1e-10),"overlap");
                u-=(long double)G*b.mass*v[j].mass/r;
            }
        }
    }
};
void trace(std::ostream& f,const char* name,int step,double time,const Bodies& v){
    Ledger state(v);
    for(const auto& b:v)f<<name<<','<<step<<','<<time<<','<<b.id<<','<<b.mass<<','<<b.radius
        <<','<<b.position.x<<','<<b.position.y<<','<<b.position.z<<','<<b.velocity.x<<','<<b.velocity.y<<','<<b.velocity.z<<','<<state.m<<','<<state.p.x<<','<<state.p.y<<','<<state.p.z<<','<<state.k<<','<<state.spin<<','<<state.u<<'\n';
}
void run(const char* name,int scene,double offset,double ratio,std::ofstream& f){
    System s;s.reset_collision_demo(scene,scene==5?15000:8000);s.set_fragment_count(500);
    if(offset>=0){
        auto pair=s.bodies();pair[1].position.y=offset;pair[1].mass*=ratio;s.set_bodies(pair);
    }
    Bodies prev;double time=0,max_extent=0,max_step=0,max_outside=0;
    s.contact_observer=[&](const CollisionEvent& e,const Bodies& in,const Bodies& out){
        Ledger a(in),b(out);
        double pscale=in[1].mass*e.relative_speed,lscale=pscale*(in[0].radius+in[1].radius);
        auto loss=(a.k-b.k)+(a.spin-b.spin)+(a.u-b.u);
        // Relative impact-scale tolerance includes subtraction of planetary self binding.
        double tol=2e-8*e.impact_energy;
        require(std::abs(b.m/a.m-1)<1e-12,"mass");
        require((b.p-a.p).norm()<1e-10*pscale,"momentum");
        require((b.L-a.L).norm()<1e-10*lscale,"angular momentum");
        require(loss>=-tol && e.dissipated>=-tol && std::abs(loss-e.dissipated)<tol,"mechanical feasibility");
        if(scene==5 && offset<=300000 && ratio==1)require(e.fragments==500,"expected disruption");
        if(scene==6)require(e.fragments==500,"expected partial disruption");
        for(auto& q:out)if(q.fragment){
            double outside=std::min((q.position-in[0].position).norm()-in[0].radius,
                                    (q.position-in[1].position).norm()-in[1].radius);
            max_outside=std::max(max_outside,outside);
            if(scene==5 && ratio==1)require(outside<0.3*in[0].radius,"outside parent volume");
            double dist=(q.position-e.contact).norm();max_extent=std::max(max_extent,dist);
            require(dist<(scene==6?4*in[1].radius:2*(in[0].radius+in[1].radius)),"nonlocal birth");
            if(scene==6)require((q.position-in[0].position).dot(e.normal)>0,"far-side birth");
        }
        if(f.is_open())trace(f,name,0,e.time,out);
        std::cout<<name<<" t="<<e.time<<" outcome="<<e.outcome<<" n="<<e.fragments<<" Eimpact="<<e.impact_energy
            <<" K="<<a.k<<"->"<<b.k<<" spin="<<a.spin<<"->"<<b.spin<<" U="<<a.u<<"->"<<b.u
            <<" dissipated="<<e.dissipated<<" rel_mass="<<double(b.m/a.m-1)<<" rel_P="<<(b.p-a.p).norm()/pscale
            <<" rel_L="<<(b.L-a.L).norm()/lscale<<" birth_max_km="<<max_extent/1000<<" outside_parents_km="<<max_outside/1000<<" dU_J="<<b.u-a.u<<"\n";
        prev=out;time=e.time;
    };
    for(int i=0;i<10000&&prev.empty();++i)s.step(0.1);
    require(!prev.empty(),"missing contact");
    for(int step=1;step<=11;++step){
        double dt=s.time()-time;
        for(size_t i=0;i<prev.size();++i){
            const auto& b=prev[i];const auto& q=s.bodies().at(i);
            require(q.id==b.id,"unexpected secondary collision");
            Vec3 acceleration;
            for(auto& other:prev)if(other.id!=b.id){
                auto r=other.position-b.position;acceleration+=r*(G*other.mass/std::pow(r.norm(),3));
            }
            auto motion=q.position-b.position;
            require((motion-b.velocity*dt-acceleration*(0.5*dt*dt)).norm()<1e-5,"Verlet continuity");
            if(step==1)max_step=std::max(max_step,motion.norm());
        }
        if(f.is_open())trace(f,name,step,s.time(),s.bodies());
        time=s.time();prev=s.bodies();
        if(step<11)s.step(0.1);
    }
    std::cout<<name<<" first_remainder_max_m="<<max_step<<"\n";
}
int main(int argc,char** argv){try{
    std::ofstream f;if(argc>1){f.open(argv[1]);require(f.good(),"CSV open");f<<std::setprecision(17)<<"case,step,t_s,id,kg,r_m,x_m,y_m,z_m,vx_m_s,vy_m_s,vz_m_s,total_kg,Px,Py,Pz,K_J,spin_J,U_J\n";}
    for(auto scene:{4,5,6})run(scene==4?"A":scene==5?"B":"C",scene,-1,1,f);
    run("55.8x",5,300000,1,f);run("grazing",5,398000,1,f);run("unequal",5,200000,0.25,f);
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
