// Polygonize a compact density kernel on a sparse grid (six tetrahedra/cube).
#include "solar_simulation.hpp"
#include <godot_cpp/variant/packed_color_array.hpp>
#include <array>
#include <map>
using namespace godot;
namespace {
using GridIndex=std::array<int,3>;
struct Sample{float field=0,heat=0;};
struct Vertex{Vector3 p;float t;};
}
Array SolarSimulation::get_melt_surface(int origin,double units)const {
    PackedVector3Array points;PackedColorArray colors;Array data;
    auto& bodies=system.bodies();
    if(origin<0||size_t(origin)>=bodies.size()||units<=0)return data;
    double cell=0;
    for(auto& b:bodies)if(b.fragment)cell=std::max(cell,b.radius*0.58);
    if(cell<=0)return data;
    std::map<GridIndex,Sample> grid;
    for(auto& b:bodies)if(b.fragment && b.exposed && b.radius>=0.1){
        double melt=0,temp=0;
        for(auto& p:b.contents){auto s=solar::phase(p.layer,p.skin_h);melt+=p.mass*s.liquid/b.mass;temp+=p.mass*s.temperature/b.mass;}
        if(melt<0.18)continue;
        auto c=(b.position-bodies[origin].position)/cell;
        if(std::max({std::abs(c.x),std::abs(c.y),std::abs(c.z)})>1e8)continue;
        double h=1.85*b.radius/cell;
        for(int x=int(std::floor(c.x-h));x<=c.x+h;++x)
        for(int y=int(std::floor(c.y-h));y<=c.y+h;++y)
        for(int z=int(std::floor(c.z-h));z<=c.z+h;++z){
            solar::Vec3 r={x-c.x,y-c.y,z-c.z};
            double w=1-r.dot(r)/(h*h);
            if(w<=0)continue;
            auto& s=grid[{x,y,z}];s.field+=w*w*w;s.heat+=w*w*w*temp;
        }
    }
    constexpr float iso=0.29f;
    const int tetra[][4]={{0,1,3,7},{0,3,2,7},{0,2,6,7},{0,6,4,7},{0,4,5,7},{0,5,1,7}};
    std::map<GridIndex,bool> cubes;
    for(auto& item:grid)if(item.second.field>=iso)for(int i=0;i<8;++i)
        cubes[{item.first[0]-(i&1),item.first[1]-((i>>1)&1),item.first[2]-(i>>2)}]=true;
    auto emit=[&](Vertex p){points.push_back(p.p);colors.push_back(Color(std::clamp(p.t/5000.f,0.f,1.f),0,0));};
    for(auto& cube:cubes){
        Vertex v[8];float f[8];
        for(int i=0;i<8;++i){
            GridIndex key={cube.first[0]+(i&1),cube.first[1]+((i>>1)&1),cube.first[2]+(i>>2)};
            auto it=grid.find(key);auto s=it==grid.end()?Sample{}:it->second;
            f[i]=s.field;v[i]={Vector3(key[0],key[1],key[2])*float(cell/units),s.field>0?s.heat/s.field:0};
        }
        auto edge=[&](int i,int j){float t=(iso-f[i])/(f[j]-f[i]);return Vertex{v[i].p.lerp(v[j].p,t),
            (v[i].t*f[i]*(1-t)+v[j].t*f[j]*t)/iso};};
        for(auto& tet:tetra){
            int hot[4],cold[4],nh=0,nc=0;
            for(int i:tet){if(f[i]>=iso)hot[nh++]=i;else cold[nc++]=i;}
            if(!nh||!nc)continue;
            if(nh==2){
                auto a=edge(hot[0],cold[0]),b=edge(hot[0],cold[1]),c=edge(hot[1],cold[0]),d=edge(hot[1],cold[1]);
                emit(a);emit(b);emit(c);emit(b);emit(d);emit(c);
            }else{
                int* one=nh==1?hot:cold;int* three=nh==1?cold:hot;
                for(int i=0;i<3;++i)emit(edge(one[0],three[i]));
            }
        }
    }
    data.push_back(points);data.push_back(colors);return data;
}
