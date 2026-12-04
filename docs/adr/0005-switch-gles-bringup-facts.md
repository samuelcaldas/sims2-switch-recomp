# ADR 0005 — Switch GLES bring-up facts

Status: **spike, not playable**. All Ryujinx observations are **EMULATOR-ONLY**.

| Mark | Observation |
| --- | --- |
| **VERIFIED** | devkitA64 compiles and links the native GLES backend, D3D9 front end, real COM plumbing and patched MojoShader into the standalone Switch probe. |
| **VERIFIED** | The host pixel check accepts exact RGBA samples, produces checksum `bfa8ac8e`, and rejects a one-byte mismatch. |
| **VERIFIED** | The first shared-renderer attempt failed at `eglChooseConfig` with the combined window and pbuffer request. The window-only config ran with inline program linking. |
| **VERIFIED** | The D3D9 COM path created a device, locked and filled a vertex buffer and a BC1 texture, drew a fixed-function quad, and successfully swapped the EGL window. The probe read the D3D9 render target through the GLES backend's `glReadPixels` path after present. |
| **VERIFIED** | BC1, BC2, BC3 and ASTC 4×4 uploads and D16, D24, D24S8 and D32F texture storage allocations returned `GL_NO_ERROR`. The quad sampled BC1 directly. |
| **INFERRED** | Format allocations suggest these texture types are available for more tests. Sampling the other compressed formats and depth rendering require separate evidence. |
| **UNVERIFIED** | Real Switch hardware and firmware, gameplay, performance, compatibility, threaded rendering, game integration, and shader coverage beyond this fixed-function case. Programmable D3D9-to-GLSLES3 translation was linked and requires a separate runtime fixture. |

## Acceptance runs

All three sequential runs used the rebuilt NRO and pinned Dockerised Ryujinx with a 120-second timeout.

| Run | Scope | Runner exit | Guest frame marker |
| --- | --- | --- | --- |
| 1 | **EMULATOR-ONLY** | 0 | `SIMS2_SWITCH_GLES_FRAME_OK bfa8ac8e` |
| 2 | **EMULATOR-ONLY** | 0 | `SIMS2_SWITCH_GLES_FRAME_OK bfa8ac8e` |
| 3 | **EMULATOR-ONLY** | 0 | `SIMS2_SWITCH_GLES_FRAME_OK bfa8ac8e` |

All three runs reported the following **EMULATOR-ONLY** guest values and pixel samples in the
64×64 D3D9 target. The extension list matched across runs. The emulator host's renderer logged
llvmpipe separately.

```text
GL_VERSION OpenGL ES 3.2 Mesa 20.1.0-rc3
GL_RENDERER NV120
pixel 8,8 = 32,64,128,255
pixel 24,32 = 255,0,0,255
pixel 40,32 = 0,255,0,255
```

<details>
<summary>GL_EXTENSIONS (134 guest entries, EMULATOR-ONLY)</summary>

