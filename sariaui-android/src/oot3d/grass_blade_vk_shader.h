// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace OOT3D::GrassBlades {

// One static indexed topology for two crossed, tapered ribbons. Instanced
// attributes: one 32-byte record per root. No geometry shaders or compute.
inline constexpr unsigned short Topology[] = {
    0,1,2, 1,3,2, 2,3,4, 5,6,7, 6,8,7, 7,8,9,
};
// The low six bits of a port vertex select a corner. A root still consumes
// just two vec4 records, irrespective of the number of samples on its leaves.
struct PortTopology {
    static constexpr unsigned blockRoots=1024, vertexStride=64;
    static constexpr unsigned ribbonIndices=sizeof(Topology)/sizeof(*Topology);
    static constexpr unsigned cardStart=blockRoots*ribbonIndices;
    static constexpr unsigned short distantCorners[]={10,11,14};
    static constexpr unsigned distantStart=cardStart+blockRoots*6;
    static constexpr unsigned detailedStart=distantStart+blockRoots*3;
    static constexpr unsigned primary=12, companion=6;
    static constexpr unsigned detailedIndices=6*(primary+companion)-6;
    static constexpr unsigned mediumStart=detailedStart+blockRoots*detailedIndices;
    static constexpr unsigned mediumIndices=3*(primary+companion)-6;
    static_assert(primary%2==0 && companion%2==0);
    static constexpr unsigned indexBytes=(mediumStart+blockRoots*mediumIndices)*sizeof(unsigned short);
    static_assert(blockRoots*vertexStride<=65536 && 16+2*(primary+companion)+2<=vertexStride);
    static void writeIndices(unsigned char* dst){
        auto* out=reinterpret_cast<unsigned short*>(dst);
        auto repeat=[&](const unsigned short* corners,unsigned count){
            for(unsigned i=0;i<blockRoots;i++)
                for(unsigned j=0;j<count;j++)
                    *out++=static_cast<unsigned short>(vertexStride*i+(corners[j]==9?4:corners[j]));
        };
        repeat(Topology,ribbonIndices);
        repeat(Topology,6);
        repeat(distantCorners,3);
        // Pairs along each edge, ending at one pointed vertex per leaf.
        // Keep both tips independent so they can have different curvature.
        // At intermediate distances sample the same curves at every other
        // joint. Both tips, the wind inputs and the blade bases stay fixed.
        for(unsigned step=1;step<=2;step++)for(unsigned i=0;i<blockRoots;i++){
            auto leaf=[&](unsigned start,unsigned steps){
                for(unsigned j=0;j<steps;j+=step){
                    unsigned short v=static_cast<unsigned short>(i*vertexStride+start+2*j);
                    unsigned short next=v+2*step;
                    *out++=v;*out++=v+1;*out++=next;
                    if(j+step==steps)break;
                    *out++=v+1;*out++=next+1;*out++=next;
                }
            };
            leaf(16,primary);
            leaf(16+2*primary+1,companion);
        }
    }
};
inline constexpr auto VertexShader = R"(#version 450
#ifdef SARIA_PORT
layout(constant_id=0) const bool grass_card=false;
layout(std430,set=0,binding=0) readonly buffer RootBuffer { vec4 root_data[]; };
#else
layout(location=0) in vec4 root_height;
layout(location=1) in vec4 width_angle_phase_shade;
#endif
layout(location=0) out vec2 blade_surface;
layout(location=1) out vec2 card_uv;
layout(location=2) flat out vec4 card_params;
layout(location=3) out vec3 world_position;
layout(push_constant) uniform BladePush {
    mat4 world_to_pica_clip;
    vec4 anchor_time; // xyz replay Link offset in light space, w wind time
    vec4 clip_scale; // xy clip correction
    vec4 guest_depth; // x=scale y=offset z=W-buffer flag, w=ambient strength
    vec4 fog_color_mode; // RGB, mode 0=off, 1=normal, 2=flipped
} p;
void main() {
#ifdef SARIA_PORT
    // Low six bits address a corner, high bits select a packed 32-byte root.
    int corner_index = gl_VertexIndex & 63;
    int at = int(p.anchor_time.x) + 2 * (gl_VertexIndex >> 6);
    vec4 root_height = root_data[at];
    vec4 width_angle_phase_shade = root_data[at + 1];
#else
    int corner_index = gl_VertexIndex;
#endif
    card_uv=vec2(0.0);
    card_params=vec4(-1.0,0.0,0.0,0.0);
    vec3 root = root_height.xyz;
    world_position = root;
    // Preserve root height across tracking shots. Change topology
    // through the ribbon blend below, independent of camera proximity.
    #ifndef SARIA_PORT
    // Native and replay share one batch. Reject roots behind this pass's eye
    // even if they were admitted for a different camera in the replay interval.
    if (!((p.world_to_pica_clip * vec4(root, 1.0)).w > 0.0)) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        blade_surface = vec2(0.0);
        return;
    }
    #endif
