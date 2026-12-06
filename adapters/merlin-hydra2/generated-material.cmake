set(MERLIN_HYDRA2_MATERIALX_GENERATOR "" CACHE FILEPATH
  "MaterialX artifact generator from a separate build")
set(MERLIN_HYDRA2_MATERIALX_DATA_ROOT "" CACHE PATH
  "MaterialX library data root used with the external generator")

if(MERLIN_HYDRA2_MATERIALX_GENERATOR)
  if(NOT EXISTS "${MERLIN_HYDRA2_MATERIALX_GENERATOR}" OR
     NOT IS_DIRECTORY "${MERLIN_HYDRA2_MATERIALX_DATA_ROOT}/libraries")
    message(FATAL_ERROR
      "Hydra MaterialX requires an existing generator and MaterialX data root")
  endif()
  set(_generator "${MERLIN_HYDRA2_MATERIALX_GENERATOR}")
  set(_generator_dependency "${_generator}")
  set(_data_root "${MERLIN_HYDRA2_MATERIALX_DATA_ROOT}")
elseif(TARGET merlin-materialx-artifact-generator)
  set(_generator "$<TARGET_FILE:merlin-materialx-artifact-generator>")
  set(_generator_dependency merlin-materialx-artifact-generator)
  set(_data_root "${_merlin_materialx_data_root}")
else()
  return()
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
if(TARGET Merlin::Vulkan)
  set(_backend vulkan)
else()
  set(_backend metal)
endif()
file(GLOB_RECURSE _library_sources CONFIGURE_DEPENDS LIST_DIRECTORIES FALSE
  "${_data_root}/libraries/*")

function(merlin_hydra_generate_material profile document_name artifact_prefix)
  set(_output "${CMAKE_CURRENT_BINARY_DIR}/generated/materialx/${_backend}/${profile}")
  set(_document "${CMAKE_CURRENT_SOURCE_DIR}/resources/${document_name}.mtlx")
  set(_module "${_output}/material.slang")
  set(_logical "${_output}/logical.hpp")
  set(_layout "${_output}/layout.hpp")
  set(_shared "${PROJECT_SOURCE_DIR}/material/merlin-materialx/artifacts")
  add_custom_command(OUTPUT "${_module}" "${_logical}"
    COMMAND "${_generator}" --module "${_data_root}" "${_document}"
      surface "${_module}" "${_logical}" "${profile}"
    DEPENDS ${_generator_dependency} "${_document}" ${_library_sources}
    VERBATIM)

  if(_backend STREQUAL "vulkan")
    set(_wrapper "${PROJECT_SOURCE_DIR}/backend/merlin-vulkan/shaders/forward-materialx-vulkan.slang")
    set(_artifact "${_output}/${artifact_prefix}forward.spv")
    set(_reflection "${_output}/forward.json")
    add_custom_command(OUTPUT "${_artifact}" "${_reflection}"
      COMMAND "${MERLIN_SLANGC_EXECUTABLE}" "${_wrapper}"
        "-DMERLIN_MATERIAL_MODULE=\"material.slang\""
        ${ARGN} -I "${_output}" -I "${_shared}"
        -entry merlin_materialx_standard_surface_forward_fragment -stage fragment
        -target spirv -profile sm_6_6 -capability spirv_1_5 -fvk-use-entrypoint-name
        -matrix-layout-column-major -O2 -warnings-as-errors all
        -reflection-json "${_reflection}" -depfile "${_artifact}.d" -o "${_artifact}"
      DEPENDS "${_module}" "${_wrapper}" "${_shared}/forward-surface.slang"
        "${MERLIN_SLANGC_EXECUTABLE}"
      DEPFILE "${_artifact}.d"
      VERBATIM)
    set(_artifacts "${_artifact}")
    set(_reflections "${_reflection}")
  else()
    set(_wrapper "${PROJECT_SOURCE_DIR}/backend/merlin-metal/shaders/forward-materialx-metal.slang")
    set(_deployment "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    if(NOT _deployment)
      set(_deployment 14.0)
    endif()
    foreach(_pass IN ITEMS forward opaque)
      set(_entry merlin_fragment_materialx)
      if(_pass STREQUAL "opaque")
        set(_entry merlin_fragment_opaque_materialx)
      endif()
      set(_source "${_output}/${_pass}.metal")
      set(_reflection "${_output}/${_pass}.json")
      set(_library "${_output}/${artifact_prefix}${_pass}.metallib")
      add_custom_command(OUTPUT "${_source}" "${_reflection}" "${_library}"
        COMMAND "${MERLIN_SLANGC_EXECUTABLE}" "${_wrapper}"
          "-DMERLIN_MATERIAL_MODULE=\"material.slang\""
          ${ARGN} -I "${_output}" -I "${_shared}"
          -entry "${_entry}" -stage fragment -target metal -profile metallib_2_4
          -matrix-layout-column-major -O2 -warnings-as-errors all
          -reflection-json "${_reflection}" -depfile "${_source}.d" -o "${_source}"
        COMMAND "${MERLIN_XCRUN_EXECUTABLE}" -sdk macosx metal -std=macos-metal2.4
          "-mmacosx-version-min=${_deployment}"
          "-fmodules-cache-path=${_output}/module-cache"
          -c "${_source}" -o "${_source}.air"
        COMMAND "${MERLIN_XCRUN_EXECUTABLE}" -sdk macosx metallib
          "${_source}.air" -o "${_library}"
        DEPENDS "${_module}" "${_wrapper}" "${_shared}/forward-surface.slang"
          "${MERLIN_SLANGC_EXECUTABLE}"
        DEPFILE "${_source}.d"
        VERBATIM)
      list(APPEND _artifacts "${_library}")
      list(APPEND _reflections "${_reflection}")
    endforeach()
  endif()
  set(_reflect "${CMAKE_CURRENT_SOURCE_DIR}/reflect-material.py")
  add_custom_command(OUTPUT "${_layout}"
    COMMAND "${Python3_EXECUTABLE}" "${_reflect}" "${_backend}" "${_output}" "${_layout}" "${profile}"
    DEPENDS ${_reflections} "${_reflect}"
    VERBATIM)
  target_sources(merlin-hydra2-runtime PRIVATE "${_logical}" "${_layout}")
  set(_merlin_hydra_material_artifacts ${_merlin_hydra_material_artifacts}
    ${_artifacts} PARENT_SCOPE)
endfunction()

merlin_hydra_generate_material(packaged standard-surface-textured "")
merlin_hydra_generate_material(gltf_pbr gltf-pbr-factors "gltf-pbr-"
  -DMERLIN_MATERIAL_FORWARD_SPECULAR=1)
merlin_hydra_generate_material(gltf_pbr_textured gltf-pbr-textured "gltf-pbr-textured-"
  -DMERLIN_MATERIAL_FORWARD_SPECULAR=1)
target_include_directories(merlin-hydra2-runtime PRIVATE
  "${CMAKE_CURRENT_BINARY_DIR}/generated/materialx/${_backend}")
target_compile_definitions(merlin-hydra2-runtime PRIVATE MERLIN_HYDRA2_GENERATED_MATERIAL=1)

add_custom_target(merlin-hydra2-materialx-artifacts
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:hdMerlin>/materialx"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${_merlin_hydra_material_artifacts} "$<TARGET_FILE_DIR:hdMerlin>/materialx"
  DEPENDS ${_merlin_hydra_material_artifacts}
  VERBATIM)
