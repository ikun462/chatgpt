shader_type spatial;
uniform float kelvin=300.0;
uniform float liquid=0.0;
uniform float vapor=0.0;
uniform float shape_seed=0.0;
varying vec3 coord;
void vertex(){
    vec3 p=normalize(VERTEX);
    float ridge=sin(dot(p,vec3(5.4,2.1,3.7))+shape_seed)*cos(dot(p,vec3(-2.2,4.1,1.2)));
    VERTEX*=vec3(1.16,0.82,1.04)*(1.0+ridge*mix(0.22,0.12,liquid));
    coord=VERTEX;
}
void fragment(){
    float vein=0.5+0.5*sin(dot(coord,vec3(9.,5.,3.))+shape_seed+2.0*sin(coord.y*13.0));
    float hot=clamp((kelvin-700.0)/1300.0,0.0,3.0);
    vec3 colour=vec3(hot,0.28*hot*hot,0.055*hot*hot*hot);
    ALBEDO=mix(vec3(0.11,0.085,0.07),vec3(0.26,0.2,0.14),vein);
    NORMAL=normalize(cross(dFdx(VERTEX),dFdy(VERTEX)))*-1.0;
    ROUGHNESS=mix(0.95,0.38,liquid);
    EMISSION=colour*(0.35+vein*0.85)*(1.0+vapor);
}
