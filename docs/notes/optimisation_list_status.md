# Your optimisation list, item by item

Version 0.6, 1 January 2027. Sorted by reading the code. 'In the game' includes what RR2 already had before the speed work; it does not mean each item was measured by itself.

358 items: 117 in the game, 51 partly, 142 not done, 48 do not apply now.

## Geometry and visibility

**In the game:** Frustum culling, Occlusion culling, Distance culling, Backface culling, Potentially visible sets, Track-sector visibility sets, Spatial partitioning, Spatial hashing, Mesh LOD, Continuous LOD, Mesh decimation, Billboard rendering, Removal of invisible and unnecessary geometry

**Partly:** Impostors and octahedral impostors, Vertex quantisation

**Not done:** Hierarchical occlusion culling, Screen-space size culling, BVHs, octrees and quadtrees, Hierarchical LOD, LOD hysteresis, Dithered LOD transitions, Quadric error mesh simplification, Vertex cache and vertex fetch optimisation, Index buffer optimisation, Mesh compression

**Does not apply now:** Portal culling

## Draw calls

**In the game:** GPU instancing, Static and dynamic batching, Mesh merging, Texture atlasing, CPU-to-GPU synchronisation reduction

**Partly:** Material batching, Persistent GPU buffers, Render-state sorting and caching, Material consolidation

**Not done:** Indirect rendering, Shared mesh buffers, Texture-binding minimisation, Uniform-buffer optimisation, Render-command caching

**Does not apply now:** Multi-draw submission

## Mobile GPU architecture

**In the game:** Tile-based rendering optimisation, Framebuffer bandwidth optimisation, Render-pass consolidation, Attachment load/store optimisation, Framebuffer resolve minimisation, Render-target copy elimination, Overdraw reduction, Fill-rate optimisation, Alpha-blending optimisation, Elimination of synchronous GPU readbacks

**Partly:** Tile-local memory utilisation, Transient render targets, Memoryless attachments, Early-Z rejection, Front-to-back opaque rendering, GPU-specific optimisation for Adreno, Mali and others

**Not done:** Hierarchical Z-buffer utilisation, GPU occupancy optimisation, Asynchronous GPU uploads, Vulkan and OpenGL ES backend evaluation

## Lighting

**In the game:** Baked and vertex ambient occlusion, Spherical harmonics lighting, Image-based lighting, Prefiltered environment maps, Simplified PBR, Selective dynamic lighting

**Partly:** Analytical lighting, Light influence culling

**Not done:** Baked global illumination, Baked direct lighting, Directional lightmaps, Lightmap atlasing and compression, Vertex lighting, Irradiance probes, Light probe interpolation, Reduced-frequency lighting updates, Static lighting caches

**Does not apply now:** Precomputed BRDF lookup tables

## Shadows

**In the game:** Dynamic near-field shadows, Cascaded shadow maps, Shadow-caster culling, Shadow-caster LOD, Shadow mesh proxies, Cached static shadow maps, Reduced-frequency shadow updates, PCF optimisation, Analytical contact shadows, Texel snapping

**Partly:** Baked static shadows, Adaptive shadow distance and resolution, Shadow-map update staggering

**Not done:** Adaptive cascade splits, Shadow-map atlasing

**Does not apply now:** Blob shadows for distant objects

## Reflections

**In the game:** Static reflection cubemaps, Fresnel-based reflections, Roughness-dependent reflection sampling, Analytical vehicle paint reflections, Approximate wet-road reflections

**Partly:** Reflection LOD

**Not done:** Reflection probes, Prefiltered reflection probes, Parallax-corrected cubemaps, Box-projected cubemaps, Reflection probe interpolation, Reduced-resolution dynamic reflections, Reduced-frequency reflection updates, Track-sector reflection probes, Selective planar reflections

**Does not apply now:** Staggered cubemap face updates

## Textures and materials

**In the game:** ASTC compression, Mipmapping, Texture format optimisation, ORM channel packing, Normal map compression, Procedural texture variation, Offline texture processing

**Partly:** Texture atlases and arrays, Texture residency management, Texture deduplication, Texture mask packing, Adaptive anisotropic filtering

**Not done:** ETC2 compression, KTX2, Basis Universal, Adaptive mip bias, Mipmap streaming, High-poly to low-poly baking, Detail normal maps, Trim sheets, Decal atlases, Asynchronous texture uploads

## Shaders

**In the game:** FP16 and mediump arithmetic, Mixed-precision shaders, Shader specialisation, Shader permutation management, Instruction-count reduction, Texture sample reduction, Redundant calculation elimination, Mathematical approximations, Lookup tables, Simplified BRDF models, Shader LOD, Material feature stripping

**Not done:** Shader precompilation, Shader binary caching, Shader warm-up, Branch divergence reduction, Vertex-versus-fragment workload redistribution, Varying and interpolator optimisation

## Post-processing

**In the game:** Half-resolution and quarter-resolution effects, Downsampled bloom, Analytical tone mapping, Render-pass fusion, Render-target reuse, Camera-space motion blur, Reduced-resolution ambient occlusion, Single-pass colour correction

**Partly:** Dual-filter blur, Selective motion blur, Depth-based atmospheric scattering

**Not done:** Separable Gaussian blur, Kawase blur, LUT colour grading, Analytical height fog

**Does not apply now:** Radial blur approximation

## Resolution and edge smoothing

**In the game:** Dynamic resolution scaling, Adaptive internal rendering resolution, Native-resolution HUD compositing, Spatial upscaling

