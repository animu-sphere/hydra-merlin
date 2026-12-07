# These tests assert on their invariants, so assert() must stay live in every
# configuration. CMake defines NDEBUG in the optimized configs; strip it for the
# test targets in this directory. Removing the flag (rather than appending
# -UNDEBUG) keeps the build free of MSVC warning D9025.
foreach(_config "" _DEBUG _RELEASE _RELWITHDEBINFO _MINSIZEREL)
  string(REGEX REPLACE "[-/]DNDEBUG( |$)" "\\1"
         "CMAKE_CXX_FLAGS${_config}" "${CMAKE_CXX_FLAGS${_config}}")
endforeach()

find_package(Python3 COMPONENTS Interpreter QUIET)
add_executable(merlin-output-transform-tests output_transform_test.cpp)
merlin_target_defaults(merlin-output-transform-tests)
target_link_libraries(merlin-output-transform-tests PRIVATE Merlin::RenderBackend)
add_test(NAME merlin-output-transform COMMAND merlin-output-transform-tests)
set_tests_properties(merlin-output-transform PROPERTIES LABELS "core;lighting;color")

add_executable(merlin-surface-geometry-tests surface_geometry_test.cpp)
merlin_target_defaults(merlin-surface-geometry-tests)
target_link_libraries(merlin-surface-geometry-tests PRIVATE Merlin::RenderBackend)
add_test(NAME merlin-surface-geometry COMMAND merlin-surface-geometry-tests)
set_tests_properties(merlin-surface-geometry PROPERTIES LABELS "core;surface;normals")

add_executable(merlin-mesh-subdivision-tests mesh_subdivision_test.cpp)
merlin_target_defaults(merlin-mesh-subdivision-tests)
target_link_libraries(merlin-mesh-subdivision-tests PRIVATE Merlin::RenderWorld)
if(MERLIN_HAS_OPENSUBDIV)
  target_include_directories(merlin-mesh-subdivision-tests SYSTEM PRIVATE
    "${MERLIN_OPENSUBDIV_SOURCE_DIR}")
  target_compile_definitions(merlin-mesh-subdivision-tests PRIVATE MERLIN_HAS_OPENSUBDIV)
  if(MSVC)
    target_compile_definitions(merlin-mesh-subdivision-tests PRIVATE _USE_MATH_DEFINES)
  endif()
endif()
add_test(NAME merlin-mesh-subdivision COMMAND merlin-mesh-subdivision-tests)
set_tests_properties(merlin-mesh-subdivision PROPERTIES LABELS "core;surface;subdivision")

add_executable(merlin-forward-lighting-tests forward_lighting_test.cpp)
merlin_target_defaults(merlin-forward-lighting-tests)
target_link_libraries(merlin-forward-lighting-tests PRIVATE Merlin::RenderBackend)
add_test(NAME merlin-forward-lighting COMMAND merlin-forward-lighting-tests)
set_tests_properties(merlin-forward-lighting PROPERTIES LABELS "core;lighting")
add_executable(merlin-environment-lighting-tests
  environment_lighting_test.cpp
)
merlin_target_defaults(merlin-environment-lighting-tests)
target_link_libraries(merlin-environment-lighting-tests
  PRIVATE Merlin::RenderBackend)
add_test(
  NAME merlin-environment-lighting
  COMMAND merlin-environment-lighting-tests
          "${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/assets/environment.hdr"
)
set_tests_properties(merlin-environment-lighting PROPERTIES
  LABELS "core;materials;ibl")

add_test(NAME merlin-openusd-python-includes
  COMMAND "${CMAKE_COMMAND}"
    -S "${CMAKE_CURRENT_SOURCE_DIR}/openusd-python-includes"
    -B "${CMAKE_CURRENT_BINARY_DIR}/openusd-python-includes"
    "-DMERLIN_SOURCE_DIR=${PROJECT_SOURCE_DIR}")
