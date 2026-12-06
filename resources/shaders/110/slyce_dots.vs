#version 110
// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
// Full-screen quad for the Slyce dot-grid viewport background.

attribute vec3 v_position;
attribute vec2 v_tex_coord;

varying vec2 tex_coord;

void main()
{
    tex_coord = v_tex_coord;
    gl_Position = vec4(v_position, 1.0);
}
