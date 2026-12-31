// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#include <utility>
#include <cstring>
#ifdef ANDROID
#include "video_core/renderer_vulkan/vk_memory_util.h"
#endif
#include "video_core/renderer_vulkan/vk_scene_effects.h"
#if defined(SARIA_AOT_ONLY) || (defined(ANDROID) && __has_include("video_core/host_shaders/saria_scene_spv.h"))
#include "common/settings.h"
#include "video_core/host_shaders/saria_scene_spv.h"
#define SARIA_BAKED_SCENE_SHADERS 1
#else
#include "video_core/host_shaders/full_screen_triangle_vert.h"
#include "video_core/host_shaders/vulkan_bloom_frag.h"
#include "video_core/host_shaders/vulkan_fxaa_frag.h"
#include "video_core/host_shaders/vulkan_bloom_prefilter_frag.h"
#endif
#include "video_core/renderer_vulkan/vk_descriptor_update_queue.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_render_manager.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/renderer_vulkan/vk_shader_util.h"

namespace Vulkan {
namespace {
constexpr std::array bindings{
    vk::DescriptorSetLayoutBinding{0, vk::DescriptorType::eCombinedImageSampler, 1, vk::ShaderStageFlagBits::eFragment}
    ,vk::DescriptorSetLayoutBinding{2, vk::DescriptorType::eCombinedImageSampler, 1, vk::ShaderStageFlagBits::eFragment}
#ifdef ANDROID
    ,vk::DescriptorSetLayoutBinding{1, vk::DescriptorType::eStorageBuffer, 1, vk::ShaderStageFlagBits::eFragment}
    ,vk::DescriptorSetLayoutBinding{3, vk::DescriptorType::eStorageBuffer, 1, vk::ShaderStageFlagBits::eFragment}
#endif
};
constexpr auto stages = vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment;
#ifdef SARIA_BAKED_SCENE_SHADERS
namespace SceneShaders = SariaSceneSpv;
vk::ShaderModule SceneModule(const SariaSceneSpv::Module& source, vk::ShaderStageFlagBits,
                             vk::Device device) {
    return CompileSPV(source.Code(Settings::values.disable_spirv_optimizer.GetValue()), device);
}
#else
namespace SceneShaders {
constexpr auto occlusion_source = R"(#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(set=0,binding=0) uniform sampler2D depth_image;
#ifdef LINK_MODEL_SHADOW
layout(set=0,binding=1,std430) readonly buffer LinkCaster { float top[]; };
layout(set=0,binding=3,std430) readonly buffer WorldCaster { float scenery[]; };
#endif
layout(push_constant) uniform Params {
    vec2 scale; vec2 offset;
    float direction; float depth_offset; float depth_factor; float w_buffer;
    float quality; float fade_start; float fade_end; float aspect;
    float ambient_enabled; float shadow_taps;
    float edge_guard; float edge_fade;
    vec4 shadow_step; vec4 shadow_viewport; vec4 shadow_tuning;
    vec4 written_bounds;
};

bool in_domain(vec2 p,vec2 lower,vec2 upper) {
    return all(greaterThanEqual(p,lower)) && all(lessThanEqual(p,upper));
}
float edge_feather(vec2 p,vec2 lower,vec2 upper,vec2 inverse_mask_texel) {
    vec2 room=min(p-lower,upper-p)*inverse_mask_texel;
    #ifdef LINK_MODEL_SHADOW
    return smoothstep(1.25,4.0,min(room.x,room.y));
#else
    return smoothstep(edge_guard,edge_fade,min(room.x,room.y));
#endif
}
float view_depth(vec2 position) {
    // Call only for enclosed texel centers. Clamping an invalid coordinate
    // repeats edge depth and invents a blocker/concavity at the viewport seam.
    float raw = textureLod(depth_image,position,0.0).r;
    if (direction > 0.0 ? raw >= 0.99999 : raw <= 0.00001) return 0.0;
    float delta = raw - depth_offset;
    if (w_buffer > 0.5) return delta / depth_factor;
    return delta != 0.0 ? depth_factor / delta : 0.0;
}

float pair_contact(float center,vec2 pixel,vec2 delta,vec2 lower,vec2 upper,vec2 inverse_mask_texel) {
    vec2 inset=abs(delta);
    if (!in_domain(pixel,lower+inset,upper-inset)) return 0.0;
    float a = view_depth(pixel - delta);
    float b = view_depth(pixel + delta);
    if (!(a > 0.0 && b > 0.0)) return 0.0;
    float largest_step = max(abs(a - center), abs(b - center));
    if (largest_step >= 52.0) return 0.0;
    // Reciprocal view depth varies linearly across a projected plane.
    // Cancel that slope before looking for a concavity. Reject silhouettes.
    float plane_center = 2.0 * a * b / (a + b);
    return smoothstep(1.15,5.65,center-plane_center) *
           (1.0-smoothstep(16.0,52.0,largest_step)) *
           edge_feather(pixel,lower+inset,upper-inset,inverse_mask_texel);
}

#ifdef LINK_MODEL_SHADOW
float shadow_test(ivec2 at,int size,float h,int tier) {
    if (any(lessThan(at,ivec2(0))) || any(greaterThanEqual(at,ivec2(size)))) return 0.0;
    int index=at.y*size+at.x;
    float delta;
    if (tier==0) {
        ivec2 minimum=ivec2(top[16],top[17]), extent=ivec2(top[18],top[19]);
        ivec2 local=at-minimum;
        if (any(lessThan(local,ivec2(0))) || any(greaterThanEqual(local,extent))) return 0.0;
        delta=top[30+local.y*extent.x+local.x]-h;
        return smoothstep(0.7,1.5,delta)*(1.0-smoothstep(42.0,60.0,delta));
    }
    int near_size=int(top[3]);
    delta=scenery[(tier==2 ? near_size*near_size : 0)+index]-h;
    // Use a wider receiver bias at coarse resolution to avoid acne on slopes.
    float contact=tier==2 ? smoothstep(4.0,8.0,delta) : smoothstep(2.0,4.0,delta);
    // A tall roof must not erase the shadow at this texel merely because
    // its height replaces a lower blocker. World reach is bounded below.
    return contact;
}

// Recover a local receiver plane without another depth fetch. Reject a
// degenerate quad, depth discontinuities and near-vertical light-space
// planes instead of extrapolating across an unrelated surface.
vec2 receiver_slope(vec3 p,float center) {
    vec3 dx=dFdxFine(p), dy=dFdyFine(p);
    float dzx=abs(dFdxFine(center)), dzy=abs(dFdyFine(center));
    float xx=dot(dx.xy,dx.xy), yy=dot(dy.xy,dy.xy);
    float det=dx.x*dy.y-dx.y*dy.x;
    float depth_step=max(8.0,0.035*center);
    if (dzx>=depth_step || dzy>=depth_step ||
        max(xx,yy)>depth_step*depth_step*4.0 ||
        det*det<=max(1e-8,0.015*xx*yy)) return vec2(0.0);
    vec2 slope=vec2(dx.z*dy.y-dx.y*dy.z,dx.x*dy.z-dx.z*dy.x)/det;
    return dot(slope,slope)<=4.0 ? slope : vec2(0.0);
}

float filtered_caster(vec2 p,int size,float h,int tier,float diameter,vec2 slope) {
    if (size==0 || any(lessThanEqual(p,vec2(0))) || any(greaterThanEqual(p,vec2(1)))) return 0.0;
    vec2 sample_pos=p*float(size)-0.5;
    if (tier==0) {
        vec2 first=vec2(top[16],top[17]);
        vec2 end=first+vec2(top[18],top[19]);
        // One-texel pad includes the full PCF footprint of the cropped map.
        if (any(lessThan(sample_pos,first-1.0)) ||
            any(greaterThan(sample_pos,end))) return 0.0;
    } else {
        int bounds=tier==2 ? 12 : 4;
        if (any(lessThan(sample_pos,vec2(top[bounds],top[bounds+1]))) ||
            any(greaterThan(sample_pos,vec2(top[bounds+2],top[bounds+3])))) return 0.0;
    }
    ivec2 a=ivec2(floor(sample_pos));
    vec2 f=fract(sample_pos);
    // A comparison tap lies on a different point of a sloped receiver.
    // Correct its receiver height before looking for a real blocker.
    vec2 ds=slope*(diameter/float(size));
    float base=h-dot(ds,f);
    float low=mix(shadow_test(a,size,base,tier),shadow_test(a+ivec2(1,0),size,base+ds.x,tier),f.x);
    float high=mix(shadow_test(a+ivec2(0,1),size,base+ds.y,tier),
                   shadow_test(a+ivec2(1,1),size,base+ds.x+ds.y,tier),f.x);
    return mix(low,high,f.y);
}

vec3 light_receiver(float center,vec2 pixel) {
    vec4 eye=vec4(pixel*center,center,1.0);
    return vec3(dot(shadow_step,eye),dot(shadow_viewport,eye),dot(shadow_tuning,eye));
}

float model_shadow(float center,vec3 p,vec2 slope) {
    // Real triangles are the casters. Camera depth only locates receivers.
    if (!(center>0.0)) return 0.0;
    int size=int(shadow_taps);
    float link=0.0;
    // Test the receiver plane at Link's root instead of rejecting every
    // uphill point above his feet. Keep the extension local and bounded.
    float ground_at_root=p.z-dot(slope,p.xy);
    if (center<2200.0 && size>0 && top[23]>0.0 && all(lessThan(abs(p.xy),vec2(40.0)))) {
        // Project the actual Link silhouette onto the game's collision
        // floor. The present depth clips the result to visible ground,
        // and a small feather handles detail in the render mesh.
        vec2 plane=vec2(top[20],top[21]);
        float floor_h=dot(plane,p.xy)+top[22];
        vec3 adjust=vec3(fade_start,fade_end,edge_guard);
        float receiver_gap=p.z+adjust.z-floor_h-dot(plane,adjust.xy);
        if (abs(receiver_gap)<3.25)
            link=0.42*filtered_caster(p.xy/80.0+0.5,size,floor_h,0,80.0,plane)*
                 (1.0-smoothstep(0.75,3.25,abs(receiver_gap)));
    } else if (size>0 && p.z>-75.0 && p.z<28.0 && ground_at_root<5.0 && center<510.0) {
        link=0.42*filtered_caster(p.xy/80.0+0.5,size,p.z,0,80.0,slope)*
             (1.0-smoothstep(1.25,5.0,ground_at_root))*
             smoothstep(-75.0,-60.0,p.z)*(1.0-smoothstep(19.0,28.0,p.z))*
             (1.0-smoothstep(350.0,510.0,center));
    }
    // The world map does not move with Link's interpolated root.
    int scene_size=int(top[3]), distant_size=int(top[11]);
    if ((scene_size==0 && distant_size==0) || link>=0.34) return link;
    vec3 native=p+vec3(fade_start,fade_end,edge_guard);
    vec3 scene=native+vec3(top[0],top[1],top[2]);
    // Anchor the blend to the continuous native player position, not to a
    // snapped map origin. Crossing a cache cell does not jump the blend.
    float reach=max(max(abs(native.x),abs(native.y)),abs(native.z));
    float fine_weight=scene_size==0 ? 0.0 : 1.0-smoothstep(140.0,250.0,reach);
    float fine=0.0, coarse=0.0;
    if (fine_weight>0.0)
        fine=filtered_caster(scene.xy/640.0+0.5,scene_size,scene.z,1,640.0,slope);
    if (fine_weight<1.0 && distant_size>0 && reach<820.0) {
        vec3 distant=native+vec3(top[8],top[9],top[10]);
        coarse=filtered_caster(distant.xy/1920.0+0.5,distant_size,distant.z,2,1920.0,slope)*
               (1.0-smoothstep(560.0,820.0,reach));
    }
    // World scenery fades by native-player reach above, not view-axis
    // depth: yawing the camera must not fade an unchanged world point.
    float world=0.34*mix(coarse,fine,fine_weight);
    return max(link,world);
}

#else
float shadow_hit(float gap) {
    return smoothstep(2.0,3.5,gap)*(1.0-smoothstep(9.0,15.5,gap));
}

float directional_shadow(float center,vec2 pixel,vec2 half_texel,vec2 lower,vec2 upper,
                         vec2 inverse_mask_texel,out float receiver) {
    receiver=0.0;
    float reach = shadow_tuning.x;
    float shadow_end = shadow_tuning.z;
    if (shadow_step.w == 0.0 || !(center > 0.0 && center < shadow_end)) return 0.0;
    vec2 viewport_min = shadow_viewport.xy + half_texel;
    vec2 viewport_max = shadow_viewport.xy + shadow_viewport.zw - half_texel;
    lower=max(lower,viewport_min);
    upper=min(upper,viewport_max);
    receiver=edge_feather(pixel,lower,upper,inverse_mask_texel);
    if (receiver<=0.0) return 0.0;
    vec2 ndc = (pixel - shadow_viewport.xy) / shadow_viewport.zw * 2.0 - 1.0;
    vec2 ray_delta = shadow_step.xy - ndc * shadow_step.z;
    float shadow = 0.0;
    float prev_blocker = 0.0;
    float prev_gap = 0.0;
    float prev_edge = 0.0;
    int refinements_left = 2;
    // 3/6/12 nearest-depth taps over the same reach. A small thickness
    // window rejects most grazing silhouettes and sky leaks at every tier.
    int tap_count = int(clamp(shadow_taps, 1.0, 12.0));
    float tap_step = reach / float(tap_count);
    for (int i = 1; i <= tap_count; ++i) {
        float t = reach * float(i) / float(tap_count);
        float ray_depth = center + t * shadow_step.z;
        if (ray_depth <= 1.0) break;
        vec2 sample_uv = pixel + shadow_viewport.zw * 0.5 * t / ray_depth * ray_delta;
        if (any(lessThan(sample_uv, lower)) || any(greaterThan(sample_uv, upper))) break;
        if (all(lessThan(abs(sample_uv - pixel), half_texel * 2.0))) {prev_blocker=0.0;continue;}
        float blocker_edge=edge_feather(sample_uv,lower,upper,inverse_mask_texel);
        if (blocker_edge<=0.0) {prev_blocker=0.0;continue;}
        float blocker = view_depth(sample_uv);
        if (blocker <= 0.0) {prev_blocker=0.0;continue;}
        float gap = ray_depth - blocker;
        float hit=shadow_hit(gap);
        shadow=max(shadow,hit*blocker_edge*(1.0-0.65*t/reach));
        // The fixed ray can step across the entire useful contact band
        // between neighboring taps, even at a larger output mask resolution.
        // Recover the crossing only on a coherent run of valid depth samples;
        // large silhouette steps and sky gaps must not bridge to a blocker.
        if (prev_blocker>0.0 && prev_gap<3.5 && gap>9.0) {
            float depth_step=abs(blocker-prev_blocker);
            float coherence=1.0-smoothstep(10.0,18.0,depth_step);
            const float contact_depth=6.25;
            float crossing=t-tap_step*(gap-contact_depth)/(gap-prev_gap);
            float recovered=coherence*min(prev_edge,blocker_edge)*(1.0-0.65*crossing/reach);
            shadow=max(shadow,recovered);
        }
        // At an actual silhouette the adjacent depths represent different
        // surfaces. Never interpolate across that jump. Instead take up to
        // two real depth samples only where a ray skipped a possible contact.
        // Handle entry and exit: a narrow part may be visible on either side.
        if (prev_blocker>0.0 && refinements_left>0 &&
            abs(blocker-prev_blocker)>=10.0 &&
            min(prev_gap,gap)<3.5 && max(prev_gap,gap)>9.0 &&
            shadow<0.72*min(prev_edge,blocker_edge)) {
            float near_t=t-tap_step;
            float far_t=t;
            float near_gap=prev_gap;
            float far_gap=gap;
            for (int j=0;j<2 && refinements_left>0;++j) {
                float mid_t=0.5*(near_t+far_t);
                float mid_depth=center+mid_t*shadow_step.z;
                vec2 mid_uv=pixel+shadow_viewport.zw*0.5*mid_t/mid_depth*ray_delta;
                if (!in_domain(mid_uv,lower,upper)) break;
                --refinements_left;
                float mid_blocker=view_depth(mid_uv);
                if (mid_blocker<=0.0) break;
                float mid_gap=mid_depth-mid_blocker;
                shadow=max(shadow,shadow_hit(mid_gap)*edge_feather(mid_uv,lower,upper,
                           inverse_mask_texel)*(1.0-0.65*mid_t/reach));
                if (mid_gap>=3.5 && mid_gap<=9.0) break;
                // Keep only the interval that still brackets the contact;
                // a discontinuity without sampled evidence casts nothing.
                if (min(near_gap,mid_gap)<3.5 && max(near_gap,mid_gap)>9.0) {
                    far_t=mid_t; far_gap=mid_gap;
                } else if (min(mid_gap,far_gap)<3.5 && max(mid_gap,far_gap)>9.0) {
                    near_t=mid_t; near_gap=mid_gap;
                } else break;
            }
        }
        prev_blocker=blocker;
        prev_gap=gap;
        prev_edge=blocker_edge;
    }
    return receiver*shadow_tuning.w*shadow*(1.0-smoothstep(shadow_tuning.y,shadow_end,center));
}

#endif

void main() {
    vec2 image_size = vec2(textureSize(depth_image, 0));
    vec2 half_texel = 0.5 / image_size;
    vec2 inverse_mask_texel=1.0/max(fwidth(uv),1.0/image_size);
    vec2 lower=written_bounds.xy+half_texel;
    vec2 upper=written_bounds.zw-half_texel;
    // Snap to a common source texel and sample symmetric integer offsets.
    // Nearest rounding on opposite sides must not invent a slope change.
    vec2 pixel = (floor(uv * image_size) + vec2(0.5)) / image_size;
    bool valid_pixel=in_domain(pixel,lower,upper);
#ifdef LINK_MODEL_SHADOW
    // Every quad lane reaches the derivatives. Clamp the fetch at the
    // trusted depth domain without allowing clamped lanes to cast shadow.
    vec2 depth_pixel=clamp(pixel,lower,upper);
    float center=view_depth(depth_pixel);
    vec3 light_point=light_receiver(center,depth_pixel);
    vec2 slope=receiver_slope(light_point,center);
    if (!valid_pixel) {color=vec4(0.0);return;}
#else
    if (!valid_pixel) {color=vec4(0.0);return;}
    float center=view_depth(pixel);
#endif
    float ao = 0.0;
#ifdef LINK_MODEL_SHADOW
    const float ao_near=480.0, ao_far=1050.0;
#else
    float ao_near=fade_start, ao_far=fade_end;
#endif
    if (ambient_enabled > 0.0 && center > 0.0 && center < ao_far) {
        vec2 radius = scale * vec2(max(aspect, 1.0), max(1.0 / aspect, 1.0)) *
                      clamp(2.2 / center, 0.004, 0.015);
        vec2 axis_radius = max(vec2(1.0), round(radius * image_size)) / image_size;
        float ambient = pair_contact(center, pixel, vec2(axis_radius.x, 0.0), lower, upper, inverse_mask_texel) +
                        pair_contact(center, pixel, vec2(0.0, axis_radius.y), lower, upper, inverse_mask_texel);
        if (quality > 1.5) {
            vec2 diagonal = max(vec2(1.0), round(radius * image_size * 0.70710678)) / image_size;
            ambient += pair_contact(center, pixel, diagonal, lower, upper, inverse_mask_texel) +
                       pair_contact(center, pixel, vec2(diagonal.x, -diagonal.y), lower, upper, inverse_mask_texel);
            ambient *= 0.5;
        }
        float range = 1.0 - smoothstep(ao_near, ao_far, center);
        ao = 0.22 * ambient * range;
    }
    // Save receiver validity to protect clear sky and the viewport seam from
    // the resolve pass, without another scene-depth fetch in the composite.
#ifdef LINK_MODEL_SHADOW
    float shadow=model_shadow(center,light_point,slope);
    color=vec4(ao,shadow,0.0,0.0);
#else
    float receiver;
    float shadow=directional_shadow(center,pixel,half_texel,lower,upper,inverse_mask_texel,receiver);
    color=vec4(ao,shadow,receiver,0.0);
#endif
}
)";
constexpr auto composite_source = R"(#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(set=0,binding=0) uniform sampler2D glow;
layout(push_constant) uniform Params { vec2 scale; vec2 offset; float intensity; };
void main() { color = vec4(texture(glow, uv).rgb * intensity, 0.0); }
)";
constexpr auto combined_source = R"(#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(set=0,binding=0) uniform sampler2D filtered_scene;
layout(set=0,binding=2) uniform sampler2D glow;
layout(push_constant) uniform Params { vec2 scale; vec2 offset; float intensity; };
void main() {
    vec3 scene = textureLod(filtered_scene, uv, 0.0).rgb;
    vec3 bloom = textureLod(glow, uv, 0.0).rgb * intensity;
    color = vec4(fma(bloom, 1.0 - scene, scene), 0.0);
}
)";
constexpr auto depth_composite_source = R"(#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(set=0,binding=0) uniform sampler2D occlusion_and_shadow;
#ifdef SPLIT_AMBIENT
layout(set=0,binding=2) uniform sampler2D ambient_mask;
#endif
layout(push_constant) uniform Params { vec2 scale; vec2 offset; float intensity; float shadow_resolve; };
vec2 mask_coordinate(vec2 at,vec2 size) {
    // Remap only the interpolation weights, not the mask resolution. This
    // preserves continuous filtering but limits spreading across contact edges.
    vec2 sample_pos=at*size-0.5;
    vec2 frac=fract(sample_pos);
    vec2 weight=mix(frac,frac*frac*(3.0-2.0*frac),0.72);
    return (floor(sample_pos)+weight+0.5)/size;
}
void main() {
    vec2 size=vec2(textureSize(occlusion_and_shadow,0));
    vec2 coord=mask_coordinate(uv,size);
    vec3 mask=texture(occlusion_and_shadow,coord).rgb;
    float shadow=mask.g;
    if (shadow_resolve>0.0 && mask.b>0.0) {
        vec2 texel=1.0/size;
        // Close narrow seams only when the shadow is supported on both
        // sides. Unlike dilation or blur, this does not grow one-sided edges.
        float horizontal=min(texture(occlusion_and_shadow,coord-vec2(texel.x,0)).g,
                             texture(occlusion_and_shadow,coord+vec2(texel.x,0)).g);
        float vertical=min(texture(occlusion_and_shadow,coord-vec2(0,texel.y)).g,
                           texture(occlusion_and_shadow,coord+vec2(0,texel.y)).g);
        shadow=mix(shadow,max(shadow,max(horizontal,vertical)),0.82*mask.b);
    }
#ifdef SPLIT_AMBIENT
    float ao = intensity * texture(ambient_mask,mask_coordinate(uv,vec2(textureSize(ambient_mask,0)))).r;
#else
    float ao = intensity * mask.r;
#endif
    float darken = ao + (1.0 - ao) * shadow;
    color = vec4(vec3(darken), 0.0);
}
)";
constexpr std::string_view fullscreen = HostShaders::FULL_SCREEN_TRIANGLE_VERT;
constexpr std::string_view prefilter = HostShaders::VULKAN_BLOOM_PREFILTER_FRAG;
constexpr std::string_view blur = HostShaders::VULKAN_BLOOM_FRAG;
constexpr std::string_view fxaa = HostShaders::VULKAN_FXAA_FRAG;
constexpr std::string_view combined = combined_source, composite = composite_source;
constexpr std::string_view occlusion = occlusion_source, model_occlusion = occlusion_source;
constexpr std::string_view depth_composite = depth_composite_source, depth_composite_split = depth_composite_source;
} // namespace SceneShaders
vk::ShaderModule SceneModule(std::string_view source, vk::ShaderStageFlagBits stage, vk::Device device) {
    return Compile(source, stage, device);
}
#endif
}
SceneEffects::SceneEffects(const Instance& instance, Scheduler& s, RenderManager& m, DescriptorUpdateQueue& u)
    : instance(instance), scheduler(s), manager(m), updates(u), device(instance.GetDevice()),
      depth_mask_dimension_limit(std::min(8192u,instance.GetPhysicalDevice().getProperties().limits.maxImageDimension2D)),
