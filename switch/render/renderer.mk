MESA := $(DEVKITPRO)/portlibs/switch
APP_CFLAGS += -I$(MESA)/include
APP_LIBS += -L$(MESA)/lib -lEGL -lglapi -lGLESv2 -ldrm_nouveau -lstdc++ -lnx -lm

RENDERER_DIR := ../android/render
D3D_DIR := ../android/host
MOJO_DIR := ../reference/mojoshader
RENDERER_NAMES := s2r_gles s2r_core s2r_format s2r_texcache s2r_draw s2r_translate \
    s2r_shaderlib s2r_ff s2r_filter s2r_uifilter s2r_present s2r_process
D3D_NAMES := d3d9_gl d3d9_device d3d9_resource d3d9_shader d3d9_texcache \
    d3d9_ff d3d9_thread d3d9_format d3d9_texel d3d9_filter d3d9_atc d3dx9 com
MOJO_NAMES := mojoshader mojoshader_common mojoshader_assembler mojoshader_preprocessor \
    mojoshader_lexer mojoshader_profile_common mojoshader_profile_glsl \
    mojoshader_profile_d3d mojoshader_profile_bytecode
RENDER_OBJECTS := $(addprefix $(OBJECT_DIR)/,$(addsuffix .o,$(RENDERER_NAMES) $(D3D_NAMES) $(MOJO_NAMES)))
APP_CFLAGS += -Ihost -Irender -I$(D3D_DIR) -I$(RENDERER_DIR) -Irender/include -include render/platform_seams.h -I$(MOJO_DIR) -I$(OUTPUT_DIR) -DVOID_GUEST_BASE_RUNTIME
MOJO_FLAGS := -DMOJOSHADER_FLIP_RENDERTARGET -DMOJOSHADER_DEPTH_CLIPPING \
    -DSUPPORT_PROFILE_HLSL=0 -DSUPPORT_PROFILE_ARB1=0 -DSUPPORT_PROFILE_ARB1_NV=0 \
    -DSUPPORT_PROFILE_METAL=0 -DSUPPORT_PROFILE_SPIRV=0 -DSUPPORT_PROFILE_GLSPIRV=0 \
    -DSUPPORT_PROFILE_GLSL120=0

$(addprefix $(OBJECT_DIR)/,$(addsuffix .o,$(RENDERER_NAMES))): $(OBJECT_DIR)/%.o: $(RENDERER_DIR)/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(addprefix $(OBJECT_DIR)/,$(addsuffix .o,$(D3D_NAMES))): $(OBJECT_DIR)/%.o: $(D3D_DIR)/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(addprefix $(OBJECT_DIR)/,$(addsuffix .o,$(filter-out mojoshader_profile_%,$(MOJO_NAMES)))): $(OBJECT_DIR)/%.o: $(MOJO_DIR)/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) $(CFLAGS) $(MOJO_FLAGS) -c $< -o $@

$(addprefix $(OBJECT_DIR)/,$(addsuffix .o,$(filter mojoshader_profile_%,$(MOJO_NAMES)))): $(OBJECT_DIR)/%.o: $(MOJO_DIR)/profiles/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) $(CFLAGS) $(MOJO_FLAGS) -c $< -o $@

$(OUTPUT_DIR)/renderer.o: $(RENDER_OBJECTS)
	$(CC) -r $^ -o $@

EXTRA_OBJECTS += $(OUTPUT_DIR)/renderer.o