set_tests_properties(merlin-openusd-python-includes PROPERTIES LABELS "ci;core;hydra")
if(Python3_Interpreter_FOUND)
  add_test(NAME merlin-forward-backend-comparison
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/forward_backend_comparison_test.py")
  set_tests_properties(merlin-forward-backend-comparison PROPERTIES LABELS "core;lighting;comparison")
  add_test(NAME merlin-hosted-hydra-evidence
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/hosted_hydra_evidence_test.py")
  set_tests_properties(merlin-hosted-hydra-evidence PROPERTIES LABELS "ci;core")
  add_test(NAME merlin-linux-vulkan-evidence
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/linux_vulkan_evidence_test.py")
  set_tests_properties(merlin-linux-vulkan-evidence PROPERTIES LABELS "ci;core")
endif()

add_executable(merlin-render-world-tests
  render_world_test.cpp
)
merlin_target_defaults(merlin-render-world-tests)

target_link_libraries(merlin-render-world-tests PRIVATE Merlin::RenderWorld)

add_test(NAME merlin-render-world COMMAND merlin-render-world-tests)

add_executable(merlin-gaussian-resource-tests
  gaussian_resource_test.cpp
)
merlin_target_defaults(merlin-gaussian-resource-tests)
target_link_libraries(merlin-gaussian-resource-tests
  PRIVATE Merlin::RenderExtraction)
add_test(NAME merlin-gaussian-resource COMMAND merlin-gaussian-resource-tests)
set_tests_properties(merlin-gaussian-resource PROPERTIES
  LABELS "gaussian;core")

add_executable(merlin-shader-contract-tests
  shader_contract_test.cpp
)
merlin_target_defaults(merlin-shader-contract-tests)
target_link_libraries(merlin-shader-contract-tests
  PRIVATE Merlin::RenderWorld)
add_test(NAME merlin-shader-contract COMMAND merlin-shader-contract-tests)

add_executable(merlin-material-diagnostic-tests
  material_diagnostic_test.cpp
)
merlin_target_defaults(merlin-material-diagnostic-tests)
target_link_libraries(merlin-material-diagnostic-tests
  PRIVATE Merlin::RenderWorld)
add_test(NAME merlin-material-diagnostic
  COMMAND merlin-material-diagnostic-tests)
set_tests_properties(merlin-material-diagnostic PROPERTIES
  LABELS "materials;diagnostics")

add_executable(merlin-material-abi-tests
  material_abi_test.cpp
)
merlin_target_defaults(merlin-material-abi-tests)
target_link_libraries(merlin-material-abi-tests PRIVATE Merlin::RenderWorld)
add_test(NAME merlin-material-abi COMMAND merlin-material-abi-tests)
set_tests_properties(merlin-material-abi PROPERTIES LABELS "materials;abi")

add_executable(merlin-identity-tests
  identity_test.cpp
)
merlin_target_defaults(merlin-identity-tests)
target_link_libraries(merlin-identity-tests PRIVATE Merlin::RenderWorld)
add_test(NAME merlin-identity COMMAND merlin-identity-tests)
set_tests_properties(merlin-identity PROPERTIES LABELS "cache")

add_executable(merlin-render-extraction-tests
  render_extraction_test.cpp
)
merlin_target_defaults(merlin-render-extraction-tests)

target_link_libraries(merlin-render-extraction-tests
  PRIVATE Merlin::RenderExtraction)

add_test(NAME merlin-render-extraction COMMAND merlin-render-extraction-tests)

add_executable(merlin-render-backend-tests
  backend_contract_test.cpp
)
merlin_target_defaults(merlin-render-backend-tests)
target_link_libraries(merlin-render-backend-tests PRIVATE Merlin::RenderBackend)
add_test(NAME merlin-render-backend COMMAND merlin-render-backend-tests)

add_executable(merlin-gpu-scene-slot-tests
  gpu_scene_slot_test.cpp
)
merlin_target_defaults(merlin-gpu-scene-slot-tests)
target_link_libraries(merlin-gpu-scene-slot-tests
  PRIVATE Merlin::RenderBackend)
add_test(NAME merlin-gpu-scene-slots COMMAND merlin-gpu-scene-slot-tests)
set_tests_properties(merlin-gpu-scene-slots PROPERTIES
  LABELS "gpu-scene;lifetime")

add_executable(merlin-gpu-scene-packing-tests
  gpu_scene_packing_test.cpp
)
merlin_target_defaults(merlin-gpu-scene-packing-tests)
target_link_libraries(merlin-gpu-scene-packing-tests
  PRIVATE Merlin::RenderBackend)
add_test(NAME merlin-gpu-scene-packing
  COMMAND merlin-gpu-scene-packing-tests)
set_tests_properties(merlin-gpu-scene-packing PROPERTIES
  LABELS "gpu-scene;packing")

add_executable(merlin-gpu-driven-indexed-tests
  gpu_driven_test.cpp
)
merlin_target_defaults(merlin-gpu-driven-indexed-tests)
target_link_libraries(merlin-gpu-driven-indexed-tests
  PRIVATE Merlin::RenderBackend)
add_test(NAME merlin-gpu-driven-indexed
  COMMAND merlin-gpu-driven-indexed-tests)
set_tests_properties(merlin-gpu-driven-indexed PROPERTIES
  LABELS "gpu-scene;gpu-driven;indirect;culling")

if(TARGET Merlin::Vulkan)
  if(Python3_Interpreter_FOUND)
    add_test(NAME merlin-metal-forward-source-abi
      COMMAND "${CMAKE_COMMAND}"
        "-DMERLIN_SLANGC_EXECUTABLE=${MERLIN_SLANGC_EXECUTABLE}"
        "-DMERLIN_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
        "-DMERLIN_TEST_OUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/native-metal-forward"
        "-DMERLIN_PYTHON=${Python3_EXECUTABLE}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/compile-forward-metal.cmake")
    set_tests_properties(merlin-metal-forward-source-abi PROPERTIES
      LABELS "metal;forward;shader;abi" TIMEOUT 60)
  endif()
  set(_merlin_gpu_scene_abi_source
      "${CMAKE_CURRENT_SOURCE_DIR}/data/gpu-scene-abi-wrapper.slang")
  set(_merlin_gpu_scene_abi_include
      "${PROJECT_SOURCE_DIR}/core/merlin-render-backend/shaders")
  set(_merlin_gpu_scene_abi_spirv
      "${CMAKE_CURRENT_BINARY_DIR}/gpu-scene-abi.spv")
  set(_merlin_gpu_scene_abi_metal
      "${CMAKE_CURRENT_BINARY_DIR}/gpu-scene-abi.metal")

  add_custom_command(
    OUTPUT
      "${_merlin_gpu_scene_abi_spirv}"
      "${_merlin_gpu_scene_abi_spirv}.reflection.json"
    COMMAND "${MERLIN_SLANGC_EXECUTABLE}"
      "${_merlin_gpu_scene_abi_source}"
      -I "${_merlin_gpu_scene_abi_include}"
      -entry gpu_scene_abi_test
      -stage compute
      -target spirv
      -profile sm_6_6
      -capability spirv_1_5
      -matrix-layout-column-major
      -O2
      -warnings-as-errors all
      -reflection-json "${_merlin_gpu_scene_abi_spirv}.reflection.json"
      -o "${_merlin_gpu_scene_abi_spirv}"
    DEPENDS
      "${_merlin_gpu_scene_abi_source}"
      "${_merlin_gpu_scene_abi_include}/gpu-scene-abi.slang"
    VERBATIM
  )
  add_custom_command(
    OUTPUT
      "${_merlin_gpu_scene_abi_metal}"
      "${_merlin_gpu_scene_abi_metal}.reflection.json"
    COMMAND "${MERLIN_SLANGC_EXECUTABLE}"
      "${_merlin_gpu_scene_abi_source}"
      -I "${_merlin_gpu_scene_abi_include}"
      -entry gpu_scene_abi_test
      -stage compute
      -target metal
      -profile metallib_2_4
      -matrix-layout-column-major
      -O2
      -warnings-as-errors all
      -reflection-json "${_merlin_gpu_scene_abi_metal}.reflection.json"
      -o "${_merlin_gpu_scene_abi_metal}"
    DEPENDS
      "${_merlin_gpu_scene_abi_source}"
      "${_merlin_gpu_scene_abi_include}/gpu-scene-abi.slang"
    VERBATIM
  )
  add_custom_target(merlin-gpu-scene-abi-artifacts
    DEPENDS
      "${_merlin_gpu_scene_abi_spirv}"
      "${_merlin_gpu_scene_abi_spirv}.reflection.json"
      "${_merlin_gpu_scene_abi_metal}"
      "${_merlin_gpu_scene_abi_metal}.reflection.json"
  )
  add_executable(merlin-gpu-scene-abi-tests
    gpu_scene_abi_test.cpp
  )
  merlin_target_defaults(merlin-gpu-scene-abi-tests)
  target_link_libraries(merlin-gpu-scene-abi-tests
    PRIVATE Merlin::RenderBackend)
  add_dependencies(merlin-gpu-scene-abi-tests
    merlin-gpu-scene-abi-artifacts)
  add_test(
    NAME merlin-gpu-scene-abi
    COMMAND merlin-gpu-scene-abi-tests
      "${_merlin_gpu_scene_abi_spirv}.reflection.json"
      "${_merlin_gpu_scene_abi_metal}.reflection.json"
  )
  set_tests_properties(merlin-gpu-scene-abi PROPERTIES
    LABELS "gpu-scene;shader;abi;spirv;metal")
endif()

if(TARGET Merlin::Metal)
  if(NOT TARGET Merlin::Vulkan)
    add_test(NAME merlin-forward-spirv-compile
      COMMAND ${CMAKE_COMMAND}
        "-DMERLIN_SLANGC_EXECUTABLE=${MERLIN_SLANGC_EXECUTABLE}"
        "-DMERLIN_FORWARD_SOURCE_DIR=${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/shaders"
        "-DMERLIN_TEST_OUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/compile-forward-spirv.cmake")
    set_tests_properties(merlin-forward-spirv-compile PROPERTIES
      LABELS "forward;shader;spirv" TIMEOUT 60)
    add_test(NAME merlin-metal-gaussian-spirv-compile
      COMMAND ${CMAKE_COMMAND}
        "-DMERLIN_SLANGC_EXECUTABLE=${MERLIN_SLANGC_EXECUTABLE}"
        "-DMERLIN_GAUSSIAN_SOURCE=${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/shaders/gaussian.slang"
        "-DMERLIN_TEST_OUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/compile-gaussian-spirv.cmake")
    set_tests_properties(merlin-metal-gaussian-spirv-compile PROPERTIES
      LABELS "gaussian;shader;spirv" TIMEOUT 60)
  endif()
  add_test(NAME merlin-metal-gaussian-abi
    COMMAND ${CMAKE_COMMAND}
      "-DMERLIN_METAL_SHADER_DIR=${MERLIN_METAL_SHADER_OUTPUT_DIR}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/verify-metal-gaussian-abi.cmake")
  set_tests_properties(merlin-metal-gaussian-abi PROPERTIES LABELS "metal;shader;abi")
  if(Python3_Interpreter_FOUND)
    add_test(NAME merlin-metal-forward-abi
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/metal_forward_abi_test.py"
        "${MERLIN_METAL_SHADER_OUTPUT_DIR}")
    set_tests_properties(merlin-metal-forward-abi PROPERTIES LABELS "metal;forward;shader;abi")
  endif()
  add_executable(merlin-metal-shader-artifact-key-tests shader_artifact_key_test.cpp)
  merlin_target_defaults(merlin-metal-shader-artifact-key-tests)
  target_link_libraries(merlin-metal-shader-artifact-key-tests PRIVATE Merlin::RenderWorld)
  add_dependencies(merlin-metal-shader-artifact-key-tests merlin-metal-shaders)
  add_test(NAME merlin-metal-shader-artifact-key
    COMMAND merlin-metal-shader-artifact-key-tests
      "${MERLIN_METAL_SHADER_OUTPUT_DIR}/manifest.json" 36 13)
  set_tests_properties(merlin-metal-shader-artifact-key PROPERTIES LABELS "metal;shader;cache")

  add_executable(merlin-metal-gaussian-tests metal_gaussian_test.cpp)
  merlin_target_defaults(merlin-metal-gaussian-tests)
  target_link_libraries(merlin-metal-gaussian-tests PRIVATE Merlin::Metal)
  add_test(NAME merlin-metal-gaussian COMMAND merlin-metal-gaussian-tests)
  set_tests_properties(merlin-metal-gaussian PROPERTIES
    LABELS "metal;gaussian;gpu;image;aov"
    SKIP_RETURN_CODE 77 TIMEOUT 60)

  add_executable(merlin-metal-gaussian-compute-tests metal_gaussian_compute_test.mm)
  merlin_target_defaults(merlin-metal-gaussian-compute-tests)
  target_link_libraries(merlin-metal-gaussian-compute-tests PRIVATE Merlin::Metal)
  target_compile_options(merlin-metal-gaussian-compute-tests PRIVATE -fobjc-arc)
  set_target_properties(merlin-metal-gaussian-compute-tests PROPERTIES
    OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON OBJCXX_EXTENSIONS OFF)
  add_dependencies(merlin-metal-gaussian-compute-tests merlin-metal-shaders)
  add_test(NAME merlin-metal-gaussian-compute
    COMMAND merlin-metal-gaussian-compute-tests
      "${MERLIN_METAL_SHADER_OUTPUT_DIR}/gaussian.metallib")
  set_tests_properties(merlin-metal-gaussian-compute PROPERTIES
    LABELS "metal;gaussian;gpu;compute;cpu-reference;image;aov;indirect;lifetime"
    SKIP_RETURN_CODE 77 TIMEOUT 60)

  add_executable(merlin-metal-gaussian-residency-tests metal_gaussian_residency_test.mm)
  merlin_target_defaults(merlin-metal-gaussian-residency-tests)
  target_link_libraries(merlin-metal-gaussian-residency-tests PRIVATE Merlin::Metal)
  target_compile_options(merlin-metal-gaussian-residency-tests PRIVATE -fobjc-arc)
  set_target_properties(merlin-metal-gaussian-residency-tests PROPERTIES
    OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON OBJCXX_EXTENSIONS OFF)
  add_test(NAME merlin-metal-gaussian-residency COMMAND merlin-metal-gaussian-residency-tests)
  set_tests_properties(merlin-metal-gaussian-residency PROPERTIES
    LABELS "metal;gaussian;gpu;residency;lifetime"
    SKIP_RETURN_CODE 77 TIMEOUT 60)

  add_executable(merlin-metal-resource-table-tests
    metal_resource_table_test.cpp
  )
  merlin_target_defaults(merlin-metal-resource-table-tests)
  target_link_libraries(merlin-metal-resource-table-tests
    PRIVATE Merlin::Metal)
  add_test(NAME merlin-metal-resource-table
    COMMAND merlin-metal-resource-table-tests)
  set_tests_properties(merlin-metal-resource-table PROPERTIES
    LABELS "metal;residency")

  add_executable(merlin-metal-backend-tests
    metal_backend_test.mm
  )
  merlin_target_defaults(merlin-metal-backend-tests)
  set_target_properties(merlin-metal-backend-tests PROPERTIES
    OBJCXX_STANDARD 20
    OBJCXX_STANDARD_REQUIRED ON
    OBJCXX_EXTENSIONS OFF
  )
  target_compile_options(merlin-metal-backend-tests PRIVATE
    $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>
    $<$<COMPILE_LANGUAGE:OBJCXX>:-UNDEBUG>
  )
  target_link_libraries(merlin-metal-backend-tests
    PRIVATE Merlin::Metal)
  add_test(NAME merlin-metal-backend COMMAND merlin-metal-backend-tests)
  set_tests_properties(merlin-metal-backend PROPERTIES
    LABELS "metal;runtime;aov;residency;gpu-scene;uploads;presentation"
    SKIP_RETURN_CODE 77)

  add_executable(merlin-metal-forward-lighting-tests metal_forward_lighting_test.cpp)
  merlin_target_defaults(merlin-metal-forward-lighting-tests)
  target_link_libraries(merlin-metal-forward-lighting-tests PRIVATE Merlin::Metal)
  add_test(NAME merlin-metal-forward-lighting
    COMMAND merlin-metal-forward-lighting-tests
      "${CMAKE_CURRENT_BINARY_DIR}/forward-images-metal")
  set_tests_properties(merlin-metal-forward-lighting PROPERTIES
    LABELS "metal;gpu;runtime;lighting"
    FIXTURES_SETUP merlin-forward-lighting-metal-native
    SKIP_RETURN_CODE 77 TIMEOUT 60)
  # Enable Apple's validation before device creation, so ABI and argument-buffer
  # mistakes fail the runtime suite instead of depending on a local shell setup.
  set_tests_properties(merlin-metal-gaussian merlin-metal-gaussian-compute merlin-metal-gaussian-residency merlin-metal-backend merlin-metal-forward-lighting
    PROPERTIES ENVIRONMENT "MTL_DEBUG_LAYER=1;MTL_SHADER_VALIDATION=1")
endif()

add_test(
  NAME merlin-backend-boundaries
  COMMAND ${CMAKE_COMMAND}
    "-DMERLIN_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
    -P "${PROJECT_SOURCE_DIR}/cmake/verify-backend-boundaries.cmake"
)
set_tests_properties(merlin-backend-boundaries PROPERTIES LABELS "architecture")

if(TARGET Merlin::MaterialX)
  set(_merlin_materialx_artifact_source_dir
      "${PROJECT_SOURCE_DIR}/material/merlin-materialx/artifacts")
  add_executable(merlin-materialx-compiler-tests
    materialx_compiler_test.cpp
  )
  merlin_target_defaults(merlin-materialx-compiler-tests)
  target_link_libraries(merlin-materialx-compiler-tests
    PRIVATE Merlin::MaterialX)
  # The pass-neutrality wiring is internal to the integration and unreachable
  # from any document, so the test reaches it through the private header rather
  # than through a widened public boundary.
  target_include_directories(merlin-materialx-compiler-tests
    PRIVATE "${PROJECT_SOURCE_DIR}/material/merlin-materialx/src")
  add_test(
    NAME merlin-materialx-compiler
    COMMAND merlin-materialx-compiler-tests
      "${_merlin_materialx_artifact_source_dir}/prototype.mtlx"
      "${_merlin_materialx_data_root}"
      "${CMAKE_CURRENT_BINARY_DIR}/materialx-prototype.slang"
      "${_merlin_materialx_artifact_source_dir}/standard-surface.mtlx"
      "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface.slang"
      "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/gltf-pbr.mtlx"
      "${CMAKE_CURRENT_BINARY_DIR}/materialx-gltf-pbr.slang"
      "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/open-pbr.mtlx"
      "${CMAKE_CURRENT_BINARY_DIR}/materialx-open-pbr.slang"
      "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/standard-surface-normalmap.mtlx"
      "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface-normalmap.slang"
      "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/gltf-pbr-boombox-profile.mtlx"
      "${CMAKE_CURRENT_BINARY_DIR}/materialx-gltf-pbr-boombox-profile.slang"
      "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx"
      "${CMAKE_CURRENT_BINARY_DIR}"
  )
  set_tests_properties(merlin-materialx-compiler PROPERTIES
    LABELS "materials;materialx;shader"
    FIXTURES_SETUP merlin-materialx-generated-module
  )

  set(MERLIN_MATERIALX_TEST_SLANGC
      "${MERLIN_MATERIALX_SLANGC_EXECUTABLE}")
  if(MERLIN_MATERIALX_TEST_SLANGC)
    add_test(
      NAME merlin-materialx-spirv-compile
      COMMAND "${MERLIN_MATERIALX_TEST_SLANGC}"
        "${_merlin_materialx_artifact_source_dir}/compile-wrapper.slang"
        -I "${CMAKE_CURRENT_BINARY_DIR}"
        -entry merlin_materialx_test_fragment
        -stage fragment
        -target spirv
        -profile sm_6_6
        -capability spirv_1_5
        -matrix-layout-column-major
        -O2
        -warnings-as-errors all
        -reflection-json
          "${CMAKE_CURRENT_BINARY_DIR}/materialx-prototype.spv.reflection.json"
        -o "${CMAKE_CURRENT_BINARY_DIR}/materialx-prototype.spv"
    )
    set_tests_properties(merlin-materialx-spirv-compile PROPERTIES
      LABELS "materials;materialx;shader;spirv"
      FIXTURES_REQUIRED merlin-materialx-generated-module
      FIXTURES_SETUP merlin-materialx-target-artifacts
    )

    if(TARGET Merlin::Vulkan)
      set(MERLIN_MATERIALX_FORWARD_SPV
          "${CMAKE_CURRENT_BINARY_DIR}/materialx-forward-prototype.spv")
      set(MERLIN_MATERIALX_STANDARD_SURFACE_FORWARD_SPV
          "${CMAKE_CURRENT_BINARY_DIR}/materialx-forward-standard-surface.spv")
      add_test(
        NAME merlin-materialx-vulkan-forward-compile
        COMMAND "${MERLIN_MATERIALX_TEST_SLANGC}"
          "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/vulkan-forward-prototype-wrapper.slang"
          -I "${CMAKE_CURRENT_BINARY_DIR}"
          -I "${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/shaders"
          -entry merlin_materialx_forward_fragment
          -stage fragment
          -target spirv
          -profile sm_6_6
          -capability spirv_1_5
          -fvk-use-entrypoint-name
          -matrix-layout-column-major
          -O2
          -warnings-as-errors all
          -reflection-json
            "${MERLIN_MATERIALX_FORWARD_SPV}.reflection.json"
          -o "${MERLIN_MATERIALX_FORWARD_SPV}"
      )
      set_tests_properties(merlin-materialx-vulkan-forward-compile PROPERTIES
        LABELS "materials;materialx;shader;spirv;vulkan"
        FIXTURES_REQUIRED merlin-materialx-generated-module
        FIXTURES_SETUP merlin-materialx-vulkan-forward-artifact
      )
    endif()

    add_test(
      NAME merlin-materialx-metal-compile
      COMMAND "${MERLIN_MATERIALX_TEST_SLANGC}"
        "${_merlin_materialx_artifact_source_dir}/compile-wrapper.slang"
        -I "${CMAKE_CURRENT_BINARY_DIR}"
        -entry merlin_materialx_test_fragment
        -stage fragment
        -target metal
        -profile metallib_2_4
        -matrix-layout-column-major
        -O2
        -warnings-as-errors all
        -reflection-json
          "${CMAKE_CURRENT_BINARY_DIR}/materialx-prototype.metal.reflection.json"
        -o "${CMAKE_CURRENT_BINARY_DIR}/materialx-prototype.metal"
    )
    set_tests_properties(merlin-materialx-metal-compile PROPERTIES
      LABELS "materials;materialx;metal;shader"
      FIXTURES_REQUIRED merlin-materialx-generated-module
      FIXTURES_SETUP merlin-materialx-target-artifacts
    )

    foreach(surface IN ITEMS standard-surface gltf-pbr open-pbr standard-surface-normalmap
        gltf-pbr-boombox-profile standard-surface-calibration standard-surface-wood)
      foreach(target IN ITEMS spirv metal)
        if(target STREQUAL "spirv")
          set(extension spv)
          set(profile sm_6_6 -capability spirv_1_5)
        else()
          set(extension metal)
          set(profile metallib_2_4)
        endif()
        set(artifact "${CMAKE_CURRENT_BINARY_DIR}/materialx-${surface}.${extension}")
        add_test(NAME merlin-materialx-${surface}-${target}-compile
          COMMAND "${MERLIN_MATERIALX_TEST_SLANGC}"
            "${_merlin_materialx_artifact_source_dir}/standard-surface-wrapper.slang"
            "-DMERLIN_MATERIAL_MODULE=\"materialx-${surface}.slang\""
            -I "${CMAKE_CURRENT_BINARY_DIR}"
            -entry merlin_materialx_standard_surface_test_fragment
            -stage fragment
            -target ${target}
            -profile ${profile}
            -matrix-layout-column-major
            -O2
            -warnings-as-errors all
            -reflection-json "${artifact}.reflection.json"
            -o "${artifact}")
        set_tests_properties(merlin-materialx-${surface}-${target}-compile PROPERTIES
          LABELS "materials;materialx;shader;${target};${surface}"
          FIXTURES_REQUIRED merlin-materialx-generated-module
          FIXTURES_SETUP merlin-materialx-target-artifacts)
      endforeach()
      foreach(pass IN ITEMS forward opaque)
        set(entry merlin_fragment_materialx)
        if(pass STREQUAL "opaque")
          set(entry merlin_fragment_opaque_materialx)
        endif()
        set(artifact "${CMAKE_CURRENT_BINARY_DIR}/materialx-${pass}-${surface}.metal")
        set(test "merlin-materialx-${surface}-metal-${pass}-compile")
        add_test(NAME "${test}"
          COMMAND "${MERLIN_MATERIALX_TEST_SLANGC}"
            "${PROJECT_SOURCE_DIR}/backend/merlin-metal/shaders/forward-materialx-metal.slang"
            "-DMERLIN_MATERIAL_MODULE=\"materialx-${surface}.slang\""
            -I "${CMAKE_CURRENT_BINARY_DIR}"
            -I "${_merlin_materialx_artifact_source_dir}"
            -entry "${entry}"
            -stage fragment
            -target metal
            -profile metallib_2_4
            -matrix-layout-column-major
            -O2
            -warnings-as-errors all
            -reflection-json "${artifact}.reflection.json"
            -o "${artifact}")
        set_tests_properties("${test}" PROPERTIES
          LABELS "materials;materialx;shader;metal;${surface}"
          FIXTURES_REQUIRED merlin-materialx-generated-module
          FIXTURES_SETUP merlin-materialx-metal-forward-artifacts)
      endforeach()
      if(TARGET Merlin::Vulkan)
        set(artifact "${CMAKE_CURRENT_BINARY_DIR}/materialx-forward-${surface}.spv")
        add_test(NAME merlin-materialx-${surface}-vulkan-forward-compile
          COMMAND "${MERLIN_MATERIALX_TEST_SLANGC}"
            "${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/shaders/forward-materialx-vulkan.slang"
            "-DMERLIN_MATERIAL_MODULE=\"materialx-${surface}.slang\""
            -I "${CMAKE_CURRENT_BINARY_DIR}"
            -I "${_merlin_materialx_artifact_source_dir}"
            -I "${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/shaders"
            -entry merlin_materialx_standard_surface_forward_fragment
            -stage fragment
            -target spirv
            -profile sm_6_6
            -capability spirv_1_5
            -fvk-use-entrypoint-name
            -matrix-layout-column-major
            -O2
            -warnings-as-errors all
            -reflection-json "${artifact}.reflection.json"
            -o "${artifact}")
        set_tests_properties(merlin-materialx-${surface}-vulkan-forward-compile PROPERTIES
          LABELS "materials;materialx;shader;spirv;vulkan;${surface}"
          FIXTURES_REQUIRED merlin-materialx-generated-module
          FIXTURES_SETUP merlin-materialx-vulkan-forward-artifact)
      endif()
    endforeach()

    if(Python3_Interpreter_FOUND)
      add_test(NAME merlin-materialx-metal-forward-reflection
        COMMAND "${Python3_EXECUTABLE}" -B
          "${CMAKE_CURRENT_SOURCE_DIR}/materialx_metal_forward_reflection_test.py"
          "${CMAKE_CURRENT_BINARY_DIR}")
      set_tests_properties(merlin-materialx-metal-forward-reflection PROPERTIES
        LABELS "materials;materialx;abi;shader;metal"
        FIXTURES_REQUIRED "merlin-materialx-target-artifacts;merlin-materialx-metal-forward-artifacts")
      if(TARGET Merlin::Metal)
        add_executable(merlin-generated-material-metal-tests generated_material_metal_test.cpp)
        merlin_target_defaults(merlin-generated-material-metal-tests)
        target_link_libraries(merlin-generated-material-metal-tests PRIVATE Merlin::MaterialX Merlin::Metal)
        add_test(NAME merlin-metal-generated-material
          COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/generated_material_metal_test.py"
            "${MERLIN_XCRUN_EXECUTABLE}" "${CMAKE_CURRENT_BINARY_DIR}"
            "$<TARGET_FILE:merlin-generated-material-metal-tests>"
            "${_merlin_materialx_data_root}"
            "${_merlin_materialx_artifact_source_dir}/standard-surface.mtlx"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/gltf-pbr.mtlx"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/open-pbr.mtlx"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/standard-surface-normalmap.mtlx"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/standard-surface-calibration.mtlx"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/standard-surface-wood.mtlx")
        # Shader instrumentation perturbs the handwritten argument-buffer
        # normal sample on macOS 15. Keep API validation on for image parity.
        set_tests_properties(merlin-metal-generated-material PROPERTIES
          LABELS "gpu;materials;materialx;metal"
          SKIP_RETURN_CODE 77
          ENVIRONMENT "MTL_DEBUG_LAYER=1;MTL_SHADER_VALIDATION=0"
          FIXTURES_REQUIRED "merlin-materialx-logical-reflection;merlin-materialx-metal-forward-artifacts")
      endif()
    endif()

    add_executable(merlin-material-target-reflection-tests
      material_target_reflection_test.cpp
    )
    merlin_target_defaults(merlin-material-target-reflection-tests)
    target_link_libraries(merlin-material-target-reflection-tests
      PRIVATE Merlin::MaterialX Merlin::RenderWorld)
    add_test(
      NAME merlin-material-target-reflection
      COMMAND merlin-material-target-reflection-tests
        "${_merlin_materialx_artifact_source_dir}/prototype.mtlx"
        "${_merlin_materialx_artifact_source_dir}/standard-surface.mtlx"
        "${_merlin_materialx_data_root}"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-prototype.spv.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-prototype.metal.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface.spv.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface.metal.reflection.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/gltf-pbr.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-gltf-pbr.spv.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-gltf-pbr.metal.reflection.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/open-pbr.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-open-pbr.spv.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-open-pbr.metal.reflection.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/standard-surface-normalmap.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface-normalmap.spv.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface-normalmap.metal.reflection.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/gltf-pbr-boombox-profile.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-gltf-pbr-boombox-profile.spv.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-gltf-pbr-boombox-profile.metal.reflection.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/standard-surface-calibration.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface-calibration.spv.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface-calibration.metal.reflection.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/standard-surface-wood.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface-wood.spv.reflection.json"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-standard-surface-wood.metal.reflection.json"
    )
    set_tests_properties(merlin-material-target-reflection PROPERTIES
      LABELS "materials;materialx;abi;shader;spirv;metal"
      FIXTURES_REQUIRED merlin-materialx-target-artifacts
      FIXTURES_SETUP merlin-materialx-logical-reflection
    )

  endif()
endif()

add_executable(merlin-mesh-scale-regression-tests
  mesh_scale_regression_test.cpp
)
merlin_target_defaults(merlin-mesh-scale-regression-tests)
target_link_libraries(merlin-mesh-scale-regression-tests
  PRIVATE Merlin::RenderExtraction)
add_test(NAME merlin-mesh-scale-regression
         COMMAND merlin-mesh-scale-regression-tests)
set_tests_properties(merlin-mesh-scale-regression PROPERTIES
  LABELS "regression;scale"
  TIMEOUT 60)

add_executable(merlin-gaussian-preparation-tests gaussian_preparation_test.cpp)
merlin_target_defaults(merlin-gaussian-preparation-tests)
target_link_libraries(merlin-gaussian-preparation-tests PRIVATE Merlin::RenderExtraction)
add_test(NAME merlin-gaussian-preparation COMMAND merlin-gaussian-preparation-tests)
set_tests_properties(merlin-gaussian-preparation PROPERTIES
  LABELS "gaussian;cpu-reference")

if(TARGET Merlin::Vulkan)
  add_executable(merlin-vulkan-memory-type-tests vulkan_memory_type_test.cpp)
  merlin_target_defaults(merlin-vulkan-memory-type-tests)
  target_include_directories(merlin-vulkan-memory-type-tests PRIVATE
    "${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/src")
  target_link_libraries(merlin-vulkan-memory-type-tests PRIVATE Merlin::Vulkan)
  add_test(NAME merlin-vulkan-memory-type COMMAND merlin-vulkan-memory-type-tests)
  set_tests_properties(merlin-vulkan-memory-type PROPERTIES
    LABELS "vulkan;memory")

  add_executable(merlin-gaussian-raster-tests
    gaussian_raster_test.cpp
  )
  merlin_target_defaults(merlin-gaussian-raster-tests)
  target_link_libraries(merlin-gaussian-raster-tests
    PRIVATE Merlin::RenderWorld Merlin::RenderExtraction Merlin::Vulkan)
  add_dependencies(merlin-gaussian-raster-tests merlin-vulkan-shaders)
  add_test(
    NAME merlin-vulkan-gaussian-raster
    COMMAND merlin-gaussian-raster-tests
            "${PROJECT_BINARY_DIR}/backend/merlin-vulkan/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
            "${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/assets/environment.hdr"
  )
  set_tests_properties(merlin-vulkan-gaussian-raster PROPERTIES
    LABELS "gaussian;gpu;vulkan;image"
    SKIP_RETURN_CODE 77
    TIMEOUT 60)

  add_executable(merlin-borrowed-vulkan-context-tests
    borrowed_vulkan_context_test.cpp
  )
  merlin_target_defaults(merlin-borrowed-vulkan-context-tests)
  target_link_libraries(merlin-borrowed-vulkan-context-tests
    PRIVATE Merlin::Vulkan)
  add_test(NAME merlin-vulkan-borrowed-context
           COMMAND merlin-borrowed-vulkan-context-tests)
  set_tests_properties(merlin-vulkan-borrowed-context PROPERTIES
    LABELS "gpu;vulkan;hgi;presentation"
    SKIP_RETURN_CODE 77
    TIMEOUT 60)

  add_executable(merlin-shader-abi-tests
    shader_abi_test.cpp
  )
  merlin_target_defaults(merlin-shader-abi-tests)
  target_link_libraries(merlin-shader-abi-tests PRIVATE Merlin::Vulkan)
  add_dependencies(merlin-shader-abi-tests merlin-vulkan-shaders)
  add_test(
    NAME merlin-shader-abi
    COMMAND merlin-shader-abi-tests
      "${MERLIN_VERTEX_SPV}.reflection.json"
      "${MERLIN_FRAGMENT_SPV}.reflection.json"
      "${MERLIN_BINDLESS_VERTEX_SPV}.reflection.json"
      "${MERLIN_BINDLESS_FRAGMENT_SPV}.reflection.json"
      "${MERLIN_GPU_SCENE_VERTEX_SPV}.reflection.json"
      "${MERLIN_GPU_SCENE_FRAGMENT_SPV}.reflection.json"
      "${MERLIN_GPU_DRIVEN_INDEXED_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GPU_DRIVEN_VERTEX_SPV}.reflection.json"
      "${MERLIN_GPU_DRIVEN_FRAGMENT_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_PREPARE_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_SORT_KEYS_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_SORT_HISTOGRAM_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_SORT_SCAN_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_SORT_SCAN_ADD_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_SORT_SCATTER_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_SORT_VERIFY_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_RASTER_GATHER_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_TILE_COUNT_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_TILE_EMIT_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_TILE_RANGES_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_TILE_VERIFY_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_TILE_RASTER_SELECT_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_TILE_RASTER_COMPUTE_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_VERTEX_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_ID_VERTEX_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_FRAGMENT_SPV}.reflection.json"
      "${MERLIN_GAUSSIAN_ID_FRAGMENT_SPV}.reflection.json"
      "${MERLIN_VERTEX_METAL}.reflection.json"
      "${MERLIN_FRAGMENT_METAL}.reflection.json"
      "${MERLIN_SHADER_MANIFEST}"
  )
  set_tests_properties(merlin-shader-abi PROPERTIES LABELS "shader;abi")

  add_executable(merlin-shader-artifact-key-tests
    shader_artifact_key_test.cpp
  )
  merlin_target_defaults(merlin-shader-artifact-key-tests)
  target_link_libraries(merlin-shader-artifact-key-tests
    PRIVATE Merlin::RenderWorld)
  add_dependencies(merlin-shader-artifact-key-tests merlin-vulkan-shaders)
  add_test(
    NAME merlin-shader-artifact-key
    COMMAND merlin-shader-artifact-key-tests "${MERLIN_SHADER_MANIFEST}"
  )
  set_tests_properties(merlin-shader-artifact-key PROPERTIES
    LABELS "shader;cache")

  add_executable(merlin-bindless-resource-table-tests
    bindless_resource_table_test.cpp
  )
  merlin_target_defaults(merlin-bindless-resource-table-tests)
  target_link_libraries(merlin-bindless-resource-table-tests
    PRIVATE Merlin::Vulkan)
  add_test(NAME merlin-bindless-resource-table
           COMMAND merlin-bindless-resource-table-tests)

  add_executable(merlin-descriptor-indexing-tests
    descriptor_indexing_test.cpp
  )
  merlin_target_defaults(merlin-descriptor-indexing-tests)
  target_link_libraries(merlin-descriptor-indexing-tests
    PRIVATE Merlin::Vulkan)
  add_test(NAME merlin-descriptor-indexing
           COMMAND merlin-descriptor-indexing-tests)

  add_executable(merlin-render-product-contract-tests
    render_product_contract_test.cpp
  )
  merlin_target_defaults(merlin-render-product-contract-tests)
  target_link_libraries(merlin-render-product-contract-tests
    PRIVATE Merlin::Vulkan)
  add_test(NAME merlin-render-product-contract
           COMMAND merlin-render-product-contract-tests)

  add_executable(merlin-render-artifact-tests
    render_artifact_test.cpp
  )
  merlin_target_defaults(merlin-render-artifact-tests)
  target_link_libraries(merlin-render-artifact-tests
    PRIVATE Merlin::Vulkan)
  add_test(NAME merlin-render-artifacts
           COMMAND merlin-render-artifact-tests
                   "${CMAKE_CURRENT_BINARY_DIR}/render-artifacts")
endif()

if(TARGET merlin-headless)
  if(TARGET Merlin::MaterialX AND DEFINED MERLIN_MATERIALX_FORWARD_SPV)
    add_executable(merlin-generated-material-vulkan-tests
      generated_material_vulkan_test.cpp
    )
    merlin_target_defaults(merlin-generated-material-vulkan-tests)
    target_link_libraries(merlin-generated-material-vulkan-tests
      PRIVATE Merlin::RenderWorld Merlin::RenderExtraction
              Merlin::MaterialX Merlin::Vulkan)
    add_dependencies(merlin-generated-material-vulkan-tests merlin-headless)
    add_test(
      NAME merlin-vulkan-generated-material
      COMMAND merlin-generated-material-vulkan-tests
        "$<TARGET_FILE_DIR:merlin-headless>/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
        "${_merlin_materialx_artifact_source_dir}/prototype.mtlx"
        "${_merlin_materialx_data_root}"
        "${MERLIN_MATERIALX_FORWARD_SPV}"
        "${_merlin_materialx_artifact_source_dir}/standard-surface.mtlx"
        "${MERLIN_MATERIALX_STANDARD_SURFACE_FORWARD_SPV}"
        "${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/assets/environment.hdr"
        "${CMAKE_CURRENT_BINARY_DIR}/forward-images-generated"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/gltf-pbr.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-forward-gltf-pbr.spv"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/open-pbr.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-forward-open-pbr.spv"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/materialx/standard-surface-normalmap.mtlx"
        "${CMAKE_CURRENT_BINARY_DIR}/materialx-forward-standard-surface-normalmap.spv"
    )
    set_tests_properties(merlin-vulkan-generated-material PROPERTIES
      LABELS "gpu;materials;materialx;vulkan"
      FIXTURES_REQUIRED merlin-materialx-vulkan-forward-artifact
      SKIP_RETURN_CODE 77
      TIMEOUT 60
    )
  endif()

  add_executable(merlin-execution-lifetime-tests
    execution_lifetime_test.cpp
  )
  merlin_target_defaults(merlin-execution-lifetime-tests)
  target_link_libraries(merlin-execution-lifetime-tests
    PRIVATE Merlin::RenderWorld Merlin::RenderExtraction Merlin::Vulkan)
  add_test(
    NAME merlin-vulkan-execution-lifetime
    COMMAND merlin-execution-lifetime-tests
            "$<TARGET_FILE_DIR:merlin-headless>/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
  )
  set_tests_properties(merlin-vulkan-execution-lifetime PROPERTIES
    LABELS "gpu;lifetime"
    SKIP_RETURN_CODE 77
    TIMEOUT 60
  )

  add_executable(merlin-resource-update-tests
    resource_update_test.cpp
  )
  merlin_target_defaults(merlin-resource-update-tests)
  target_link_libraries(merlin-resource-update-tests
    PRIVATE Merlin::RenderExtraction Merlin::Vulkan)
  add_test(
    NAME merlin-vulkan-resource-update
    COMMAND merlin-resource-update-tests
            "$<TARGET_FILE_DIR:merlin-headless>/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
  )
  set_tests_properties(merlin-vulkan-resource-update PROPERTIES
    LABELS "gpu"
    SKIP_RETURN_CODE 77
    TIMEOUT 60
  )

  add_executable(merlin-gpu-scene-vulkan-upload-tests
    gpu_scene_vulkan_upload_test.cpp
  )
  merlin_target_defaults(merlin-gpu-scene-vulkan-upload-tests)
  target_link_libraries(merlin-gpu-scene-vulkan-upload-tests
    PRIVATE Merlin::RenderExtraction Merlin::Vulkan)
  add_dependencies(merlin-gpu-scene-vulkan-upload-tests merlin-headless)
  add_test(
    NAME merlin-vulkan-gpu-scene-upload
    COMMAND merlin-gpu-scene-vulkan-upload-tests
            "$<TARGET_FILE_DIR:merlin-headless>/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
  )
  set_tests_properties(merlin-vulkan-gpu-scene-upload PROPERTIES
    LABELS "gpu;gpu-scene;uploads"
    SKIP_RETURN_CODE 77
    TIMEOUT 60
  )

  add_executable(merlin-forward-output-vulkan-tests forward_output_vulkan_test.cpp)
  merlin_target_defaults(merlin-forward-output-vulkan-tests)
  target_link_libraries(merlin-forward-output-vulkan-tests PRIVATE Merlin::Vulkan)
  add_dependencies(merlin-forward-output-vulkan-tests merlin-headless)
  foreach(_mode conventional bindless gpu-scene gpu-driven)
    add_test(NAME merlin-vulkan-output-${_mode}
      COMMAND merlin-forward-output-vulkan-tests
        "$<TARGET_FILE_DIR:merlin-headless>/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
        "${_mode}")
    set_tests_properties(merlin-vulkan-output-${_mode} PROPERTIES
      LABELS "gpu;forward;color" SKIP_RETURN_CODE 77 TIMEOUT 60)
  endforeach()

  add_executable(merlin-material-resource-tests
    material_resource_test.cpp
  )
  merlin_target_defaults(merlin-material-resource-tests)
  target_link_libraries(merlin-material-resource-tests
    PRIVATE Merlin::RenderExtraction Merlin::Vulkan)
  add_test(
    NAME merlin-vulkan-material-resources
    COMMAND merlin-material-resource-tests
      "$<TARGET_FILE_DIR:merlin-headless>/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
      "${CMAKE_CURRENT_BINARY_DIR}/forward-images-handwritten"
  )
  set_tests_properties(merlin-vulkan-material-resources PROPERTIES
    LABELS "gpu;materials;lighting"
    FIXTURES_SETUP merlin-forward-lighting-native
    SKIP_RETURN_CODE 77
    TIMEOUT 60
  )

  add_executable(merlin-bindless-residency-tests
    bindless_residency_test.cpp
  )
  merlin_target_defaults(merlin-bindless-residency-tests)
  target_link_libraries(merlin-bindless-residency-tests
    PRIVATE Merlin::RenderWorld Merlin::RenderExtraction Merlin::Vulkan)
  add_test(
    NAME merlin-vulkan-bindless-residency
    COMMAND merlin-bindless-residency-tests
            "$<TARGET_FILE_DIR:merlin-headless>/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
  )
  set_tests_properties(merlin-vulkan-bindless-residency PROPERTIES
    LABELS "gpu;bindless;residency"
    SKIP_RETURN_CODE 77
    TIMEOUT 60
  )
  add_test(
    NAME merlin-vulkan-offscreen
    COMMAND merlin-headless
            --width 64
            --height 64
            --frames 6
            --artifact-dir "${CMAKE_CURRENT_BINARY_DIR}/offscreen-artifacts"
            --output "${CMAKE_CURRENT_BINARY_DIR}/merlin-smoke.ppm"
  )
  set_tests_properties(merlin-vulkan-offscreen PROPERTIES LABELS "gpu;runtime")
  add_test(
    NAME merlin-vulkan-validation
    COMMAND merlin-headless
            --width 64
            --height 64
            --frames 64
            --validate
            --artifact-dir "${CMAKE_CURRENT_BINARY_DIR}/validation-artifacts"
            --metadata "${CMAKE_CURRENT_BINARY_DIR}/merlin-vulkan-capabilities.json"
            --output "${CMAKE_CURRENT_BINARY_DIR}/merlin-validation.ppm"
  )
  set_tests_properties(merlin-vulkan-validation PROPERTIES
    LABELS "gpu;validation"
    SKIP_RETURN_CODE 77
    TIMEOUT 60
  )
endif()

if(TARGET merlin-benchmark)
  add_test(
    NAME merlin-benchmark-json
    COMMAND ${CMAKE_COMMAND}
      "-DMERLIN_BENCHMARK=$<TARGET_FILE:merlin-benchmark>"
      "-DMERLIN_BENCHMARK_OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/merlin-benchmark.json"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/run_benchmark_test.cmake"
  )
  set_tests_properties(merlin-benchmark-json PROPERTIES
    LABELS "benchmark;gpu"
    TIMEOUT 60
  )
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME merlin-hydra-performance-report
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/hydra_performance_report_test.py")
    set_tests_properties(merlin-hydra-performance-report PROPERTIES LABELS "benchmark;hydra")
    add_test(
      NAME merlin-benchmark-compare
      COMMAND ${CMAKE_COMMAND}
        "-DMERLIN_PYTHON=${Python3_EXECUTABLE}"
        "-DMERLIN_COMPARE_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/compare-benchmarks.py"
        "-DMERLIN_BENCHMARK_OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/merlin-benchmark.json"
        "-DMERLIN_COMPARISON_OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/merlin-benchmark-comparison.json"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/run_benchmark_compare_test.cmake"
    )
    set_tests_properties(merlin-benchmark-compare PROPERTIES
      DEPENDS merlin-benchmark-json
      LABELS "benchmark;gpu"
      TIMEOUT 30
    )
  endif()
endif()

get_property(_merlin_is_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)

add_test(
  NAME merlin-install-consumer
  COMMAND ${CMAKE_COMMAND}
    "-DMERLIN_CMAKE_COMMAND=${CMAKE_COMMAND}"
    "-DMERLIN_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
    "-DMERLIN_BUILD_DIR=${PROJECT_BINARY_DIR}"
    "-DMERLIN_TEST_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}"
    "-DMERLIN_INSTALL_LIBDIR=${CMAKE_INSTALL_LIBDIR}"
    "-DMERLIN_INSTALL_BINDIR=${CMAKE_INSTALL_BINDIR}"
    "-DMERLIN_INSTALL_DATADIR=${CMAKE_INSTALL_DATADIR}"
    "-DMERLIN_EXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}"
    "-DMERLIN_SHADER_ARTIFACT_SCHEMA_VERSION=${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}"
    "-DMERLIN_EXPECTED_MATERIALX=${MERLIN_ENABLE_MATERIALX}"
    "-DMERLIN_EXPECTED_MATERIALX_ARTIFACTS=${MERLIN_MATERIALX_ARTIFACTS_ENABLED}"
    "-DMERLIN_MATERIALX_DATA_ROOT=${_merlin_materialx_data_root}"
    "-DMERLIN_EXPECTED_METAL=${MERLIN_ENABLE_METAL}"
    "-DMERLIN_EXPECTED_VERSION=${PROJECT_VERSION}"
    "-DMERLIN_GENERATOR=${CMAKE_GENERATOR}"
    "-DMERLIN_GENERATOR_PLATFORM=${CMAKE_GENERATOR_PLATFORM}"
    "-DMERLIN_GENERATOR_TOOLSET=${CMAKE_GENERATOR_TOOLSET}"
    "-DMERLIN_MULTI_CONFIG=${_merlin_is_multi_config}"
    "-DMERLIN_CONFIG=$<CONFIG>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/run_install_consumer.cmake"
)
set_tests_properties(merlin-install-consumer PROPERTIES
  LABELS packaging
  FIXTURES_SETUP merlin-installed-package
  RUN_SERIAL TRUE
  TIMEOUT 60
)

if(TARGET Merlin::Vulkan)
  add_test(NAME merlin-vulkan-install-runtime
    COMMAND "${CMAKE_CURRENT_BINARY_DIR}/install-consumer-prefix/${CMAKE_INSTALL_BINDIR}/merlin-headless${CMAKE_EXECUTABLE_SUFFIX}"
      --report "${PROJECT_BINARY_DIR}/renderer-report.json"
      --output "${CMAKE_CURRENT_BINARY_DIR}/renderer-install-smoke.ppm"
      --install-tree)
  set_tests_properties(merlin-vulkan-install-runtime PROPERTIES
    LABELS "gpu;runtime;packaging"
    FIXTURES_REQUIRED merlin-installed-package
    SKIP_RETURN_CODE 77 RUN_SERIAL TRUE TIMEOUT 60)
endif()
if(TARGET Merlin::Metal)
  set(_merlin_metal_consumer_dir "${CMAKE_CURRENT_BINARY_DIR}/metal-install-consumer-build")
  if(_merlin_is_multi_config)
    string(APPEND _merlin_metal_consumer_dir "/$<CONFIG>")
  endif()
  add_test(NAME merlin-metal-install-runtime
    COMMAND "${_merlin_metal_consumer_dir}/merlin-metal-install-consumer${CMAKE_EXECUTABLE_SUFFIX}" --runtime)
  set_tests_properties(merlin-metal-install-runtime PROPERTIES
    LABELS "gpu;runtime;packaging;metal"
    FIXTURES_REQUIRED merlin-installed-package
    SKIP_RETURN_CODE 77 RUN_SERIAL TRUE TIMEOUT 60)
endif()

add_test(
  NAME merlin-release-tooling
  COMMAND ${CMAKE_COMMAND}
    "-DMERLIN_CMAKE_COMMAND=${CMAKE_COMMAND}"
    "-DMERLIN_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
    "-DMERLIN_TEST_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/verify_release_tooling.cmake"
)
set_tests_properties(merlin-release-tooling PROPERTIES LABELS packaging)
