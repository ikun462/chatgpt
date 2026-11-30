shader_type spatial;
uniform sampler2D albedo_map : source_color, filter_linear_mipmap_anisotropic;
uniform float impact_heat = 0.0;
uniform vec3 scar_axis;
uniform float scar_cosine = 0.0;
varying vec3 local_radial;
void vertex() { local_radial = normalize(VERTEX); }
void fragment() {
    ALBEDO = texture(albedo_map,UV).rgb * COLOR.rgb;
    ROUGHNESS = 1.0;
    float hot = smoothstep(min(scar_cosine,0.999999),1.0,dot(normalize(local_radial),scar_axis))*(1.0-COLOR.r);
    EMISSION = impact_heat*hot*vec3(1.3,0.23,0.045);
}