#ifdef SARIA_PORT
    if (grass_card) {
#else
    if (width_angle_phase_shade.x < 0.0) {
#endif
        // Vertices 0..3 form one upright, camera-facing card. The remaining
        // indices form degenerate triangles in the shared indexed draw.
        int corner = min(corner_index,3);
        int span = int(width_angle_phase_shade.w);
        int extent = (corner & 1) == 0 ? (span & 4095) : (span >> 12);
        card_uv = vec2(float(extent)/2047.5-1.0, corner >= 2 ? 1.0 : 0.0);
        card_params = vec4(width_angle_phase_shade.yzw,-width_angle_phase_shade.x);
        // This orientation belongs to the captured world strip. Replays
        // reproject its actual supported roots and cannot rotate it off a cliff.
        int plane = int(root_height.w);
        float minor = float((plane & 1023)-512)/511.0;
        float major = (plane & 1024) == 0 ? 1.0 : -1.0;
        vec2 right = normalize((plane & 2048) == 0 ? vec2(major,minor) : vec2(minor,major));
        float gradient = float((plane >> 12)-2048)/2047.0;
#ifdef MM3D_RENDERER
        float height = 22.0*p.clip_scale.w;
#else
        const float height = 22.0;
#endif
        // The billboard follows the same world-space wind as the near ribbons.
        const vec2 wind_dir = vec2(0.8,0.6);
        float rolling = sin(p.anchor_time.w*1.7-dot(root.xz,wind_dir)*0.028);
        float flutter = sin(p.anchor_time.w*3.1+width_angle_phase_shade.z);
        float gust = 0.12*rolling+0.045*flutter;
#ifdef SARIA_PORT
        gust *= p.guest_depth.z;
#endif
        float bend = (0.15+gust)*dot(right,wind_dir)*height*card_uv.y;
        float lift = height*card_uv.y + gradient*card_uv.x*(-width_angle_phase_shade.x);
        vec2 xz = root.xz + right * (card_uv.x * -width_angle_phase_shade.x + bend);
        world_position = vec3(xz.x,root.y+lift,xz.y);
        vec4 clip = p.world_to_pica_clip * vec4(world_position,1.0);
        gl_Position = vec4(clip.xy*p.clip_scale.xy,-clip.z,clip.w);
        blade_surface=vec2(0.0);
        return;
    }
    int vertex = corner_index % 5;
    float t = vertex < 2 ? 0.0 : (vertex < 4 ? 0.52 : 1.0);
    float side = vertex == 4 ? 0.0 : (vertex % 2 == 1 ? 1.0 : -1.0);
#ifdef SARIA_PORT
    // Move both ribbons onto the same vertical plane before dropping
    // either face. Use the actual replay camera even on cached batches.
    float height = root_height.w;
#ifdef MM3D_RENDERER
    height *= p.clip_scale.w;
    // A tracking camera can cross a root. Thin the silhouette at the
    // lens without changing either endpoint or the wind trajectory.
    float lens_depth = (p.world_to_pica_clip * vec4(root,1.0)).w;
    width_angle_phase_shade.x *= smoothstep(120.,208.,lens_depth);
#endif
    vec2 right = p.anchor_time.yz;
    vec2 lateral;
    vec2 wind_dir = vec2(0.8, 0.6);
    if (corner_index>=16) {
        // Two independently rooted leaf surfaces. Coordinates along the
        // centreline are (outward travel, elevation), in blade lengths.
        bool main_leaf = corner_index < 41;
        int joint = corner_index - (main_leaf ? 16 : 41);
        t = float(joint >> 1) * (main_leaf ? 1.0/12.0 : 1.0/6.0);
        side = (joint & 1)==0 ? -1.0 : 1.0;
        float depth = (p.world_to_pica_clip * vec4(root,1.0)).w;
        float weight = 1.0-smoothstep(6.0,12.0,depth/height);
        float phase = width_angle_phase_shade.z;
        vec2 axis = vec2(cos(width_angle_phase_shade.y),sin(width_angle_phase_shade.y));
        vec2 across = main_leaf ? axis : vec2(-axis.y,axis.x);
        vec2 outward = vec2(-across.y,across.x);
        // Stable shape, angle and handedness for every replay of this root.
        vec3 seed = fract(vec3(phase,phase+axis.x,phase-axis.y)*vec3(2.351,3.791,1.733));
        outward *= seed.y<0.5 ? -1.0 : 1.0;
        float curl = main_leaf ? smoothstep(0.45,0.82,seed.x) : 0.0;
        float reach = main_leaf ? 0.18+0.28*seed.z : 0.30+0.25*seed.y;
        float length_ratio = main_leaf ? 0.98+0.13*seed.y : 0.51+0.32*seed.x;
        vec2 shoulder = mix(vec2(reach*0.45,0.83),vec2(0.75,1.46),curl);
        vec2 tip = mix(vec2(reach,0.97-0.21*seed.z),vec2(0.58+0.18*seed.z,0.06+0.12*seed.y),curl);
        float u = 1.0-t;
        vec2 centre = t*(3.0*u*u*vec2(0.012,0.51)+t*(3.0*u*shoulder+t*tip));
        centre *= length_ratio;
        // Wind carries the arch. Both the root and the downturned tip
        // stay close to the soil instead of sliding by a full blade length.
        float rolling = sin(p.anchor_time.w*1.7-dot(root.xz,wind_dir)*0.028);
        float flutter = sin(p.anchor_time.w*3.1+phase);
        float wind = (rolling*0.12+flutter*0.045)*p.guest_depth.z;
        float width = width_angle_phase_shade.x;
        float taper = (main_leaf?0.77:0.60)*(1.0-t*t)*(0.94+0.12*seed.z);
        float twist = (seed.z-0.5)*t*1.35;
        vec2 edge = across*(1.0-0.5*twist*twist)+outward*twist;
        vec2 close = outward*centre.x*height+edge*side*width*taper;
        close += wind_dir*height*(wind+0.045)*centre.y*centre.y;
        // Converge exactly onto the two projected triangles before switching
        // to the existing distant geometry. Cards never enter this branch.
        vec2 far_edge = right*dot(across,right)*side*width*u;
        vec2 far = far_edge+wind_dir*height*(wind+0.15)*t;
        lateral=mix(far,close,weight);
        float lift=height*mix(t,centre.y,weight);
        world_position=root+vec3(lateral.x,lift,lateral.y);
        vec4 clip=p.world_to_pica_clip*vec4(world_position,1.0);
        gl_Position=vec4(clip.xy*p.clip_scale.xy,-clip.z,clip.w);
        blade_surface=vec2(mix(t,centre.y,weight),width_angle_phase_shade.w);
        card_uv=vec2(side*u,weight);
        card_params=vec4(main_leaf?1.0:0.0,seed.z,curl,seed.y);
        return;
    }
    lateral = vec2(0.0);
    float curve = t;
    if (vertex != 4) {
        vec2 axis = vec2(cos(width_angle_phase_shade.y),sin(width_angle_phase_shade.y));
        vec2 other = vec2(-axis.y,axis.x);
        if (corner_index >= 10) {
            float extent = max(abs(dot(axis,right)),abs(dot(other,right)));
            lateral = side * width_angle_phase_shade.x * extent * right;
        } else {
            float depth = (p.world_to_pica_clip * vec4(root,1.0)).w;
            float blend = smoothstep(7.0*height,13.0*height,depth);
            vec2 tangent = corner_index >= 5 ? other : axis;
            tangent = mix(tangent,right*dot(tangent,right),blend);
            curve = mix(t*t,t,blend);
            lateral = side * tangent * width_angle_phase_shade.x * (1.0 - t * mix(0.92,1.0,blend));
        }
    }
    float bend = 0.0;
    if (vertex >= 2) {
        float rolling = sin(p.anchor_time.w * 1.7 - dot(root.xz,wind_dir) * 0.028);
        float flutter = sin(p.anchor_time.w * 3.1 + width_angle_phase_shade.z);
        bend = (0.15 + (rolling * 0.12 + flutter * 0.045)*p.guest_depth.z) * height * curve;
    }
#else
    float theta = width_angle_phase_shade.y + (corner_index >= 5 ? 1.5707963 : 0.0);
    vec2 tangent = vec2(cos(theta), sin(theta));
    float height = root_height.w;
    vec2 wind_dir = vec2(0.8, 0.6);
    float rolling = sin(p.anchor_time.w * 1.7 - dot(root.xz, wind_dir) * 0.028);
    float flutter = sin(p.anchor_time.w * 3.1 + width_angle_phase_shade.z);
    float bend = (0.15 + rolling * 0.12 + flutter * 0.045) * height * t * t;
    vec2 lateral = side * tangent * width_angle_phase_shade.x * (1.0 - t * 0.92);
#endif
    vec2 xz = root.xz + lateral + wind_dir * bend;
    world_position = vec3(xz.x,root.y+height*t,xz.y);
    vec4 clip = p.world_to_pica_clip * vec4(world_position,1.0);
    gl_Position = vec4(clip.xy * p.clip_scale.xy, -clip.z, clip.w);
    blade_surface = vec2(t,width_angle_phase_shade.w);
}
)";
inline constexpr auto FragmentShader = R"(#version 450
layout(location=0) in vec2 blade_surface;
layout(location=1) in vec2 card_uv;
layout(location=2) flat in vec4 card_params;
#ifdef GRASS_SHADOW
layout(location=3) in vec3 world_position;
#endif
layout(location=0) out vec4 color;
layout(push_constant) uniform BladePush {
    mat4 world_to_pica_clip;
    vec4 anchor_time; // xyz replay Link offset in light space, w wind time
    vec4 clip_scale;
    vec4 guest_depth;
    vec4 fog_color_mode;
} p;
#ifdef SARIA_PORT
layout(constant_id=0) const bool grass_card=false;
layout(std430,set=0,binding=0) readonly buffer Data {uint words[];};
#else
layout(std140,set=0,binding=0) uniform GuestFog {
    vec4 entries[128]; // Stock value and slope in R and G.
} fog;
#endif
#ifdef GRASS_SHADOW
// Same light-space maps, occupied bounds, depth bias and cascade fade as the
// world. Compare each visible leaf fragment at its wind-deformed 3D position.
layout(set=0,binding=1,std430) readonly buffer LinkCaster { float top[]; };
layout(set=0,binding=2,std430) readonly buffer WorldCaster { float scenery[]; };

