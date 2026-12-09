#version 450

#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec4 outColor;

struct Vertex {
    vec3 position;
    float uv_x;
    vec3 normal;
    float uv_y;
    vec4 color;
};

layout(buffer_reference, std430) readonly buffer VertexBuffer {
    Vertex vertices[];
};

layout(push_constant, std430) uniform Constants {
    mat4 clipFromLocal;
    vec4 tint;
    vec4 uvTransform;
    VertexBuffer vertexBuffer;
} constants;

const vec2 corners[6] = vec2[](
    vec2(0.0, 0.0),
    vec2(1.0, 0.0),
    vec2(1.0, 1.0),
    vec2(0.0, 0.0),
    vec2(1.0, 1.0),
    vec2(0.0, 1.0)
);

void main() {
    vec3 position;
    vec2 localUV;
    vec4 color = vec4(1.0);

    if (uint64_t(constants.vertexBuffer) == uint64_t(0)) {
        localUV = corners[gl_VertexIndex];
        position = vec3(localUV, 0.0);
    } else {
        Vertex vertex = constants.vertexBuffer.vertices[gl_VertexIndex];
        position = vertex.position;
        localUV = vec2(vertex.uv_x, vertex.uv_y);
        color = vertex.color;
    }

    gl_Position = constants.clipFromLocal * vec4(position, 1.0);
    outUV = constants.uvTransform.xy + localUV * constants.uvTransform.zw;
    outColor = color * constants.tint;
}
