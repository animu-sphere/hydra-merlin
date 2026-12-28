if(NOT DEFINED MERLIN_CMAKE_COMMAND OR
   NOT DEFINED MERLIN_SOURCE_DIR OR
   NOT DEFINED MERLIN_BUILD_DIR OR
   NOT DEFINED MERLIN_TEST_BINARY_DIR OR
   NOT DEFINED MERLIN_INSTALL_LIBDIR OR
   NOT DEFINED MERLIN_INSTALL_BINDIR OR
   NOT DEFINED MERLIN_INSTALL_DATADIR OR
   NOT DEFINED MERLIN_EXECUTABLE_SUFFIX OR
   NOT DEFINED MERLIN_EXPECTED_VERSION OR
   NOT DEFINED MERLIN_EXPECTED_MATERIALX OR
   NOT DEFINED MERLIN_EXPECTED_METAL OR
   NOT DEFINED MERLIN_GENERATOR OR
   NOT DEFINED MERLIN_MULTI_CONFIG)
  message(FATAL_ERROR "Missing Merlin install-consumer test arguments")
endif()

set(_stage_dir "${MERLIN_TEST_BINARY_DIR}/install-consumer-prefix")
set(_consumer_build_dir "${MERLIN_TEST_BINARY_DIR}/install-consumer-build")

set(_config_args)
if(NOT "${MERLIN_CONFIG}" STREQUAL "")
  list(APPEND _config_args --config "${MERLIN_CONFIG}")
endif()

execute_process(
  COMMAND "${MERLIN_CMAKE_COMMAND}" --install "${MERLIN_BUILD_DIR}"
          --prefix "${_stage_dir}" ${_config_args}
  RESULT_VARIABLE _install_result
)
if(NOT _install_result EQUAL 0)
  message(FATAL_ERROR "Merlin install step failed: ${_install_result}")
endif()

# Validate installed artifacts without requiring a GPU. The separate
# merlin-vulkan-install-runtime test owns the install-tree renderer evidence.
set(_headless
    "${_stage_dir}/${MERLIN_INSTALL_BINDIR}/merlin-headless${MERLIN_EXECUTABLE_SUFFIX}")
