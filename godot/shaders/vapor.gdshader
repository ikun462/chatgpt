shader_type spatial;
render_mode blend_mix,depth_draw_never;
uniform float kelvin=3200.;
uniform float vapor=1.;
uniform float shape_seed=0.;
uniform float liquid=0.;
varying vec3 p;
void vertex(){p=VERTEX;VERTEX*=1.4+vapor;}
void fragment(){
    float column=pow(abs(dot(normalize(NORMAL),normalize(VIEW))),1.7);
    float striation=0.7+0.3*sin(p.y*8.+shape_seed+sin(p.x*6.));
    float heat=clamp((kelvin-900.)/2000.,0.,2.);
    ALBEDO=vec3(0.45,0.34,0.28);
    EMISSION=vec3(1.,0.32*heat,0.09*heat*heat)*heat;
    ALPHA=0.28*column*striation;
}
