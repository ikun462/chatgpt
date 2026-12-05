#include "impact_products.hpp"
#include "impact_heat.hpp"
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
        r.rotation+=b.spin_angular_momentum.dot(b.spin_angular_momentum)/(2*b.inertia_factor*b.mass*b.radius*b.radius);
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
        relative.dot(relative)>(projectile.mass>0.01*target.mass&&target.mass>10*projectile.mass?1.0:4.0)*escape_squared && energy/(target.mass>10*projectile.mass?projectile.mass:mass)>strength &&
        bodies_.size()+fragment_count_<=2102;
    if(disrupt) {
        const bool retain_primary=target.mass>10*projectile.mass;
        const double excavation=std::min(projectile.mass,0.15*energy*cosine*cosine/
            std::max(strength+0.5*escape_squared,1.0));
        const double ejecta_mass=retain_primary?std::min(projectile.mass+excavation,mass*0.1):mass;
        const double volume=std::pow(merged.radius,3);
        // Excavated target and projectile each contribute their own specific volume.
        const double eject_volume=retain_primary ? std::pow(projectile.radius,3)+
            (ejecta_mass-projectile.mass)/target.mass*std::pow(target.radius,3):volume;
        const double radius=std::cbrt(eject_volume/fragment_count_);
        std::vector<double> sizes(fragment_count_);
        double total=0;
        for(size_t k=0;k<sizes.size();++k){
            sizes[k]=1+0.14*std::sin((k/2+1)*2.39996323);
            total+=sizes[k];
        }
        bool differentiated_ejecta=retain_primary && target.contents.size()>=4 && excavation>target.contents.front().mass;
        if(differentiated_ejecta){
            // Resolve one antipodal pair at the droplet scale alongside bulk packets.
            // Fixed physical diameter is a resolution choice, not a predicted size law.
            double droplet_mass=(4*PI/3)*std::pow(0.018,3)*substance(Layer::Mantle).rho;
            total-=sizes[0]+sizes[1];
            sizes[0]=sizes[1]=droplet_mass*fragment_count_/ejecta_mass;
            total+=sizes[0]+sizes[1];
        }
        for(auto& x:sizes)x*=fragment_count_/total;
        double largest=radius*std::cbrt(*std::max_element(sizes.begin(),sizes.end()));
        auto cells=birth_cells(fragment_count_,largest,normal,retain_primary?0.0:std::min(a.radius,b.radius));
        if(differentiated_ejecta)cells=pack_excavation(sizes,radius,normal);
        Vec3 cloud=center;
        if(retain_primary){
            merged.mass=mass-ejecta_mass;merged.radius=std::cbrt(volume-eject_volume);
            double extent=0;
            for(auto p:cells)extent=std::max(extent,-p.dot(normal)+largest);
            Vec3 separation=normal*(merged.radius+extent+radius*0.01);
            merged.position=center-separation*(ejecta_mass/mass);
            cloud=merged.position+separation;
            products.push_back(merged);
        }
        for(size_t k=0;k<cells.size();++k){
            auto p=cells[k];
            Body piece=projectile;
            piece.binding_correction=0;
            piece.id=next_id_++;piece.name="Fragment";piece.fragment=true;
            piece.mass=(ejecta_mass/fragment_count_)*sizes[k];piece.radius=radius*std::cbrt(sizes[k]);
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
    bool obstructed=false;
    if(products.size()==1)for(size_t k=0;k<bodies_.size();++k)if(k!=i&&k!=j)
        obstructed |= (products[0].position-bodies_[k].position).norm()<=products[0].radius+bodies_[k].radius;
    // A simultaneous inward contact may accrete as one group. Validate the
    // combined state before exposing any intermediate intersecting product.
    if(obstructed && products.size()==1){
        auto group=products.front();
        group.velocity=velocity; group.spin_angular_momentum=angular;
        std::vector<Body> others;
        std::vector<Parcel> added;
        bool inbound=true;
        for(size_t k=0;k<bodies_.size();++k)if(k!=i&&k!=j){
            const auto& t=bodies_[k];
            auto delta=t.position-center;
            if(delta.norm()>=t.radius+products.front().radius){others.push_back(t);continue;}
            inbound &= delta.dot(t.velocity-velocity)<0;
            double sum=group.mass+t.mass;
            auto r=t.position-group.position, v=t.velocity-group.velocity;
            group.spin_angular_momentum+=r.cross(v)*(group.mass/sum*t.mass)+t.spin_angular_momentum;
            group.position+=r*(t.mass/sum);group.velocity+=v*(t.mass/sum);
            // Preserve the existing dense core when a tenuous surface layer is added.
            double old_binding=group.binding_correction-.6*G*group.mass*group.mass/group.radius;
            group.radius=std::cbrt(std::pow(group.radius,3)+std::pow(t.radius,3));
            group.binding_correction=old_binding-G*t.mass*(group.mass+0.5*t.mass)/group.radius+.6*G*sum*sum/group.radius;
            group.mass=sum;added.insert(added.end(),t.contents.begin(),t.contents.end());
        }
        for(const auto& t:others)inbound &= (t.position-group.position).norm()>t.radius+group.radius;
        others.push_back(group);
        auto after=account(others);
        double loss=(before.kinetic-after.kinetic)+(before.rotation-after.rotation)+(before.potential-after.potential);
        if(inbound && loss>=0){
            auto& body=others.back();body.contents=target.contents;
            body.contents.insert(body.contents.end(),projectile.contents.begin(),projectile.contents.end());
            body.contents.insert(body.contents.end(),added.begin(),added.end());
            event.dissipated=loss;event.unresolved_internal=loss;event.outcome="group_accretion";
            event.kinetic_before=before.kinetic;event.kinetic_after=after.kinetic;
            event.rotation_before=before.rotation;event.rotation_after=after.rotation;
            event.potential_before=before.potential;event.potential_after=after.potential;
            bodies_=std::move(others);events_.push_back(event);
            if(contact_observer)contact_observer(event,input,bodies_);
            return;
        }
    }
    auto candidate=bodies_;
    candidate.erase(candidate.begin()+j);candidate.erase(candidate.begin()+i);
    candidate.insert(candidate.end(),products.begin(),products.end());
    const double available=energy+a.spin_angular_momentum.dot(a.spin_angular_momentum)/(2*a.inertia_factor*a.mass*a.radius*a.radius)
        +b.spin_angular_momentum.dot(b.spin_angular_momentum)/(2*b.inertia_factor*b.mass*b.radius*b.radius)
        +(before.potential-account(candidate).potential);
    const Vec3 omega=angular_rate(products,center,angular);
    const double remaining=available-0.5*angular.dot(omega);
    if(obstructed || remaining<0 || !std::isfinite(remaining)){
        // Infeasible topology: keep the original bodies and use a normal impulse.
        Body t=target,p=projectile;
        double impulse=std::max(0.0,-incoming.dot(normal))*1.8*(t.mass/mass)*p.mass;
        t.velocity-=normal*(impulse/t.mass);p.velocity+=normal*(impulse/p.mass);
        event.dissipated=0.5*(t.mass/mass)*p.mass*std::pow(std::min(0.0,incoming.dot(normal)),2)*(1-0.8*0.8);
        products={t,p};event.fragments=0;event.survivor=t.id;event.outcome="rebound";
        // A bound, slowly settling contact can support angular momentum as an
        // extended aggregate. Preserve its contact binding and directional inertia.
        if(!obstructed && relative.dot(relative)<escape_squared && incoming.dot(normal)>-0.15*std::sqrt(escape_squared)){
            Vec3 rotation=angular_rate({a,b},center,angular);
            double twice_rot=angular.dot(rotation);
            Body aggregate=target;aggregate.mass=mass;aggregate.position=center;aggregate.velocity=velocity;
            aggregate.radius=std::cbrt(std::pow(a.radius,3)+std::pow(b.radius,3));
            aggregate.spin_angular_momentum=angular;
            if(twice_rot>0)aggregate.inertia_factor=angular.dot(angular)/(twice_rot*mass*aggregate.radius*aggregate.radius);
            aggregate.binding_correction=account({a,b}).potential+0.6*G*mass*mass/aggregate.radius;
            auto trial=bodies_;trial.erase(trial.begin()+j);trial[i]=aggregate;
            double loss=before.kinetic+before.rotation-account(trial).kinetic-account(trial).rotation+
                (before.potential-account(trial).potential);
            bool clear=true;
            for(size_t k=0;k<trial.size();++k)if(k!=i)
                clear &= (aggregate.position-trial[k].position).norm()>aggregate.radius+trial[k].radius;
            if(clear && loss>=0){products={aggregate};event.dissipated=loss;event.outcome="contact_aggregate";}
        }
    } else {
        // A directional radial release carries zero net torque. Subtract its
        // mass-weighted mean before normalizing to the available work.
        std::vector<Vec3> field;
        Vec3 mean;
        for(const auto& p:products){
            auto r=p.position-center;
            Vec3 tangent=incoming-normal*incoming.dot(normal);
            double bias=r.norm()>0 ? tangent.dot(r)/(std::max(1.,incoming.norm())*r.norm()) : 0;
            auto release=r*(1.0+0.65*bias);
            field.push_back(release);mean+=release*(p.mass/mass);
        }
        double moment=0;
        for(size_t k=0;k<field.size();++k){field[k]-=mean;moment+=products[k].mass*field[k].dot(field[k]);}
        const double expand=moment>0?std::sqrt(2*std::min(remaining,energy*(0.1+0.1*cosine*cosine))/moment):0;
        event.dissipated=remaining-0.5*moment*expand*expand;
        for(size_t k=0;k<products.size();++k){
            auto& p=products[k];auto r=p.position-center;
            auto dv=omega.cross(r)+field[k]*expand;
            p.velocity=velocity+dv;
            p.spin_angular_momentum=omega*(p.inertia_factor*p.mass*p.radius*p.radius);
            if(p.fragment)event.ejecta_kinetic+=0.5*p.mass*dv.dot(dv);
        }
    }
    deposit_heat(products,target,projectile,event.dissipated,-incoming.dot(normal),event.outcome=="rebound");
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