if(EXISTS "${_headless}")
  set(_shader_dir
      "${_stage_dir}/${MERLIN_INSTALL_BINDIR}/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}")
  foreach(_shader_file
      triangle.vert.spv triangle.frag.spv
      forward-shadow.vert.spv forward-shadow.vert.spv.reflection.json
      forward-blended.frag.spv forward-blended.frag.spv.reflection.json
      forward-blended-bindless.frag.spv forward-blended-bindless.frag.spv.reflection.json
      gaussian.vert.spv gaussian.frag.spv
      gaussian-id.vert.spv gaussian-id.frag.spv
      triangle.bindless.vert.spv triangle.bindless.frag.spv
      triangle.gpu-scene.vert.spv triangle.gpu-scene.frag.spv
      gpu-driven-indexed.comp.spv
      gaussian-prepare.comp.spv
      gaussian-sort-keys.comp.spv
      gaussian-sort-histogram.comp.spv
      gaussian-sort-scan.comp.spv
      gaussian-sort-scan-add.comp.spv
      gaussian-sort-scatter.comp.spv
      gaussian-sort-verify.comp.spv
      gaussian-raster-gather.comp.spv
      gaussian-tile-count.comp.spv
      gaussian-tile-emit.comp.spv
      gaussian-tile-ranges.comp.spv
      gaussian-tile-verify.comp.spv
      gaussian-tile-raster-select.comp.spv
      gaussian-composite.comp.spv
      gaussian-tile-raster.comp.spv
      triangle.vert.metal triangle.frag.metal
      triangle.vert.spv.reflection.json triangle.frag.spv.reflection.json
      triangle.bindless.vert.spv.reflection.json
      triangle.bindless.frag.spv.reflection.json
      triangle.gpu-scene.vert.spv.reflection.json
      triangle.gpu-scene.frag.spv.reflection.json
      gpu-driven-indexed.comp.spv.reflection.json
      gaussian-prepare.comp.spv.reflection.json
      gaussian-sort-keys.comp.spv.reflection.json
      gaussian-sort-histogram.comp.spv.reflection.json
      gaussian-sort-scan.comp.spv.reflection.json
      gaussian-sort-scan-add.comp.spv.reflection.json
      gaussian-sort-scatter.comp.spv.reflection.json
      gaussian-sort-verify.comp.spv.reflection.json
      gaussian-raster-gather.comp.spv.reflection.json
      gaussian-tile-count.comp.spv.reflection.json
      gaussian-tile-emit.comp.spv.reflection.json
      gaussian-tile-ranges.comp.spv.reflection.json
      gaussian-tile-verify.comp.spv.reflection.json
      gaussian-tile-raster-select.comp.spv.reflection.json
      gaussian-composite.comp.spv.reflection.json
      gaussian-tile-raster.comp.spv.reflection.json
      gaussian.vert.spv.reflection.json gaussian.frag.spv.reflection.json
      gaussian-id.vert.spv.reflection.json
      gaussian-id.frag.spv.reflection.json
      triangle.vert.metal.reflection.json
      triangle.frag.metal.reflection.json manifest.json environment.hdr)
    if(NOT EXISTS "${_shader_dir}/${_shader_file}")
      message(FATAL_ERROR
        "installed shader artifact is missing: ${_shader_dir}/${_shader_file}")
    endif()
  endforeach()
  file(READ "${_shader_dir}/manifest.json" _shader_manifest)
  string(JSON _shader_schema ERROR_VARIABLE _shader_json_error
         GET "${_shader_manifest}" schema_version)
  if(_shader_json_error OR
     NOT _shader_schema EQUAL MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION)
    message(FATAL_ERROR
      "installed shader manifest is invalid: ${_shader_json_error}")
  endif()
  file(SHA256 "${_shader_dir}/environment.hdr" _environment_sha256)
  if(NOT _environment_sha256 STREQUAL
     "4897697c757edc524dc9b7bcc692e8e05a7f02dbede3e30d2291dc0831dece17")
    message(FATAL_ERROR
      "installed environment.hdr has unexpected SHA-256: ${_environment_sha256}")
  endif()
  foreach(_notice_file IN ITEMS
      "${_stage_dir}/${MERLIN_INSTALL_DATADIR}/merlin/licenses/THIRD_PARTY_NOTICES.md"
      "${_stage_dir}/${MERLIN_INSTALL_DATADIR}/merlin/licenses/openusd/LICENSE.txt"
      "${_stage_dir}/${MERLIN_INSTALL_DATADIR}/merlin/licenses/openusd/NOTICE.txt")
    if(NOT EXISTS "${_notice_file}")
      message(FATAL_ERROR
        "installed third-party notice is missing: ${_notice_file}")
    endif()
  endforeach()
endif()

set(_metadata_file
    "${_stage_dir}/${MERLIN_INSTALL_DATADIR}/merlin/merlin-release-metadata.json")
if(NOT EXISTS "${_metadata_file}")
  message(FATAL_ERROR
    "installed release metadata is missing: ${_metadata_file}")
endif()

set(_version_file
    "${_stage_dir}/${MERLIN_INSTALL_DATADIR}/merlin/VERSION")
if(NOT EXISTS "${_version_file}")
  message(FATAL_ERROR "installed VERSION is missing: ${_version_file}")
endif()
file(READ "${_version_file}" _installed_version)
string(STRIP "${_installed_version}" _installed_version)
if(NOT "${_installed_version}" STREQUAL "${MERLIN_EXPECTED_VERSION}")
  message(FATAL_ERROR
    "installed VERSION ${_installed_version} != ${MERLIN_EXPECTED_VERSION}")
endif()

set(_generator_args -G "${MERLIN_GENERATOR}")
if(NOT "${MERLIN_GENERATOR_PLATFORM}" STREQUAL "")
  list(APPEND _generator_args -A "${MERLIN_GENERATOR_PLATFORM}")
endif()
if(NOT "${MERLIN_GENERATOR_TOOLSET}" STREQUAL "")
  list(APPEND _generator_args -T "${MERLIN_GENERATOR_TOOLSET}")
endif()
if(NOT MERLIN_MULTI_CONFIG AND NOT "${MERLIN_CONFIG}" STREQUAL "")
  list(APPEND _generator_args "-DCMAKE_BUILD_TYPE=${MERLIN_CONFIG}")
endif()

