#include "impact_products.hpp"
#include <algorithm>
#include <stdexcept>
namespace solar {
namespace {
struct Account { double kinetic=0,rotation=0,potential=0; };
Account account(const std::vector<Body>& bodies) {
    Account r;
    for(const auto& b:bodies) {
        r.potential+=b.binding_correction;
        r.potential-=0.6*G*b.mass*b.mass/b.radius; // uniform-sphere self-binding approximation
        r.kinetic+=0.5*b.mass*b.velocity.dot(b.velocity);
        r.rotation+=b.spin_angular_momentum.dot(b.spin_angular_momentum)/(0.8*b.mass*b.radius*b.radius);
    }
    for(size_t i=0;i<bodies.size();++i) for(size_t j=i+1;j<bodies.size();++j)
        r.potential-=G*bodies[i].mass*bodies[j].mass/(bodies[i].position-bodies[j].position).norm();
    return r;
}
}
void System::set_fragment_count(size_t count) {
    if(count<2 || count>2000 || count%2) throw std::invalid_argument("Use an even fragment count from 2 to 2000");
    fragment_count_=count;
}
void System::resolve(size_t i,size_t j) {
    if(events_.size()>=4096) throw std::runtime_error("Collision event limit reached; reset scenario");
    const Body a=bodies_[i], b=bodies_[j];
    const Body target=a.mass>=b.mass?a:b, projectile=a.mass>=b.mass?b:a;
    const auto before=account(bodies_);
    const auto input=contact_observer?bodies_:std::vector<Body>{};
    const double mass=a.mass+b.mass;
    const Vec3 center=(a.position*a.mass+b.position*b.mass)/mass;
    const Vec3 velocity=(a.velocity*a.mass+b.velocity*b.mass)/mass;
    const Vec3 relative=b.velocity-a.velocity;
    const double energy=0.5*(a.mass/mass)*b.mass*relative.dot(relative);
    const Vec3 normal=(projectile.position-target.position)/(projectile.position-target.position).norm();
    const Vec3 incoming=projectile.velocity-target.velocity;
    const double cosine=std::clamp(-incoming.dot(normal)/std::max(incoming.norm(),1e-30),0.0,1.0);
    const double impact=std::sqrt(std::max(0.0,1-cosine*cosine));
    const Vec3 angular=(a.position-center).cross((a.velocity-velocity)*a.mass)
        +(b.position-center).cross((b.velocity-velocity)*b.mass)
        +a.spin_angular_momentum+b.spin_angular_momentum;
    Body merged=target;
    merged.mass=mass;
    merged.radius=std::cbrt(a.radius*a.radius*a.radius+b.radius*b.radius*b.radius);
    merged.position=center; merged.velocity=velocity; merged.spin_angular_momentum=angular;
    CollisionEvent event{a.id,b.id,time_,relative.norm(),energy,0};
    event.survivor=target.id;event.contact=target.position+normal*target.radius;event.normal=normal;
    event.impact_parameter=impact;
    event.rocky=target.material==Material::Rock || target.material==Material::Ice;
    // Energy/strength cavity estimate, capped: a visual macroscopic approximation, not crater science.
    event.crater_radius=event.rocky?std::min(target.radius*0.32,std::cbrt(energy*cosine*cosine/std::max(target.density()*target.strength,1.0))):0;
    event.crater_depth=event.crater_radius*0.18;
    std::vector<Body> products;
    const double escape_squared=2*G*mass/(a.radius+b.radius);
    const double strength=(a.strength*a.mass+b.strength*b.mass)/mass;
    const bool disrupt=!a.fragment && !b.fragment && event.rocky &&
        relative.dot(relative)>4*escape_squared && energy/(target.mass>10*projectile.mass?projectile.mass:mass)>strength &&
        bodies_.size()+fragment_count_<=2102;
    if(disrupt) {
        const bool retain_primary=target.mass>10*projectile.mass;
        const double ejecta_mass=retain_primary?std::min(2*projectile.mass,mass*0.1):mass;
        const double volume=std::pow(merged.radius,3);
        // Excavated target and projectile each contribute their own specific volume.
        const double eject_volume=retain_primary ? std::pow(projectile.radius,3)+
            (ejecta_mass-projectile.mass)/target.mass*std::pow(target.radius,3):volume;
        const double radius=std::cbrt(eject_volume/fragment_count_);
        auto cells=birth_cells(fragment_count_,radius,normal,retain_primary?0.0:std::min(a.radius,b.radius));
        Vec3 cloud=center;
        if(retain_primary){
            merged.mass=mass-ejecta_mass;merged.radius=std::cbrt(volume-eject_volume);
            double extent=0;
            for(auto p:cells)extent=std::max(extent,-p.dot(normal)+radius);
            Vec3 separation=normal*(merged.radius+extent+radius*0.01);
            merged.position=center-separation*(ejecta_mass/mass);
            cloud=merged.position+separation;
            products.push_back(merged);
        }
        for(auto p:cells){
            Body piece=projectile;
            piece.binding_correction=0;
            piece.id=next_id_++;piece.name="Fragment";piece.fragment=true;
            piece.mass=ejecta_mass/fragment_count_;piece.radius=radius;
            piece.position=cloud+p; products.push_back(piece);
        }
        bool clear=true;
        for(const auto& p:products)for(size_t k=0;k<bodies_.size();++k)if(k!=i&&k!=j)
            clear &= (p.position-bodies_[k].position).norm()>p.radius+bodies_[k].radius;
        if(!clear)products.clear();
        else {
            event.fragments=fragment_count_;event.outcome=retain_primary?"partial_ejection":"disruption";
            if(!retain_primary)event.survivor=0;
        }
    }
    if(products.empty()){
        merged=target;merged.mass=mass;merged.radius=std::cbrt(std::pow(a.radius,3)+std::pow(b.radius,3));
        merged.position=center;
        // Accretion onto a denser core: deposit the lighter mass in a thin outer shell.
        if(target.density()>2*projectile.density()){
            double stratified=target.binding_correction-0.6*G*target.mass*target.mass/target.radius
                -G*projectile.mass*(target.mass+0.5*projectile.mass)/merged.radius;
            merged.binding_correction=stratified+0.6*G*mass*mass/merged.radius;
        }
        products.push_back(merged);
    }
    auto candidate=bodies_;
    candidate.erase(candidate.begin()+j);candidate.erase(candidate.begin()+i);
    candidate.insert(candidate.end(),products.begin(),products.end());
    const double available=energy+a.spin_angular_momentum.dot(a.spin_angular_momentum)/(0.8*a.mass*a.radius*a.radius)
        +b.spin_angular_momentum.dot(b.spin_angular_momentum)/(0.8*b.mass*b.radius*b.radius)
        +(before.potential-account(candidate).potential);
    const Vec3 omega=angular_rate(products,center,angular);
    const double remaining=available-0.5*angular.dot(omega);
    if(remaining<0 || !std::isfinite(remaining)){
        // Infeasible topology: keep the original bodies and use a normal impulse.
        Body t=target,p=projectile;
        double impulse=std::max(0.0,-incoming.dot(normal))*1.8*(t.mass/mass)*p.mass;
        t.velocity-=normal*(impulse/t.mass);p.velocity+=normal*(impulse/p.mass);
        event.dissipated=0.5*(t.mass/mass)*p.mass*std::pow(std::min(0.0,incoming.dot(normal)),2)*(1-0.8*0.8);
        products={t,p};event.fragments=0;event.survivor=t.id;event.outcome="rebound";
    } else {
        double moment=0;
        for(auto& p:products){auto r=p.position-center;moment+=p.mass*r.dot(r);}
        const double expand=moment>0?std::sqrt(2*std::min(remaining,energy*(0.1+0.1*cosine*cosine))/moment):0;
        event.dissipated=remaining-0.5*moment*expand*expand;
        for(auto& p:products){
            auto r=p.position-center;
            auto dv=omega.cross(r)+r*expand;
            p.velocity=velocity+dv;
            p.spin_angular_momentum=omega*(0.4*p.mass*p.radius*p.radius);
            if(p.fragment)event.ejecta_kinetic+=0.5*p.mass*dv.dot(dv);
        }
    }
    bodies_.erase(bodies_.begin()+j);bodies_.erase(bodies_.begin()+i);
    bodies_.insert(bodies_.end(),products.begin(),products.end());
    const auto after=account(bodies_);
    event.kinetic_before=before.kinetic;event.kinetic_after=after.kinetic;
    event.rotation_before=before.rotation;event.rotation_after=after.rotation;
    event.potential_before=before.potential;event.potential_after=after.potential;
    // Legacy signed ledger for existing callers. dissipated is computed from the impulse
    // or the unspent available energy, independently of this global-state difference.
    event.unresolved_internal=(before.kinetic-after.kinetic)+(before.rotation-after.rotation)+(before.potential-after.potential);
    events_.push_back(event);
    if(contact_observer)contact_observer(event,input,bodies_);
}
}
