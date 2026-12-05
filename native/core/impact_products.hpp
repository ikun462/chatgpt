// Finite-volume birth cells and minimum-energy angular momentum allocation.
#pragma once
#include "physics.hpp"
#include <algorithm>
namespace solar {
inline std::vector<Vec3> birth_cells(size_t count, double radius, Vec3 axis, double lobe_offset) {
    // FCC nearest-neighbour spacing exceeds two physical radii. Select cells
    // nearest the two contact lobes (one compact lobe for excavated material).
    const double spacing=2.015*radius/std::sqrt(2.0);
    const double offset=lobe_offset/spacing;
    const int n=int(std::ceil(std::cbrt(2.0*count)+offset))+1;
    std::vector<Vec3> half;
    for(int x=0;x<=n;++x) for(int y=-n;y<=n;++y) for(int z=-n;z<=n;++z)
        if((x+y+z)%2==0 && (x>0 || (x==0 && (y>0 || (y==0&&z>0))))) half.push_back({double(x),double(y),double(z)});
    auto score=[offset](Vec3 p){p.x-=offset;return p.dot(p);};
    std::stable_sort(half.begin(),half.end(),[&](Vec3 a,Vec3 b){return score(a)<score(b);});
    Vec3 u=axis.cross(std::abs(axis.y)<0.8?Vec3{0,1,0}:Vec3{1,0,0});
    u=u/u.norm(); Vec3 v=axis.cross(u);
    std::vector<Vec3> result;
    for(size_t i=0;i<count/2;++i){
        auto q=half[i]; Vec3 p=(axis*q.x+u*q.y+v*q.z)*spacing;
        result.push_back(p);result.push_back(p*(-1));
    }
    return result;
}
// Place symmetric pairs tangent to existing finite parcels along low-discrepancy
// rays. Select the most compact trial, allowing an oblate footprint at contact.
inline std::vector<Vec3> pack_excavation(const std::vector<double>& sizes,double radius,Vec3 axis){
    std::vector<Vec3> result(sizes.size());
    std::vector<size_t> order;
    for(size_t k=0;k<sizes.size();k+=2)order.push_back(k);
    std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){return sizes[a]>sizes[b];});
    Vec3 u=axis.cross(std::abs(axis.y)<0.8?Vec3{0,1,0}:Vec3{1,0,0});u=u/u.norm();
    Vec3 v=axis.cross(u);
    for(size_t k=0;k<order.size();++k){
        size_t id=order[k];double rad=radius*std::cbrt(sizes[id]);double best=1e100;
        for(int trial=0;trial<28;++trial){
            double z=(trial+0.5)/28,angle=2.39996323*(trial+29*k);
            Vec3 n=axis*z+(u*std::cos(angle)+v*std::sin(angle))*std::sqrt(1-z*z);
            double dist=rad*1.02;
            for(size_t j=0;j<k;++j){
                auto q=result[order[j]];double along=std::abs(q.dot(n));
                double gap=(rad+radius*std::cbrt(sizes[order[j]]))*1.015;
                double chord=gap*gap-(q.dot(q)-along*along);
                if(chord>0)dist=std::max(dist,along+std::sqrt(chord));
            }
            double score=dist*(1+0.48*z*z+0.16*std::pow(n.dot(v),2));
            if(score<best){best=score;result[id]=n*dist;result[id+1]=n*(-dist);}
        }
    }
    // Resolve droplets at the free surface, where vacuum cooling applies.
    if(sizes[0]<1e-8){
        double extent=0;
        for(size_t k=2;k<sizes.size();++k)extent=std::max(extent,std::abs(result[k].dot(u))+radius*std::cbrt(sizes[k]));
        result[0]=u*(extent+0.08*radius);result[1]=result[0]*(-1);
    }
    return result;
}
// SPD combined parallel-axis and solid-sphere inertia tensor. Cholesky solve I*w=L.
inline Vec3 angular_rate(const std::vector<Body>& products,Vec3 center,Vec3 L){
    double I[3][3]={},F[3][3]={};
    for(const auto& b:products){
        auto r=b.position-center;double x[]={r.x,r.y,r.z};
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)
            I[i][j]+=b.mass*((i==j?r.dot(r)+b.inertia_factor*b.radius*b.radius:0)-x[i]*x[j]);
    }
    for(int i=0;i<3;++i)for(int j=0;j<=i;++j){
        double s=I[i][j];for(int k=0;k<j;++k)s-=F[i][k]*F[j][k];
        F[i][j]=i==j?std::sqrt(s):s/F[j][j];
    }
    double x[]={L.x,L.y,L.z};
    for(int i=0;i<3;++i){for(int k=0;k<i;++k)x[i]-=F[i][k]*x[k];x[i]/=F[i][i];}
    for(int i=2;i>=0;--i){for(int k=i+1;k<3;++k)x[i]-=F[k][i]*x[k];x[i]/=F[i][i];}
    return {x[0],x[1],x[2]};
}
}