#ifdef ANDROID
      model_shadow_alignment(std::max<vk::DeviceSize>({4,instance.NonCoherentAtomSize(),
          instance.GetPhysicalDevice().getProperties().limits.minStorageBufferOffsetAlignment})),
#endif
      descriptors(instance, s.GetMasterSemaphore(), bindings, 32), highlights(instance, s, m),
      horizontal_glow(instance, s, m), glow(instance, s, m), filtered(instance, s, m) {
    const vk::PushConstantRange range{stages, 0, sizeof(Parameters)};
    layout = device.createPipelineLayoutUnique({.setLayoutCount=1, .pSetLayouts=&descriptors.Layout(),
        .pushConstantRangeCount=1, .pPushConstantRanges=&range});
    vertex = vk::UniqueShaderModule(SceneModule(SceneShaders::fullscreen, vk::ShaderStageFlagBits::eVertex, device), device);
    sampler = device.createSamplerUnique({.magFilter=vk::Filter::eLinear, .minFilter=vk::Filter::eLinear,
        .addressModeU=vk::SamplerAddressMode::eClampToEdge, .addressModeV=vk::SamplerAddressMode::eClampToEdge,
        .addressModeW=vk::SamplerAddressMode::eClampToEdge});
}
#ifdef SARIA_GAME_RECOMP
unsigned SceneEffects::Prewarm() {
    using VideoCore::PixelFormat;
    const auto offscreen=manager.GetRenderpass(PixelFormat::RGBA8,PixelFormat::Invalid,false,true);
    const auto scene=manager.GetRenderpass(PixelFormat::RGBA8,PixelFormat::D24S8,false);
    unsigned ready=0;
    for (auto effect : {Pass::Fxaa,Pass::Prefilter,Pass::Blur,Pass::Occlusion,Pass::OcclusionModel})
        if (Pipeline(offscreen,effect)) ++ready;
    for (auto effect : {Pass::Combined,Pass::Copy,Pass::Composite,Pass::Multiply,Pass::MultiplySplit})
        if (Pipeline(scene,effect)) ++ready;
    return ready;
}
#endif

