#include "physics.hpp"
#include <algorithm>
#include <stdexcept>
namespace solar {
namespace {
struct Account { double kinetic=0,rotation=0,potential=0; };
Account account(const std::vector<Body>& bodies) {
    Account r;
    for(const auto& b:bodies) {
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
        const double radius=merged.radius*std::cbrt(ejecta_mass/mass/double(fragment_count_));
        const double cloud_radius=6*merged.radius*std::pow(double(fragment_count_),1.0/6.0);
        // Geometry-dependent 10–20% of impact energy allocated to radial ejecta.
        const double speed=std::sqrt(2*(0.1+0.1*cosine*cosine)*energy/ejecta_mass);
        for(size_t k=0;k<fragment_count_/2;++k) {
            const double y=(double(k)+0.5)/double(fragment_count_/2);
            const double azimuth=k*PI*(3-std::sqrt(5.0));
            const Vec3 direction{std::sqrt(1-y*y)*std::cos(azimuth),y,std::sqrt(1-y*y)*std::sin(azimuth)};
            for(double sign:{-1.0,1.0}) {
                Body piece=merged;
                piece.id=next_id_++;piece.name="Fragment";piece.fragment=true;
                piece.mass=ejecta_mass/fragment_count_;piece.radius=radius;
                piece.position=center+direction*(sign*cloud_radius);
                piece.velocity=velocity+direction*(sign*speed);
                piece.spin_angular_momentum=angular*(piece.mass/mass);
                products.push_back(piece);
            }
        }
        bool overlap=false;
        for(size_t p=0;p<products.size();++p) {
            for(size_t q=0;q<p;++q) overlap|=(products[p].position-products[q].position).norm()<=2*radius;
            for(size_t k=0;k<bodies_.size();++k) if(k!=i && k!=j)
                overlap|=(products[p].position-bodies_[k].position).norm()<=radius+bodies_[k].radius;
        }
        if(overlap) products.clear();
        else {
            event.fragments=fragment_count_;event.ejecta_kinetic=0.5*ejecta_mass*speed*speed;
            event.outcome=retain_primary?"partial_ejection":"disruption";
            if(retain_primary) {
                merged.mass=mass-ejecta_mass;merged.radius*=std::cbrt(merged.mass/mass);
                merged.spin_angular_momentum=angular*(merged.mass/mass);products.push_back(merged);
            } else event.survivor=0;
        }
    }
    if(products.empty()) products.push_back(merged);
    bodies_.erase(bodies_.begin()+j);bodies_.erase(bodies_.begin()+i);
    bodies_.insert(bodies_.end(),products.begin(),products.end());
    const auto after=account(bodies_);
    event.kinetic_before=before.kinetic;event.kinetic_after=after.kinetic;
    event.rotation_before=before.rotation;event.rotation_after=after.rotation;
    event.potential_before=before.potential;event.potential_after=after.potential;
    // Signed residual. Negative values disclose energy injected by the approximate placement/spin model.
    // No claim of thermodynamic closure, resolved fracture heating.
    event.unresolved_internal=(before.kinetic-after.kinetic)+(before.rotation-after.rotation)+(before.potential-after.potential);
    events_.push_back(event);
}
}