float grass_tap(ivec2 texel,ivec2 origin,ivec2 extent,int offset,float height,int tier) {
    ivec2 at=texel-origin;
    if (any(lessThan(at,ivec2(0))) || any(greaterThanEqual(at,extent))) return 0.0;
    int idx=offset+at.y*extent.x+at.x;
    if (tier==0) {
        float delta=top[idx]-height;
        return smoothstep(0.7,1.5,delta)*(1.0-smoothstep(42.0,60.0,delta));
    }
    float delta=scenery[idx]-height;
    return tier==1 ? smoothstep(2.0,4.0,delta) : smoothstep(4.0,8.0,delta);
}

float grass_cascade(vec3 light_point,int tier,int size,float diameter) {
    if (size<=0) return 0.0;
    vec2 uv=light_point.xy/diameter+0.5;
    if (any(lessThanEqual(uv,vec2(0))) || any(greaterThanEqual(uv,vec2(1)))) return 0.0;
    vec2 pos=uv*float(size)-0.5;
    ivec2 origin=ivec2(0), extent=ivec2(size);
    int offset=0;
    if (tier==0) {
        origin=ivec2(top[16],top[17]);
        extent=ivec2(top[18],top[19]);
        if (any(lessThan(pos,vec2(origin)-1.0)) ||
            any(greaterThan(pos,vec2(origin+extent)))) return 0.0;
        offset=30;
    } else {
        int box=tier==1 ? 4 : 12;
        if (any(lessThan(pos,vec2(top[box],top[box+1]))) ||
            any(greaterThan(pos,vec2(top[box+2],top[box+3])))) return 0.0;
        if (tier==2) offset=int(top[3])*int(top[3]);
    }
    ivec2 a=ivec2(floor(pos));
    vec2 f=fract(pos);
    float h=light_point.z;
    return mix(mix(grass_tap(a,origin,extent,offset,h,tier),
                   grass_tap(a+ivec2(1,0),origin,extent,offset,h,tier),f.x),
               mix(grass_tap(a+ivec2(0,1),origin,extent,offset,h,tier),
                   grass_tap(a+ivec2(1,1),origin,extent,offset,h,tier),f.x),f.y);
}

