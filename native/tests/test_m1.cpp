#include "physics.hpp"
#include <iostream>
#include <stdexcept>
using namespace solar;
void require(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){try{
for(int scene:{4,5,6}) {
 System s;s.reset_collision_demo(scene,scene==5?15000:8000);s.set_fragment_count(500);
 auto d=s.diagnostics();double mass=0;for(auto& b:s.bodies())mass+=b.mass;
 for(int i=0;i<4000&&s.events().empty();++i)s.step(0.1);
 require(!s.events().empty(),"no collision");auto e=s.events()[0];
 double after=0;for(auto& b:s.bodies())after+=b.mass;
 require(std::abs(after/mass-1)<1e-12,"mass");
 require((s.diagnostics().momentum-d.momentum).norm()<mass*15000*1e-9,"momentum");
 require((s.diagnostics().angular_momentum-d.angular_momentum).norm()<mass*15000*1e7*1e-9,"angular");
 double residual=(e.kinetic_before-e.kinetic_after)+(e.rotation_before-e.rotation_after)+(e.potential_before-e.potential_after)-e.unresolved_internal;
 require(std::abs(residual)<std::max(e.impact_energy,1.0)*1e-10,"ledger");
 require(e.normal.finite()&&std::abs(e.normal.norm()-1)<1e-10,"normal");
 if(scene!=5)require(e.survivor!=0&&e.crater_depth>0,"surviving damaged target");
 if(scene==6)require(e.impact_parameter>0.1,"oblique angle");
 if(scene==5)require(e.fragments==500,"500 independent massive fragments");
 for(int i=0;i<10;++i)require(s.step(0.1),"continued evolution");
 std::cout<<"scene="<<scene<<" b="<<e.impact_parameter<<" crater_m="<<e.crater_radius<<" ejecta="<<e.fragments<<" signed_unresolved_J="<<e.unresolved_internal<<"\n";
}
System invalid;invalid.reset_earth_moon();auto bodies=invalid.bodies();bodies[0].strength=-1;
bool rejected=false;try{invalid.set_bodies(bodies);}catch(...){rejected=true;}require(rejected,"invalid strength");
std::cout<<"M1_CORE_PASSED\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