SceneEffects::~SceneEffects() {
#ifdef ANDROID
    if (active_shadow_slot) scheduler.Finish();
    for (const auto& slot:static_shadow_slots)
        if (slot.mapped) device.unmapMemory(*slot.memory);
#endif
}
vk::Pipeline SceneEffects::Pipeline(vk::RenderPass pass, Pass effect) {
    auto& cached = pipelines[{pass, effect}];
    if (cached) return *cached;
    const vk::PipelineVertexInputStateCreateInfo input{};
    const vk::PipelineInputAssemblyStateCreateInfo assembly{.topology=vk::PrimitiveTopology::eTriangleList};
    const vk::PipelineViewportStateCreateInfo viewport{.viewportCount=1,.scissorCount=1};
    const vk::PipelineRasterizationStateCreateInfo raster{.polygonMode=vk::PolygonMode::eFill,.lineWidth=1};
    const vk::PipelineMultisampleStateCreateInfo msaa{.rasterizationSamples=vk::SampleCountFlagBits::e1};
    const vk::PipelineDepthStencilStateCreateInfo depth{};
    const bool multiply = effect == Pass::Multiply || effect == Pass::MultiplySplit;
    const vk::PipelineColorBlendAttachmentState blend{.blendEnable=effect == Pass::Composite || multiply,
        .srcColorBlendFactor=multiply ? vk::BlendFactor::eZero : vk::BlendFactor::eOneMinusDstColor,
        .dstColorBlendFactor=multiply ? vk::BlendFactor::eOneMinusSrcColor : vk::BlendFactor::eOne,
        .colorBlendOp=vk::BlendOp::eAdd,.colorWriteMask=vk::ColorComponentFlagBits::eR |
            vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB};
    const vk::PipelineColorBlendStateCreateInfo blending{.attachmentCount=1,.pAttachments=&blend};
    const std::array dynamic{vk::DynamicState::eViewport,vk::DynamicState::eScissor};
    const vk::PipelineDynamicStateCreateInfo dynamics{.dynamicStateCount=2,.pDynamicStates=dynamic.data()};
    // The copy and bloom composite share a sampler shader and differ in blending.
    vk::UniqueShaderModule* fragment = &composite;
    auto source = SceneShaders::composite;
    switch (effect) {
    case Pass::Prefilter: fragment = &prefilter; source = SceneShaders::prefilter; break;
    case Pass::Blur: fragment = &blur; source = SceneShaders::blur; break;
    case Pass::Combined: fragment = &combined; source = SceneShaders::combined; break;
    case Pass::Fxaa: fragment = &fxaa; source = SceneShaders::fxaa; break;
    case Pass::Occlusion: fragment = &occlusion; source = SceneShaders::occlusion; break;
    case Pass::OcclusionModel: fragment = &model_occlusion; source = SceneShaders::model_occlusion; break;
    case Pass::MultiplySplit: fragment = &depth_composite_split; source = SceneShaders::depth_composite_split; break;
    case Pass::Multiply: fragment = &depth_composite; source = SceneShaders::depth_composite; break;
    case Pass::Copy:
    case Pass::Composite: break;
    }
    if (!*fragment) {
#ifndef SARIA_BAKED_SCENE_SHADERS
        std::string model_source;
        if (effect == Pass::OcclusionModel || effect == Pass::MultiplySplit) {
            model_source=std::string(source);
            model_source.insert(model_source.find('\n')+1,effect==Pass::OcclusionModel ?
                "#define LINK_MODEL_SHADOW\n" : "#define SPLIT_AMBIENT\n");
            source=model_source;
        }
#endif
        const auto module=SceneModule(source, vk::ShaderStageFlagBits::eFragment, device);
        if (!module) return {};
        *fragment=vk::UniqueShaderModule(module,device);
    }
    const std::array<vk::PipelineShaderStageCreateInfo,2> shaders{{
        {.stage=vk::ShaderStageFlagBits::eVertex,.module=*vertex,.pName="main"},
        {.stage=vk::ShaderStageFlagBits::eFragment,.module=**fragment,.pName="main"}}};
    const vk::GraphicsPipelineCreateInfo info{.stageCount=2,.pStages=shaders.data(),.pVertexInputState=&input,
        .pInputAssemblyState=&assembly,.pViewportState=&viewport,.pRasterizationState=&raster,
        .pMultisampleState=&msaa,.pDepthStencilState=&depth,.pColorBlendState=&blending,
        .pDynamicState=&dynamics,.layout=*layout,.renderPass=pass};
    auto result = device.createGraphicsPipelineUnique({}, info);
    if (result.result != vk::Result::eSuccess) return {};
    cached = std::move(result.value);
    return *cached;
}
void SceneEffects::Draw(vk::Pipeline pipeline, vk::ImageView input, vk::Rect2D region,
                      const Parameters& parameters, bool nearest,
                      vk::ImageView ambient_input, const ShadowBuffers* model_input) {
    const auto set = descriptors.Commit();
    updates.AddImageSampler(set, 0, 0, input, nearest ? *nearest_sampler : *sampler);
    if (ambient_input) updates.AddImageSampler(set, 2, 0, ambient_input, *sampler);
#ifdef ANDROID
    if (model_input) {
        const auto& m=*model_input;
        updates.AddBuffer(set,1,model_shadow_stream->Handle(),m.offset,m.bytes,vk::DescriptorType::eStorageBuffer);
        updates.AddBuffer(set,3,m.world_buffer,m.world_offset,m.world_bytes,vk::DescriptorType::eStorageBuffer);
    }
#else
    (void)model_input;
#endif
    scheduler.Record([pipeline,set,region,parameters,push=*layout](vk::CommandBuffer cmd) {
        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics,pipeline);
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,push,0,set,{});
        cmd.setViewport(0,vk::Viewport{float(region.offset.x),float(region.offset.y),
            float(region.extent.width),float(region.extent.height),0,1});
        cmd.setScissor(0,region);
        cmd.pushConstants(push,stages,0,sizeof(parameters),parameters.data());
        cmd.draw(3,1,0,0);
    });
    scheduler.MakeDirty(StateFlags::Pipeline | StateFlags::DescriptorSets);
}
bool SceneEffects::Prepare(vk::Image image, vk::ImageView view, vk::Extent2D size, vk::Rect2D region, Options options) {
    if (!region.extent.width || !region.extent.height || region.offset.x < 0 || region.offset.y < 0 ||
        region.extent.width > size.width || region.extent.height > size.height ||
        static_cast<u32>(region.offset.x) > size.width - region.extent.width ||
        static_cast<u32>(region.offset.y) > size.height - region.extent.height) return false;
    const auto pass = manager.GetRenderpass(VideoCore::PixelFormat::RGBA8, VideoCore::PixelFormat::Invalid, false, true);
    manager.EndRendering();
    scheduler.Record([image](vk::CommandBuffer cmd) {
        const vk::ImageMemoryBarrier barrier{.srcAccessMask=vk::AccessFlagBits::eColorAttachmentWrite,
            .dstAccessMask=vk::AccessFlagBits::eShaderRead,.oldLayout=vk::ImageLayout::eGeneral,
            .newLayout=vk::ImageLayout::eGeneral,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.image=image,
            .subresourceRange={vk::ImageAspectFlagBits::eColor,0,1,0,1}};
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eColorAttachmentOutput,vk::PipelineStageFlagBits::eFragmentShader,
            {},{},{},barrier);
    });
    const Parameters source_rect{float(region.extent.width)/size.width,
        float(region.extent.height)/size.height,float(region.offset.x)/size.width,float(region.offset.y)/size.height,0};
    if (options.fxaa) {
        const auto pipeline = Pipeline(pass, Pass::Fxaa);
        if (!filtered.CanBatch(region.extent.width, region.extent.height)) filtered.NextFrame();
        if (!pipeline || !filtered.Begin(region.extent.width, region.extent.height, 1.f, false, true)) return false;
        auto params = source_rect;
        params[4] = options.fxaa_strength;
        Draw(pipeline, view, {{0,0},region.extent}, params);
        filtered.End();
    }
    if (options.bloom > 0) {
        constexpr vk::Extent2D glow_size{72, 128};
        constexpr vk::Extent2D highlight_size{glow_size.width * 2, glow_size.height * 2};
        constexpr vk::Extent2D row_size{glow_size.width, highlight_size.height};
        const auto prefilter_pipeline = Pipeline(pass, Pass::Prefilter);
        const auto blur_pipeline = Pipeline(pass, Pass::Blur);
        if (!prefilter_pipeline || !blur_pipeline || !highlights.Begin(highlight_size.width, highlight_size.height, 1.f, false, true)) return false;
        Draw(prefilter_pipeline, view, {{0,0},highlight_size}, source_rect);
        highlights.End();
        if (!horizontal_glow.Begin(row_size.width, row_size.height, 1.f, false, true)) return false;
        Draw(blur_pipeline, highlights.View(), {{0,0},row_size}, {1,1,0,0,0});
        horizontal_glow.End();
        if (!glow.Begin(glow_size.width, glow_size.height, 1.f, false, true)) return false;
        Draw(blur_pipeline, horizontal_glow.View(), {{0,0},glow_size}, {1,1,0,0,1});
        glow.End();
    }
    // Complete source sampling before its attachment is written again.
    scheduler.Record([](vk::CommandBuffer cmd) {
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eFragmentShader,
            vk::PipelineStageFlagBits::eColorAttachmentOutput,{},{},{},{});
    });
    return true;
}
bool SceneEffects::SupportsSampledReplayDepth(const Instance& instance) {
    const auto& traits = instance.GetTraits(VideoCore::PixelFormat::D24S8);
    const auto usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eDepthStencilAttachment |
                       vk::ImageUsageFlagBits::eTransferDst;
    if ((traits.usage & usage) != usage) return false;
    vk::ImageFormatProperties props{};
    const auto physical = instance.GetPhysicalDevice();
    if (physical.getImageFormatProperties(
            traits.native, vk::ImageType::e2D, vk::ImageTiling::eOptimal, usage, {}, &props) !=
        vk::Result::eSuccess)
        return false;
    // Keep the existing private attachment valid at every supported resolution;
    // skip the optional feature if sampled usage narrows the supported extent.
    const auto limit = std::min(8192u, physical.getProperties().limits.maxImageDimension2D);
    return props.maxExtent.width >= limit && props.maxExtent.height >= limit &&
           bool(props.sampleCounts & vk::SampleCountFlagBits::e1);
}