**Partly:** FSR 1, Contrast-adaptive sharpening, Independent resolution scaling for shadows, reflections and effects

**Not done:** FXAA, SMAA, Selective MSAA, Temporal anti-aliasing, Temporal upscaling, Variable rate shading

## Environment and track

**In the game:** Instanced vegetation, Vegetation billboards, Terrain chunk LOD, Terrain mesh simplification, Terrain texture blending, Prerendered skyboxes, Analytical distance haze, Atmospheric perspective, Spline-based scenery placement, Visibility-based scenery activation

**Partly:** Vegetation density scaling, Baked trackside shadows

**Not done:** Distant terrain impostors, Procedural skies, Billboard clouds, Instanced spectators, Animated crowd texture atlases, Track-sector streaming, Predictive scenery loading

## Cars

**In the game:** Baked vehicle ambient occlusion

**Partly:** Vehicle mesh LOD

**Not done:** Vehicle material and shader LOD, Wheel mesh LOD, Shader-based wheel rotation, Blurred wheel textures at speed, Normal-mapped panel detail, Interior geometry culling, Camera-dependent vehicle geometry, Cockpit-specific rendering profiles

**Does not apply now:** Simplified distant vehicle reflections, Simplified distant vehicle shadows, Decal-based damage, Texture-based dirt accumulation, Reduced-frequency distant vehicle animations

## Particles and effects

**In the game:** Particle instancing and batching, Particle count budgets, Half-resolution particle rendering, Soft particles, Simplified tyre smoke, Texture-based dust effects, Particle overdraw reduction

**Partly:** Batched skid-mark decals

**Not done:** Particle pooling, GPU particle simulation, Particle emission LOD, Distance-based particle culling, Variable particle simulation frequencies, Flipbook animations, Decal lifetime and density management

## Processor and threads

**In the game:** Hot-path optimisation, Incremental computation

**Partly:** Cache-friendly memory layouts, Multithreaded job systems, Dirty-flag systems

**Not done:** Data-oriented design, Structure of arrays, ARM NEON SIMD, Auto-vectorisation, Task-based parallelism, Work stealing, Thread pooling, Lock contention reduction, False sharing prevention, Branch prediction optimisation, Cached transformations, Event-driven updates, Time-sliced noncritical workloads

## Memory

**In the game:** Resource lifetime management

**Partly:** GPU buffer pooling, Render-target pooling, Resource deduplication, Lazy allocation, Memory residency budgets, Packed data structures

**Not done:** Object pooling, Arena allocation, Linear allocators, Frame allocators, Zero-allocation frame loops, Memory fragmentation reduction, Shared resource ownership, Memory alignment optimisation, Unnecessary data copy elimination, Android memory-pressure handling

## Physics

**In the game:** Fixed-timestep simulation, Rendering interpolation, Precomputed track curvature

**Not done:** Adaptive physics substepping, Static collision acceleration structures, Cached surface queries, SIMD vehicle dynamics calculations, Precomputed tyre-force lookup tables

**Does not apply now:** Broad-phase collision detection, Sweep-and-prune, BVH collision queries, Spatial hashing, Collision layer filtering, Simplified collision geometry, Convex collision proxies, Batched wheel raycasts, Batched collision queries, Physics islands, Sleeping rigid bodies, Temporal coherence, Contact manifold caching, Solver warm starting, Adaptive solver iterations, Multithreaded physics, Physics LOD

## Racing AI

**In the game:** Precomputed racing lines, Precomputed corner-speed profiles, Cached track curvature

**Does not apply now:** AI update staggering, AI LOD, Adaptive decision-making frequency, Finite state machines, Utility AI, Cached racing trajectories, Spline interpolation, Spatial opponent queries, Time-sliced planning, Multithreaded AI evaluation, Shared track knowledge

## Loading and streaming

**In the game:** Binary asset formats, Offline mesh processing, Resource caching

**Partly:** Incremental loading

**Not done:** Asynchronous asset loading, Background decompression, Predictive asset prefetching, Track-sector streaming, Resource upload scheduling, Asset bundles, Memory-mapped asset access, LZ4 and Zstandard compression, Streaming budgets, Nonblocking gameplay I/O

**Does not apply now:** Offline shader compilation

## Audio

**In the game:** Dedicated audio threads

**Partly:** Audio buffer underrun prevention

**Not done:** Compressed audio streaming, Batched audio parameter updates

**Does not apply now:** Audio voice pooling, Voice prioritisation, Virtual audio voices, Distance-based audio culling, Audio LOD, Shared engine audio banks, Reduced-frequency distant engine audio

## Android

**In the game:** Android Dynamic Performance Framework, Performance Hint API, Thermal-aware performance scaling, Refresh-rate-aware rendering, VSync optimisation, ARM64 native compilation

**Partly:** Android Frame Pacing library, Device capability detection, GPU-specific quality profiles, Application lifecycle resource management

**Not done:** CPU/GPU workload balancing, Sustained performance mode, Battery-aware quality profiles, JNI overhead reduction, Touch input latency optimisation, Persistent shader caches, Memory-pressure management

**Does not apply now:** Sensor sampling and latency optimisation

## Compiler

**Partly:** Dead code elimination, Compile-time computation, Separate profiling and release builds

**Not done:** Profile-guided optimisation, Link-time optimisation, ThinLTO, Linker garbage collection, Whole-program optimisation, ARM-specific compiler optimisation, SIMD intrinsics, Production logging optimisation
