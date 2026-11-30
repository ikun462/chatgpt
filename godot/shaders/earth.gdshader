shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx;
uniform sampler2D day_map : source_color, filter_linear_mipmap_anisotropic;
uniform sampler2D night_map : source_color, filter_linear_mipmap;
uniform sampler2D clouds_map : filter_linear_mipmap;
uniform vec3 sun_direction = vec3(0.8,0.2,0.6);
uniform float cloud_offset = 0.0;
uniform bool cloud_shadows = true;
uniform float impact_heat = 0.0;
uniform vec3 scar_axis;
uniform float scar_cosine = 1.0;
varying vec3 local_radial;
varying vec3 world_normal;
void vertex() { local_radial = normalize(VERTEX); world_normal = normalize(MODEL_NORMAL_MATRIX * NORMAL); }
void fragment() {
    vec3 day = texture(day_map, UV).rgb;
    float ocean = smoothstep(0.01, 0.08, day.b - max(day.r, day.g * 0.92));
    float clouds = texture(clouds_map, vec2(UV.x + cloud_offset,UV.y)).r;
    ALBEDO = day * COLOR.rgb * (cloud_shadows ? (1.0 - 0.18*clouds) : 1.0);
    ALBEDO = mix(ALBEDO, vec3(0.34,0.095,0.026), 1.0-COLOR.r);
    ROUGHNESS = mix(0.85,0.22,ocean);
    SPECULAR = mix(0.22,0.65,ocean);
    float daylight = dot(normalize(world_normal),normalize(sun_direction));
    vec3 night = texture(night_map,UV).rgb;
    // Suppress ocean/background from NASA's night composite; lights only on night hemisphere.
    float lights = smoothstep(0.12,0.65,max(night.r,max(night.g,night.b)));
    EMISSION = vec3(1.0,0.67,0.30) * lights * COLOR.r * (1.0-smoothstep(-0.15,0.12,daylight)) * 1.8;
    float hot = smoothstep(min(scar_cosine,0.999999),1.0,dot(normalize(local_radial),scar_axis))*(1.0-COLOR.r);
    EMISSION += impact_heat*hot*vec3(1.3,0.23,0.045);
}
