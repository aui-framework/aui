uniform {
  vec4 color
  2D albedo
  2D coverage
  float coverageRow
}

inter {
  vec2 uv
}

output {
  [0] vec4 albedo
}

entry {
    vec4 s = uniform.albedo[inter.uv]
    vec2 uv = vec2((s.x * 255.0 + 0.5) / 256.0, uniform.coverageRow)
    vec4 mask = uniform.coverage[uv]
    output.albedo = uniform.color * vec4(1, 1, 1, mask.x)
}
