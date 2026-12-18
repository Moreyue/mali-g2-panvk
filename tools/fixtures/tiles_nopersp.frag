#version 450
// The texel when the noperspective varying is this pixel's position (tiles_nopersp.vert), its inverse when not.
layout(binding = 2) uniform sampler2D tex;
layout(location = 0) noperspective in vec2 at;
layout(location = 1) in float plain;
layout(location = 0) out vec4 color;
void main() {
   vec4 t = texelFetch(tex, ivec2(gl_FragCoord.xy), 0);
   vec2 e = abs(at * vec2(textureSize(tex, 0)) - gl_FragCoord.xy);
   color = max(e.x, e.y) < 0.25 && abs(plain - 1.0) < 0.01 ? t : 1.0 - t;
}