std::array<unsigned, 2> SceneEffects::TakeDepthMaskSize() {
    return std::exchange(completed_depth_mask_size, {});
}

#ifdef ANDROID
vk::Buffer SceneEffects::KeepWorldShadow(const OOT3D::LinkModelShadow::Map& map,
    const OOT3D::LinkModelShadow::Map& distant,u64 revision) {
    if (active_shadow_slot && uploaded_scene_revision==revision)
        return *active_shadow_slot->buffer;
    // Previous native and interpolated draws can still refer to an old slot.
    // If there is unsubmitted replay, fence recycling until it has drained.
    const bool deferred=scheduler.HasReplay() || scheduler.CapturingReplay();
    const auto tick=scheduler.CurrentTick();
    if (!deferred) {
        for (auto& slot:static_shadow_slots) slot.fence.ReplayDrained(tick);
    }
    auto* semaphore=scheduler.GetMasterSemaphore();
    semaphore->Refresh();
    const auto gpu_tick=semaphore->KnownGpuTick();
    for (auto& slot:static_shadow_slots) {
        if (&slot==active_shadow_slot || !slot.fence.Reusable(gpu_tick))
            continue;
        if (!slot.buffer) {
            constexpr u32 far_dim=OOT3D::LinkModelShadow::DistantSceneSize;
            constexpr u32 near_dim=OOT3D::LinkModelShadow::MaxSceneMapSize;
            constexpr u32 max_map_bytes=(near_dim*near_dim+far_dim*far_dim)*sizeof(float);
            try {
                vk::UniqueDeviceMemory memory;
                auto buffer=device.createBufferUnique({.size=max_map_bytes,
                    .usage=vk::BufferUsageFlagBits::eStorageBuffer,
                    .sharingMode=vk::SharingMode::eExclusive});
                const auto required=device.getBufferMemoryRequirements(*buffer);
                const auto properties=instance.GetPhysicalDevice().getMemoryProperties();
                const auto coherent=vk::MemoryPropertyFlagBits::eHostVisible|vk::MemoryPropertyFlagBits::eHostCoherent;
                auto type=FindMemoryType(properties,coherent|vk::MemoryPropertyFlagBits::eDeviceLocal,
                    required.memoryTypeBits);
                if (!type) type=FindMemoryType(properties,coherent,required.memoryTypeBits);
                if (!type) return {};
                memory=device.allocateMemoryUnique({.allocationSize=required.size,.memoryTypeIndex=*type});
                device.bindBufferMemory(*buffer,*memory,0);
                slot.mapped=device.mapMemory(*memory,0,required.size);
                slot.memory=std::move(memory);
                slot.buffer=std::move(buffer);
            } catch (const vk::SystemError& error) {
                const auto code=static_cast<vk::Result>(error.code().value());
                if (code!=vk::Result::eErrorOutOfHostMemory && code!=vk::Result::eErrorOutOfDeviceMemory &&
                    code!=vk::Result::eErrorMemoryMapFailed) throw;
                return {};
            }
        }
        const auto near_bytes=map.Ready()?map.samples.size()*sizeof(float):0u;
        if (near_bytes) std::memcpy(slot.mapped,map.samples.data(),near_bytes);
        if (distant.Ready())
            std::memcpy(static_cast<char*>(slot.mapped)+near_bytes,distant.samples.data(),
                        distant.samples.size()*sizeof(float));
        if (active_shadow_slot) active_shadow_slot->fence.Retire(tick,deferred);
        active_shadow_slot=&slot;
        uploaded_scene_revision=revision;
        return *slot.buffer;
    }
    // Never stall waiting for a reusable scenery slot. This uncommon path
    // streams the complete current maps for native and replay this frame.
    return {};
}