```text
GL_AMD_performance_monitor GL_ANDROID_extension_pack_es31a GL_ANGLE_texture_compression_dxt3
GL_ANGLE_texture_compression_dxt5 GL_APPLE_texture_max_level GL_EXT_EGL_image_storage
GL_EXT_base_instance GL_EXT_blend_func_extended GL_EXT_blend_minmax GL_EXT_buffer_storage
GL_EXT_clip_control GL_EXT_clip_cull_distance GL_EXT_color_buffer_float
GL_EXT_compressed_ETC1_RGB8_sub_texture GL_EXT_copy_image GL_EXT_demote_to_helper_invocation
GL_EXT_depth_clamp GL_EXT_discard_framebuffer GL_EXT_disjoint_timer_query GL_EXT_draw_buffers
GL_EXT_draw_buffers_indexed GL_EXT_draw_elements_base_vertex GL_EXT_draw_instanced
GL_EXT_float_blend GL_EXT_frag_depth GL_EXT_geometry_point_size GL_EXT_geometry_shader
GL_EXT_gpu_shader5 GL_EXT_map_buffer_range GL_EXT_multi_draw_arrays
GL_EXT_occlusion_query_boolean GL_EXT_polygon_offset_clamp GL_EXT_primitive_bounding_box
GL_EXT_read_format_bgra GL_EXT_render_snorm GL_EXT_robustness GL_EXT_sRGB_write_control
GL_EXT_separate_shader_objects GL_EXT_shader_implicit_conversions GL_EXT_shader_integer_mix
GL_EXT_shader_io_blocks GL_EXT_tessellation_point_size GL_EXT_tessellation_shader
GL_EXT_texture_border_clamp GL_EXT_texture_buffer GL_EXT_texture_compression_bptc
GL_EXT_texture_compression_dxt1 GL_EXT_texture_compression_rgtc GL_EXT_texture_compression_s3tc
GL_EXT_texture_compression_s3tc_srgb GL_EXT_texture_cube_map_array
GL_EXT_texture_filter_anisotropic GL_EXT_texture_format_BGRA8888 GL_EXT_texture_norm16
GL_EXT_texture_query_lod GL_EXT_texture_rg GL_EXT_texture_sRGB_decode GL_EXT_texture_shadow_lod
GL_EXT_texture_type_2_10_10_10_REV GL_EXT_texture_view GL_EXT_unpack_subimage
GL_EXT_window_rectangles GL_KHR_blend_equation_advanced GL_KHR_context_flush_control
GL_KHR_debug GL_KHR_no_error GL_KHR_parallel_shader_compile GL_KHR_robust_buffer_access_behavior
GL_KHR_robustness GL_KHR_texture_compression_astc_ldr GL_KHR_texture_compression_astc_sliced_3d
GL_MESA_framebuffer_flip_y GL_MESA_shader_integer_functions GL_NV_conditional_render
GL_NV_conservative_raster GL_NV_conservative_raster_dilate GL_NV_draw_buffers
GL_NV_fbo_color_attachments GL_NV_image_formats GL_NV_pixel_buffer_object GL_NV_read_buffer
GL_NV_read_depth GL_NV_read_depth_stencil GL_NV_read_stencil GL_NV_sample_locations
GL_NV_viewport_array2 GL_NV_viewport_swizzle GL_OES_EGL_image GL_OES_EGL_image_external
GL_OES_EGL_image_external_essl3 GL_OES_EGL_sync GL_OES_compressed_ETC1_RGB8_texture
GL_OES_copy_image GL_OES_depth24 GL_OES_depth_texture GL_OES_depth_texture_cube_map
GL_OES_draw_buffers_indexed GL_OES_draw_elements_base_vertex GL_OES_element_index_uint
GL_OES_fbo_render_mipmap GL_OES_geometry_point_size GL_OES_geometry_shader
GL_OES_get_program_binary GL_OES_gpu_shader5 GL_OES_mapbuffer GL_OES_packed_depth_stencil
GL_OES_primitive_bounding_box GL_OES_required_internalformat GL_OES_rgb8_rgba8
GL_OES_sample_shading GL_OES_sample_variables GL_OES_shader_image_atomic GL_OES_shader_io_blocks
GL_OES_shader_multisample_interpolation GL_OES_standard_derivatives GL_OES_stencil8
GL_OES_surfaceless_context GL_OES_tessellation_point_size GL_OES_tessellation_shader
GL_OES_texture_3D GL_OES_texture_border_clamp GL_OES_texture_buffer
GL_OES_texture_cube_map_array GL_OES_texture_float GL_OES_texture_float_linear
GL_OES_texture_half_float GL_OES_texture_half_float_linear GL_OES_texture_npot
GL_OES_texture_stencil8 GL_OES_texture_storage_multisample_2d_array GL_OES_texture_view
GL_OES_vertex_array_object GL_OES_vertex_half_float GL_OES_viewport_array
```

</details>
