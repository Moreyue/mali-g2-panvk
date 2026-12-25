#version 450
#extension GL_EXT_control_flow_attributes : require
#ifndef CASE
#define CASE 0
#endif
layout(set = 0, binding = 0) uniform sampler2D tex;
layout(set = 0, binding = 1) uniform sampler2D other;
layout(location = 0) out vec4 color;

void main()
{
    vec2 p = gl_FragCoord.xy;
    vec2 uv = fract(p * vec2(0.08984375, 0.19140625));
    bool inside = uv.x > 0.25;
    float a = 0.0;
    [[dont_flatten]] if (inside)
        a = textureLod(tex, uv, 0.0).g;

    float b = 0.75;
    [[dont_flatten]] if (uv.y < 0.75) {
        b = CASE == 1 ? 0.5 : 0.0;
        [[dont_flatten]] if (CASE == 2 ? uv.y > 0.25 : inside) {
#if CASE == 3
            b = textureLod(tex, uv.yx, 0.0).g;
#elif CASE == 4
            b = textureLod(tex, uv, 0.0).r;
#elif CASE == 5
            b = textureLod(other, uv, 0.0).g;
#else
            b = textureLod(tex, uv, 0.0).g;
#endif
        }
    }
    color = vec4(a, b, uv);
}