SceneEffects::ModelShadow SceneEffects::UploadModelShadow(const OOT3D::LinkModelShadow::Map& link,
    const OOT3D::LinkModelShadow::Map& scene,const OOT3D::LinkModelShadow::Map& distant,
    OOT3D::LinkModelShadow::Point link_origin,u64 scene_revision,
    OOT3D::ProjectedGroundShadow::Plane floor) {
    namespace Shadow=OOT3D::LinkModelShadow;
    const auto link_crop=link.Ready()?link.OccupiedCrop():Shadow::Map::Crop{};
    const auto link_size=link_crop.Area()?link.size:0u, scene_size=scene.Ready()?scene.size:0u;
    const auto distant_size=distant.Ready()?distant.size:0u;
    if (!link_size && !scene_size && !distant_size) return {};
    if (!model_shadow_stream)
        model_shadow_stream=std::make_unique<StreamBuffer>(instance,scheduler,
            vk::BufferUsageFlagBits::eStorageBuffer,Shadow::MaxShadowStreamBytes);
    const auto world=(scene_size || distant_size)?KeepWorldShadow(scene,distant,scene_revision):vk::Buffer{};
    const auto storage=Shadow::UploadLayout(link_size,scene_size,model_shadow_alignment,
                                            bool(world),distant_size,link_crop.Area());
    const auto [dst,offset,_]=model_shadow_stream->Map(storage.stream_bytes,model_shadow_alignment);
    const auto delta=Shadow::LightSpace(link_origin,scene.origin,scene.light);
    const auto box=scene.SampleBounds();
    const auto far_delta=Shadow::LightSpace(link_origin,distant.origin,distant.light);
    const auto far_box=distant.SampleBounds();
    // All three maps use this frame's world light. A retained empty map
    // can have an older direction, so use a map that has actual samples.
    const auto light=scene_size ? scene.light : (distant_size ? distant.light : link.light);
    const std::array header{delta[0],delta[1],delta[2],float(scene_size),box[0],box[1],box[2],box[3],
        far_delta[0],far_delta[1],far_delta[2],float(distant_size),far_box[0],far_box[1],far_box[2],far_box[3],
        float(link_crop.x),float(link_crop.y),float(link_crop.width),float(link_crop.height),
        floor[0],floor[1],floor[2],floor[3],
        link_origin[0],link_origin[1],link_origin[2],light.x,light.z,float(link_size)};
    std::memcpy(dst,header.data(),sizeof(header));
    static_assert(sizeof(header)==Shadow::SceneUploadLayout::HeaderBytes);
    if (link_size) link.CopyCrop(dst+sizeof(header),link_crop);
    if (storage.world_offset) {
        auto* world_dst=dst+storage.world_offset;
        const auto near_bytes=scene_size*scene_size*sizeof(float);
        if (near_bytes) std::memcpy(world_dst,scene.samples.data(),near_bytes);
        if (distant_size) std::memcpy(world_dst+near_bytes,distant.samples.data(),
                                     storage.world_bytes-near_bytes);
    }
    model_shadow_stream->Commit(storage.stream_bytes);
    ModelShadow result{};
    result.link_size=link_size;result.scene_size=scene_size;result.distant_size=distant_size;
    result.buffers={offset,storage.link_bytes,world?world:model_shadow_stream->Handle(),
        world?0u:offset+storage.world_offset,storage.world_bytes?storage.world_bytes:u32(sizeof(float))};
    return result;
}
#endif