if(MERLIN_EXPECTED_METAL)
  set(_metal_shader_dir "${_stage_dir}/${MERLIN_INSTALL_BINDIR}/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}/metal")
  foreach(_artifact manifest.json gaussian.metallib gaussian.metallib.sha256
      forward.metallib forward.metallib.sha256
      gaussian.vertex.metal gaussian.fragment.metal
      gaussian.vertex.metal.reflection.json gaussian.fragment.metal.reflection.json)
    if(NOT EXISTS "${_metal_shader_dir}/${_artifact}")
      message(FATAL_ERROR "Metal install is missing ${_artifact}")
    endif()
  endforeach()
  foreach(_kernel composite prepare gather sort-keys sort-histogram sort-scan_blocks sort-scan_add sort-scatter sort-verify)
    foreach(_suffix metal metal.reflection.json)
      if(NOT EXISTS "${_metal_shader_dir}/gaussian.${_kernel}.${_suffix}")
        message(FATAL_ERROR "Metal install is missing gaussian.${_kernel}.${_suffix}")
      endif()
    endforeach()
  endforeach()
  foreach(_library gaussian forward)
    file(SHA256 "${_metal_shader_dir}/${_library}.metallib" _metal_library_hash)
    file(READ "${_metal_shader_dir}/${_library}.metallib.sha256" _metal_library_checksum)
    if(NOT _metal_library_checksum STREQUAL "${_metal_library_hash}  ${_library}.metallib\n")
      message(FATAL_ERROR "Installed ${_library} metallib checksum differs")
    endif()
  endforeach()
  foreach(_entry forward.vertex forward.shadow-vertex forward.conventional forward.argument-buffer
      forward.opaque-conventional forward.opaque-argument-buffer forward.opaque-gpu-scene
      forward.blended-conventional forward.blended-argument-buffer
      forward.gpu-scene-vertex forward.gpu-scene-fragment forward.color-convert
      presentation.vertex presentation.fragment)
    foreach(_suffix metal metal.reflection.json)
      if(NOT EXISTS "${_metal_shader_dir}/${_entry}.${_suffix}")
        message(FATAL_ERROR "Metal install is missing ${_entry}.${_suffix}")
      endif()
    endforeach()
  endforeach()
  set(_metal_targets
      "${_stage_dir}/${MERLIN_INSTALL_LIBDIR}/cmake/Merlin/MerlinMetalTargets.cmake")
  if(NOT EXISTS "${_metal_targets}")
    message(FATAL_ERROR
      "Metal-enabled install is missing MerlinMetalTargets.cmake")
  endif()
  set(_metal_consumer_build_dir
      "${MERLIN_TEST_BINARY_DIR}/metal-install-consumer-build")
  execute_process(
    COMMAND "${MERLIN_CMAKE_COMMAND}"
            -S "${MERLIN_SOURCE_DIR}/tests/metal-install-consumer"
            -B "${_metal_consumer_build_dir}"
            ${_generator_args}
            "-DMerlin_DIR=${_stage_dir}/${MERLIN_INSTALL_LIBDIR}/cmake/Merlin"
    RESULT_VARIABLE _metal_configure_result
  )
  if(NOT _metal_configure_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin Metal consumer configure failed: ${_metal_configure_result}")
  endif()
  execute_process(
    COMMAND "${MERLIN_CMAKE_COMMAND}" --build
            "${_metal_consumer_build_dir}" ${_config_args}
    RESULT_VARIABLE _metal_build_result
  )
  if(NOT _metal_build_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin Metal consumer build failed: ${_metal_build_result}")
  endif()
  set(_metal_consumer_executable
      "${_metal_consumer_build_dir}/merlin-metal-install-consumer${MERLIN_EXECUTABLE_SUFFIX}")
  if(MERLIN_MULTI_CONFIG AND NOT "${MERLIN_CONFIG}" STREQUAL "")
    set(_metal_consumer_executable
        "${_metal_consumer_build_dir}/${MERLIN_CONFIG}/merlin-metal-install-consumer${MERLIN_EXECUTABLE_SUFFIX}")
  endif()
  execute_process(
    COMMAND "${_metal_consumer_executable}"
    RESULT_VARIABLE _metal_run_result
  )
  if(NOT _metal_run_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin Metal consumer run failed: ${_metal_run_result}")
  endif()
endif()

execute_process(
  COMMAND "${MERLIN_CMAKE_COMMAND}"
          -S "${MERLIN_SOURCE_DIR}/tests/install-consumer"
          -B "${_consumer_build_dir}"
          ${_generator_args}
          "-DMerlin_DIR=${_stage_dir}/${MERLIN_INSTALL_LIBDIR}/cmake/Merlin"
          -DCMAKE_DISABLE_FIND_PACKAGE_Vulkan=TRUE
          -DCMAKE_DISABLE_FIND_PACKAGE_MaterialX=TRUE
  RESULT_VARIABLE _configure_result
)
if(NOT _configure_result EQUAL 0)
  message(FATAL_ERROR "Merlin consumer configure failed: ${_configure_result}")
endif()

# Unknown components and the intentionally unexported Hydra adapter must fail
# as required components, while optional requests above keep Core usable.
foreach(_unsupported IN ITEMS UnknownComponent Hydra)
  execute_process(
    COMMAND "${MERLIN_CMAKE_COMMAND}"
      -S "${MERLIN_SOURCE_DIR}/tests/install-consumer"
      -B "${MERLIN_TEST_BINARY_DIR}/required-${_unsupported}-consumer"
      ${_generator_args}
      "-DMerlin_DIR=${_stage_dir}/${MERLIN_INSTALL_LIBDIR}/cmake/Merlin"
      "-DMERLIN_TEST_REQUIRED_COMPONENT=${_unsupported}"
    RESULT_VARIABLE _unsupported_result
    OUTPUT_VARIABLE _unsupported_output
    ERROR_VARIABLE _unsupported_error
  )
  if(_unsupported_result EQUAL 0 OR
     NOT "${_unsupported_output}${_unsupported_error}" MATCHES "Merlin_FOUND.*FALSE")
    message(FATAL_ERROR
      "Required ${_unsupported} was not rejected by the package: "
      "${_unsupported_output}${_unsupported_error}")
  endif()
endforeach()

execute_process(
  COMMAND "${MERLIN_CMAKE_COMMAND}" --build "${_consumer_build_dir}"
          ${_config_args}
  RESULT_VARIABLE _build_result
)
if(NOT _build_result EQUAL 0)
  message(FATAL_ERROR "Merlin consumer build failed: ${_build_result}")
endif()

set(_consumer_executable
    "${_consumer_build_dir}/merlin-install-consumer${CMAKE_EXECUTABLE_SUFFIX}")
if(MERLIN_MULTI_CONFIG AND NOT "${MERLIN_CONFIG}" STREQUAL "")
  set(_consumer_executable
      "${_consumer_build_dir}/${MERLIN_CONFIG}/merlin-install-consumer${CMAKE_EXECUTABLE_SUFFIX}")
endif()

execute_process(
  COMMAND "${_consumer_executable}"
  RESULT_VARIABLE _run_result
)
if(NOT _run_result EQUAL 0)
  message(FATAL_ERROR "Merlin consumer run failed: ${_run_result}")
endif()

# MaterialX-enabled installs compile and link the public compiler boundary from
# the isolated prefix. This catches missing static transitive dependencies and
# sibling MaterialX package discovery without requiring a renderer backend.
set(_materialx_targets
    "${_stage_dir}/${MERLIN_INSTALL_LIBDIR}/cmake/Merlin/MerlinMaterialXTargets.cmake")
if(MERLIN_EXPECTED_MATERIALX)
  if(NOT EXISTS "${_materialx_targets}")
    message(FATAL_ERROR "installed MaterialX export is missing: ${_materialx_targets}")
  endif()
  # Target compilation is optional; package consumption must also run on the
  # GPU-free generation-only configuration where slangc is unavailable.
  if(MERLIN_EXPECTED_MATERIALX_ARTIFACTS)
    set(_materialx_artifact_dir
        "${_stage_dir}/${MERLIN_INSTALL_DATADIR}/merlin/shaders/v${MERLIN_SHADER_ARTIFACT_SCHEMA_VERSION}/materialx")
    foreach(_materialx_artifact
        materialx-prototype.slang
        materialx-prototype.spv
        materialx-prototype.spv.reflection.json
        materialx-prototype.metal
        materialx-prototype.metal.reflection.json
        materialx-standard-surface.slang
        materialx-standard-surface.spv
        materialx-standard-surface.spv.reflection.json
        materialx-standard-surface.metal
        materialx-standard-surface.metal.reflection.json)
      if(NOT EXISTS "${_materialx_artifact_dir}/${_materialx_artifact}")
        message(FATAL_ERROR
          "installed MaterialX artifact is missing: "
          "${_materialx_artifact_dir}/${_materialx_artifact}")
      endif()
    endforeach()
  endif()
  set(_materialx_consumer_build_dir
      "${MERLIN_TEST_BINARY_DIR}/materialx-install-consumer-build")
  execute_process(
    COMMAND "${MERLIN_CMAKE_COMMAND}"
            -S "${MERLIN_SOURCE_DIR}/tests/materialx-install-consumer"
            -B "${_materialx_consumer_build_dir}"
            ${_generator_args}
            "-DCMAKE_PREFIX_PATH=${_stage_dir}"
            "-DMerlin_DIR=${_stage_dir}/${MERLIN_INSTALL_LIBDIR}/cmake/Merlin"
    RESULT_VARIABLE _materialx_configure_result
  )
  if(NOT _materialx_configure_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin MaterialX consumer configure failed: ${_materialx_configure_result}")
  endif()
  execute_process(
    COMMAND "${MERLIN_CMAKE_COMMAND}" --build
            "${_materialx_consumer_build_dir}" ${_config_args}
    RESULT_VARIABLE _materialx_build_result
  )
  if(NOT _materialx_build_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin MaterialX consumer build failed: ${_materialx_build_result}")
  endif()
  set(_materialx_consumer_executable
      "${_materialx_consumer_build_dir}/merlin-materialx-install-consumer${CMAKE_EXECUTABLE_SUFFIX}")
  if(MERLIN_MULTI_CONFIG AND NOT "${MERLIN_CONFIG}" STREQUAL "")
    set(_materialx_consumer_executable
        "${_materialx_consumer_build_dir}/${MERLIN_CONFIG}/merlin-materialx-install-consumer${CMAKE_EXECUTABLE_SUFFIX}")
  endif()
  set(_materialx_data_root "${_stage_dir}")
  if(NOT EXISTS "${_stage_dir}/libraries/bxdf")
    set(_materialx_data_root "${MERLIN_MATERIALX_DATA_ROOT}")
  endif()
  execute_process(
    COMMAND "${_materialx_consumer_executable}"
            "${_materialx_data_root}"
            "${MERLIN_SOURCE_DIR}/tests/data/materialx/gltf-pbr.mtlx"
            "${MERLIN_SOURCE_DIR}/tests/data/materialx/open-pbr.mtlx"
            "${MERLIN_SOURCE_DIR}/tests/data/materialx/standard-surface-normalmap.mtlx"
    RESULT_VARIABLE _materialx_run_result
  )
  if(NOT _materialx_run_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin MaterialX consumer run failed: ${_materialx_run_result}")
  endif()
endif()

# Vulkan-enabled installs additionally compile the v0.4.0 execution and image
# artifact public headers through the isolated package export.
if(EXISTS "${_headless}")
  set(_vulkan_consumer_build_dir
      "${MERLIN_TEST_BINARY_DIR}/vulkan-install-consumer-build")
  execute_process(
    COMMAND "${MERLIN_CMAKE_COMMAND}"
            -S "${MERLIN_SOURCE_DIR}/tests/vulkan-install-consumer"
            -B "${_vulkan_consumer_build_dir}"
            ${_generator_args}
            "-DMerlin_DIR=${_stage_dir}/${MERLIN_INSTALL_LIBDIR}/cmake/Merlin"
    RESULT_VARIABLE _vulkan_configure_result
  )
  if(NOT _vulkan_configure_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin Vulkan consumer configure failed: ${_vulkan_configure_result}")
  endif()
  execute_process(
    COMMAND "${MERLIN_CMAKE_COMMAND}" --build "${_vulkan_consumer_build_dir}"
            ${_config_args}
    RESULT_VARIABLE _vulkan_build_result
  )
  if(NOT _vulkan_build_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin Vulkan consumer build failed: ${_vulkan_build_result}")
  endif()
  set(_vulkan_consumer_executable
      "${_vulkan_consumer_build_dir}/merlin-vulkan-install-consumer${CMAKE_EXECUTABLE_SUFFIX}")
  if(MERLIN_MULTI_CONFIG AND NOT "${MERLIN_CONFIG}" STREQUAL "")
    set(_vulkan_consumer_executable
        "${_vulkan_consumer_build_dir}/${MERLIN_CONFIG}/merlin-vulkan-install-consumer${CMAKE_EXECUTABLE_SUFFIX}"
    )
  endif()
  execute_process(
    COMMAND "${_vulkan_consumer_executable}"
    RESULT_VARIABLE _vulkan_run_result
  )
  if(NOT _vulkan_run_result EQUAL 0)
    message(FATAL_ERROR
      "Merlin Vulkan consumer run failed: ${_vulkan_run_result}")
  endif()
endif()