float grass_shadow(vec3 world) {
    vec3 delta=world-vec3(top[24],top[25],top[26]);
    vec3 native=vec3(delta.xz-delta.y*vec2(top[27],top[28]),delta.y);
    float reach=max(max(abs(native.x),abs(native.y)),abs(native.z));
    float link=0.0;
    vec3 character=native-p.anchor_time.xyz;
    if (top[29]>0.0 && all(lessThan(abs(character.xy),vec2(40.0))))
        link=0.42*grass_cascade(character,0,int(top[29]),80.0);
    if (reach>=820.0 || link>=0.34) return link;
    float near_weight=top[3]>0.0 ? 1.0-smoothstep(140.0,250.0,reach) : 0.0;
    float near_shadow=0.0,far_shadow=0.0;
    if (near_weight>0.0)
        near_shadow=grass_cascade(native+vec3(top[0],top[1],top[2]),1,int(top[3]),640.0);
    if (near_weight<1.0 && top[11]>0.0)
        far_shadow=grass_cascade(native+vec3(top[8],top[9],top[10]),2,int(top[11]),1920.0)
                   *(1.0-smoothstep(560.0,820.0,reach));
    return max(link,0.34*mix(far_shadow,near_shadow,near_weight));
}
#endif
// Two staggered rows of ribbons share one billboard. Sample just the leaf
// in the current lane of each row. All variation is fixed to the card.
bool card_leaf(vec2 uv,float lanes,float seed,float coverage,float half_width,out vec2 surface) {
    float spread = (uv.x+1.0)*0.5*lanes;
    float lane = floor(spread);
    float h = fract((lane+1.0)*0.75487767+seed);
    float shape = fract(h*7.39+seed*3.17);
    float height = shape<0.86 ? 4.5+9.0*shape : 12.24+9.76*((shape-0.86)/0.14);
    float along = uv.y*(22.0/height);
    float shade = fract(h*13.61+0.31);
    float half_lane = lanes/(2.0*half_width);
    // Match the physical base width and taper of a crossed near ribbon,
    // with small placement and lean differences between adjacent leaves.
    float width = (0.65+0.70*fract(h*9.17))*half_lane*(1.0-0.92*min(1.0,along));
    float lean = (shade-0.5)*0.25*min(1.0,along*along);
    float center = 0.38+0.24*h+lean;
    float footprint = min(0.12,fwidth(spread)*0.20);
    float rank = fract(h*19.37+seed*0.61);
    surface = vec2(along,shade);
    return rank<coverage && along<1.0 && abs(fract(spread)-center)<width+footprint;
}
void main() {
    vec2 surface=blade_surface;
#ifdef SARIA_PORT
    if (grass_card) {
#else
    if (card_params.x >= 0.0) {
#endif
        const float lanes = 17.0;
        vec2 front,back;
        bool front_leaf=card_leaf(card_uv,lanes,card_params.y,card_params.x,card_params.w,front);
        bool back_leaf=card_leaf(card_uv,lanes+2.0,card_params.y+0.431,card_params.x,card_params.w,back);
        if (!front_leaf && !back_leaf) discard;
        surface=front_leaf ? front : back;
    }
#ifdef SARIA_PORT
    // The standalone pipeline always uses native clip depth. Leave the depth
    // output implicit so the hardware can reject occluded fragments early.
    float depth = gl_FragCoord.z;
#else
    float depth = -gl_FragCoord.z * p.guest_depth.x + p.guest_depth.y;
    if (p.guest_depth.z > 0.5) depth /= gl_FragCoord.w;
    gl_FragDepth = clamp(depth, 0.0, 1.0);
#endif
    float t=surface.x;
    vec3 root_tint=mix(vec3(0.16,0.26,0.055),vec3(0.25,0.36,0.085),surface.y);
    vec3 tip_tint=mix(vec3(0.28,0.42,0.095),vec3(0.38,0.48,0.12),surface.y);
    // Local root contact is independent of the background scene's AO.
    float contact=0.32*clamp(p.guest_depth.w,0.0,2.0)*(1.0-smoothstep(0.0,0.50,t));
#ifdef SARIA_PORT
    contact *= smoothstep(1.0/380.0,1.0/230.0,gl_FragCoord.w);
#endif
    root_tint *= 1.0-contact;
    vec3 rgb=mix(root_tint,tip_tint,t);
#ifdef SARIA_PORT
    if (!grass_card && card_uv.y>0.0) {
        // A soft ridge down the lamina and lighter margins. The curved
        // portion darkens again where the tip returns to the ground.
        float cross_width = card_uv.x;
        float rib = 1.0-smoothstep(0.0,0.19,abs(cross_width));
        float face = (card_params.w-0.5)*cross_width;
        float light = smoothstep(0.05,0.93,t);
        vec3 base = mix(vec3(0.104,0.207,0.050),vec3(0.180,0.303,0.076),surface.y);
        vec3 high = mix(vec3(0.248,0.443,0.150),vec3(0.480,0.583,0.146),card_params.y);
        vec3 leaf = mix(base*(1.0-contact),high,light);
        leaf *= 0.94+0.08*card_params.x+0.19*face+0.10*rib+0.12*cross_width*cross_width;
        rgb=mix(rgb,leaf,card_uv.y);
    }
#endif
#ifdef MM3D_RENDERER
    rgb*=p.fog_color_mode.rgb;
#endif
#ifdef GRASS_SHADOW
    rgb *= 1.0-grass_shadow(world_position);
#endif
    if (p.fog_color_mode.a > 0.5) {
        float index = (p.fog_color_mode.a > 1.5 ? 1.0 - depth : depth) * 128.0;
        float entry = clamp(floor(index), 0.0, 127.0);
#ifdef SARIA_PORT
        uint raw=words[uint(p.clip_scale.z)+2u+uint(entry)];
        vec2 sample_value=vec2(float((raw>>13)&2047u),float(bitfieldExtract(int(raw),0,13)))/2047.;
#else
        vec2 sample_value = fog.entries[int(entry)].rg;
#endif
        float amount = clamp(sample_value.x + sample_value.y * (index - entry), 0.0, 1.0);
#ifdef MM3D_RENDERER
        // Keep the vertex tint separate from the fog colour.
        rgb = mix(unpackUnorm4x8(words[uint(p.clip_scale.z)]).rgb, rgb, amount);
#else
        rgb = mix(p.fog_color_mode.rgb, rgb, amount);
#endif
    }
#ifdef SARIA_PORT
    // Mark every grass pixel for the foliage lighting path, independently
    // of topology. The final scaling pass outputs opaque RGB.
    color = vec4(rgb, p.guest_depth.y>0.5 ? 1.0/255.0 : 1.0);
#else
    color = vec4(rgb, 1.0);
#endif
}
)";

} // namespace OOT3D::GrassBlades
