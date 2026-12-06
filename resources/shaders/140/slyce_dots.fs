#version 140
// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
// Slyce viewport background: a flat base colour with a screen-space grid of round dots.
// Sizes are physical pixels (gl_FragCoord), so the caller scales them for DPI.

uniform vec4  base_color;
uniform vec4  dot_color;
uniform float pitch;      // distance between dots
uniform float radius;     // dot radius
uniform vec2  offset;     // shifts the grid, e.g. for the screen shake

in vec2 tex_coord;
out vec4 out_color;

void main()
{
    vec2 cell = mod(gl_FragCoord.xy - offset, pitch) - 0.5 * pitch;
    float d = length(cell);
    // One pixel of anti-aliasing around the dot edge.
    float a = dot_color.a * (1.0 - smoothstep(radius - 0.5, radius + 0.5, d));
    out_color = vec4(mix(base_color.rgb, dot_color.rgb, a), 1.0);
}