bool SceneEffects::PrepareOcclusion(const DepthInput& depth, vk::Rect2D region, OcclusionQuality tuning) {
#ifdef ANDROID
    const auto model_rows=depth.model_shadow ? OOT3D::LinkModelShadow::ForAttachment(
        depth.model_shadow.rows,depth.model_shadow.viewport,depth.extent.width,depth.extent.height) :
        std::nullopt;
    const bool use_model=bool(model_rows);
#else
    constexpr bool use_model=false;
#endif
    separate_ambient=false;
    if ((!depth.ambient && !depth.shadow_ray && !use_model) || !depth.image || !depth.view ||
        region.offset.x < 0 || region.offset.y < 0 ||
        !region.extent.width || !region.extent.height ||
        u64(region.offset.x) + region.extent.width > depth.extent.width ||
        u64(region.offset.y) + region.extent.height > depth.extent.height)
        return false;
    const auto depth_bounds=OOT3D::DepthMask::TexelBounds(depth.written_region,
        {u32(region.offset.x),u32(region.offset.y),u32(region.offset.x)+region.extent.width,
         u32(region.offset.y)+region.extent.height},depth.extent.width,depth.extent.height);
    if (!depth_bounds) return false;
    if (!nearest_sampler) nearest_sampler = device.createSamplerUnique({
        .magFilter=vk::Filter::eNearest, .minFilter=vk::Filter::eNearest,
        .addressModeU=vk::SamplerAddressMode::eClampToEdge,
        .addressModeV=vk::SamplerAddressMode::eClampToEdge,
        .addressModeW=vk::SamplerAddressMode::eClampToEdge});
    const auto pass = manager.GetRenderpass(VideoCore::PixelFormat::RGBA8, VideoCore::PixelFormat::Invalid, false, true);
    const auto pipeline = Pipeline(pass, use_model ? Pass::OcclusionModel : Pass::Occlusion);
    if (!pipeline) return false;
    manager.EndRendering();
    // World depth is read only from a different, color-only render pass.
    // Keep the guest's normal GENERAL layout and synchronize both aspects
    // for D24S8 devices without separate depth/stencil layout support.
    scheduler.Record([depth](vk::CommandBuffer cmd) {
        const vk::ImageMemoryBarrier barrier{
            .srcAccessMask=vk::AccessFlagBits::eDepthStencilAttachmentWrite | vk::AccessFlagBits::eTransferWrite,
            .dstAccessMask=vk::AccessFlagBits::eShaderRead,.oldLayout=vk::ImageLayout::eGeneral,
            .newLayout=vk::ImageLayout::eGeneral,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.image=depth.image,
            .subresourceRange={depth.aspects,0,1,0,1}};
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eEarlyFragmentTests |
            vk::PipelineStageFlagBits::eLateFragmentTests | vk::PipelineStageFlagBits::eTransfer,
            vk::PipelineStageFlagBits::eFragmentShader, {}, {}, {}, barrier);
    });
    using namespace OOT3D::AmbientOcclusion;
    namespace Mask = OOT3D::DepthMask;
    const int quality = ClampQuality(tuning.ao_tier);
    const int shadow_quality = tuning.shadow_tier;
    const bool shadows = bool(depth.shadow_ray);
    const auto old_ao_edge = MaskShortEdge(quality);
    const auto old_shadow_edge = OOT3D::DirectionalShadow::MaskShortEdge(shadow_quality);
    // The original single RG mask keeps native/replay compositing to one pass.
    // Inactive channels cannot raise it; active channels share the larger request.
    auto mask_size = Mask::TuningMaskSize(region.extent.width, region.extent.height,
        depth_mask_dimension_limit, depth.ambient, tuning.ao_resolution, old_ao_edge,
        shadows || use_model, tuning.shadow_resolution, old_shadow_edge);
    const auto auto_size = Mask::TuningMaskSize(region.extent.width, region.extent.height,
        depth_mask_dimension_limit, depth.ambient, Mask::AutomaticResolution, old_ao_edge,
        shadows || use_model, Mask::AutomaticResolution, old_shadow_edge);
    const auto begin = [&](const std::array<unsigned,2>& size) {
        if (failed_depth_mask_sizes.contains(size)) return false;
        if (!occlusion_mask) occlusion_mask = std::make_unique<MM3D::PromptLayer>(instance, scheduler, manager);
        if (!occlusion_mask->CanBatch(size[0], size[1])) occlusion_mask->NextFrame();
        try {
            return occlusion_mask->Begin(size[0],size[1], 1.f, false, true);
        } catch (const vk::SystemError& error) {
            const auto code = static_cast<vk::Result>(error.code().value());
            if (code != vk::Result::eErrorOutOfDeviceMemory && code != vk::Result::eErrorOutOfHostMemory)
                throw;
            // Do not repeatedly recreate/fail the same image on every guest frame.
            failed_depth_mask_sizes.insert(size);
            occlusion_mask.reset();
            return false;
        }
    };
    Parameters parameters{float(region.extent.width)/depth.extent.width, float(region.extent.height)/depth.extent.height,
         float(region.offset.x)/depth.extent.width, float(region.offset.y)/depth.extent.height,
         depth.direction, depth.curve.offset, depth.curve.factor, depth.curve.w_buffer ? 1.f : 0.f,
         float(quality), FadeStart, FadeEnd, float(region.extent.height) / region.extent.width,
         depth.ambient ? 1.f : 0.f, float(OOT3D::DirectionalShadow::TapCount(shadow_quality)),
         OOT3D::DepthMask::EdgeGuard, OOT3D::DepthMask::EdgeFade,
         depth.shadow_ray.step[0], depth.shadow_ray.step[1], depth.shadow_ray.step[2], depth.shadow_ray.step[3],
         depth.shadow_ray.viewport[0]/depth.extent.width, depth.shadow_ray.viewport[1]/depth.extent.height,
         depth.shadow_ray.viewport[2]/depth.extent.width, depth.shadow_ray.viewport[3]/depth.extent.height,
         OOT3D::DirectionalShadow::Reach, OOT3D::DirectionalShadow::FadeStart,
         OOT3D::DirectionalShadow::FadeEnd, OOT3D::DirectionalShadow::Strength,
         (*depth_bounds)[0],(*depth_bounds)[1],(*depth_bounds)[2],(*depth_bounds)[3]};
