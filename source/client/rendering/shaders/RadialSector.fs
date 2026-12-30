R"(
#version 120
varying vec3 vertexPosition;

uniform float extent;
uniform float innerRadius;
uniform float outerRadius;
uniform float sectorAngle;
uniform float sectorHalfAngle;
uniform float gap;
uniform float softness;
uniform vec4 innerColor;
uniform vec4 outerColor;

void main()
{
    vec2 point = vertexPosition.xy * extent;
    float dist = length(point);
    float edge = max(innerRadius - dist, dist - outerRadius);
    if (sectorHalfAngle < 3.14) {
        float angle = atan(point.x, point.y) - sectorAngle;
        angle = abs(mod(angle + 3.14159265, 6.28318531) - 3.14159265);
        float delta = angle - sectorHalfAngle;
        float side = abs(delta) < 1.57079633 ? dist * sin(delta) : sign(delta) * dist;
        edge = max(edge, side + gap * 0.5);
    }
    float coverage = 1.0 - smoothstep(-softness, softness, edge);
    float ramp = clamp((dist - innerRadius) / max(outerRadius - innerRadius, 0.0001), 0.0, 1.0);
    vec4 color = mix(innerColor, outerColor, ramp);
    gl_FragColor = vec4(color.rgb, color.a * coverage);
}
)"
