shader_type spatial;
render_mode cull_disabled;
void fragment(){
    float hot=clamp((COLOR.r*5000.0-750.0)/1200.0,0.0,3.0);
    vec3 n=normalize(cross(dFdx(VERTEX),dFdy(VERTEX)));
    NORMAL=faceforward(n,-VIEW,n);
    ALBEDO=vec3(0.19,0.07,0.027);
    EMISSION=vec3(hot,hot*hot*0.16,hot*hot*hot*0.018)*(0.17+0.42*max(0.0,dot(n,normalize(vec3(0.3,0.7,0.5)))));
    ROUGHNESS=0.38;
}