#ifdef ANDROID
    if (use_model && depth.ambient) {
        const auto a=Mask::TuningMaskSize(region.extent.width,region.extent.height,
            depth_mask_dimension_limit,true,tuning.ao_resolution,old_ao_edge,false,0,0);
        const auto b=Mask::TuningMaskSize(region.extent.width,region.extent.height,
            depth_mask_dimension_limit,false,0,0,true,tuning.shadow_resolution,old_shadow_edge);
        const auto ao_pipeline=Mask::SeparateAmbientResolution(a,b) && mask_size==b &&
            !failed_ambient_mask_sizes.contains(a) ?
            Pipeline(pass,Pass::Occlusion) : vk::Pipeline{};
        if (ao_pipeline) {
            // Prepare AO at its own resolution rather than taking its
            // neighborhood samples at every high-resolution shadow texel.
            if (!ambient_mask) ambient_mask=std::make_unique<MM3D::PromptLayer>(instance,scheduler,manager);
            if (!ambient_mask->CanBatch(a[0],a[1])) ambient_mask->NextFrame();
            try {
                if (ambient_mask->Begin(a[0],a[1], 1.f, false, true)) {
                    Draw(ao_pipeline,depth.view,{{0,0},{a[0],a[1]}},parameters,true);
                    ambient_mask->End();
                    separate_ambient=true;
                }
            } catch (const vk::SystemError& error) {
                const auto code=static_cast<vk::Result>(error.code().value());
                if (code!=vk::Result::eErrorOutOfDeviceMemory && code!=vk::Result::eErrorOutOfHostMemory)
                    throw;
                failed_ambient_mask_sizes.insert(a);
                ambient_mask.reset();
            }
            if (separate_ambient) parameters[12]=0.f;
        }
    }
#endif
    if (!begin(mask_size)) {
        if (mask_size == auto_size || !begin(auto_size)) return false;
        mask_size = auto_size;
    }
    const vk::Extent2D mask{mask_size[0],mask_size[1]};
#ifdef ANDROID
    if (use_model) {
        const auto& model=depth.model_shadow;
        static_assert(FadeStart==480.f && FadeEnd==1050.f && Mask::EdgeGuard==1.25f && Mask::EdgeFade==4.f);
        static_assert(OOT3D::LinkModelShadow::SceneRadius==320.f &&
                      OOT3D::LinkModelShadow::DistantSceneRadius==960.f);
        parameters[9]=model.world_adjust[0]; parameters[10]=model.world_adjust[1];
        parameters[14]=model.world_adjust[2]; parameters[13]=float(model.link_size);
        for (unsigned i=0;i<3;++i)
            std::copy((*model_rows)[i].begin(),(*model_rows)[i].end(),parameters.begin()+16+i*4);
        Draw(pipeline,depth.view,{{0,0},mask},parameters,true,{},&model.buffers);
    } else
#endif
        Draw(pipeline,depth.view,{{0,0},mask},parameters,true);
    occlusion_mask->End();
    completed_depth_mask_size = mask_size;
    // At very low mask resolutions one texel already spans a wide area:
    // do not close across such a large receiver footprint.
    resolve_shadow_cracks = shadows && std::min(mask_size[0],mask_size[1]) >= 240;
    scheduler.Record([](vk::CommandBuffer cmd) {
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eFragmentShader,
            vk::PipelineStageFlagBits::eEarlyFragmentTests | vk::PipelineStageFlagBits::eLateFragmentTests,
            {}, {}, {}, {});
    });
    return true;
}

#ifdef ANDROID
GrassBladeRenderer::Shadow SceneEffects::GrassShadow(const ModelShadow& model) const {
    if (!model || !model_shadow_stream) return {};
    const auto& buffers=model.buffers;
    return {{model_shadow_stream->Handle(),buffers.offset,buffers.bytes},
            {buffers.world_buffer,buffers.world_offset,buffers.world_bytes},model.world_adjust};
}
#endif

void SceneEffects::CompositeOcclusion(vk::RenderPass pass, vk::Rect2D region, float strength) {
    if (const auto pipe=Pipeline(pass,separate_ambient ? Pass::MultiplySplit : Pass::Multiply))
        Draw(pipe,occlusion_mask->View(),region,{1,1,0,0,strength,resolve_shadow_cracks ? 1.f : 0.f},
             false,separate_ambient ? ambient_mask->View() : vk::ImageView{});
}

void SceneEffects::Composite(vk::RenderPass pass, vk::Rect2D region, Options options) {
    // RGB-only writes retain the game's destination alpha for subsequent draws.
    if (options.fxaa && options.bloom > 0) {
        if (const auto pipe = Pipeline(pass, Pass::Combined)) {
            Draw(pipe, filtered.View(), region, {1,1,0,0,options.bloom}, false, glow.View());
            return;
        }
    }
    if (options.fxaa) {
        if (const auto pipe = Pipeline(pass, Pass::Copy)) Draw(pipe,filtered.View(),region,{1,1,0,0,1});
    }
    if (options.bloom > 0) {
        if (const auto pipe = Pipeline(pass, Pass::Composite)) Draw(pipe,glow.View(),region,{1,1,0,0,options.bloom});
    }
}
}
