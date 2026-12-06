file(REMOVE_RECURSE "${MERLIN_STAGE_DIR}")
execute_process(
  COMMAND "${MERLIN_CMAKE_COMMAND}" --install "${MERLIN_BUILD_DIR}"
          --config "${MERLIN_CONFIG}" --prefix "${MERLIN_STAGE_DIR}"
  RESULT_VARIABLE install_result
  OUTPUT_VARIABLE install_output
  ERROR_VARIABLE install_error
)
if(NOT install_result EQUAL 0)
  message(FATAL_ERROR
    "Merlin install staging failed:\n${install_output}\n${install_error}")
endif()

set(plugin_path
  "${MERLIN_STAGE_DIR}/${MERLIN_INSTALL_LIBDIR}/usd/hdMerlin/resources")
set(scene
  "${MERLIN_STAGE_DIR}/${MERLIN_INSTALL_DATADIR}/merlin/tests/usdview-smoke.usda")
set(camera_arguments --camera /Camera)
if(MERLIN_FORWARD_SCENE)
  set(scene "${MERLIN_FORWARD_SCENE}")
  set(camera_arguments)
endif()
set(image "${MERLIN_STAGE_DIR}/usdview-first-frame.png")
set(marker "${MERLIN_STAGE_DIR}/merlin-regression.log")
set(host_trace "${MERLIN_STAGE_DIR}/merlin-usdview-trace.json")
cmake_path(CONVERT "${MERLIN_PXR_ROOT}/bin;${MERLIN_PXR_ROOT}/lib;$ENV{PATH}"
           TO_NATIVE_PATH_LIST runtime_path NORMALIZE)

set(hgi_environment)
if(MERLIN_HYDRA2_TEST_BACKEND STREQUAL "metal")
  # Hgi host shader instrumentation fails pipeline creation on the validated
  # OpenUSD runtime. Native Metal gates separately require shader validation.
  list(APPEND hgi_environment "MTL_DEBUG_LAYER=1" "MTL_SHADER_VALIDATION=0")
  # External stages such as Kitchen_set exceed the 64 MiB default scene heap.
  if(MERLIN_FORWARD_SCENE AND NOT DEFINED ENV{MERLIN_METAL_HEAP_MIB})
    list(APPEND hgi_environment "MERLIN_METAL_HEAP_MIB=1024")
  endif()
endif()
if(MERLIN_DISABLE_HGI_METAL_BRIDGE)
  list(APPEND hgi_environment "MERLIN_HYDRA2_DISABLE_HGI_METAL_BRIDGE=1")
elseif(MERLIN_HYDRA2_TEST_BACKEND STREQUAL "metal")
  list(APPEND hgi_environment "MERLIN_HYDRA2_DISABLE_HGI_METAL_BRIDGE=0")
endif()
if(MERLIN_FORCE_HGI_VULKAN)
  list(APPEND hgi_environment
    "HGI_ENABLE_VULKAN=1"
    "HGIVULKAN_DEBUG=1")
endif()

set(usdview_timeout 50)
set(forward_motion_environment)
if(MERLIN_GLTF_PBR_ONLY)
  list(APPEND forward_motion_environment "MERLIN_HYDRA2_GENERATED_MATERIALX=1")
endif()
if(MERLIN_SUBDIVISION_FIXTURE)
  set(usdview_timeout 110)
  list(APPEND forward_motion_environment
    "MERLIN_SUBDIVISION_FIXTURE=${MERLIN_SUBDIVISION_FIXTURE}")
endif()
if(MERLIN_FORWARD_LIGHTING_ONLY)
  set(usdview_timeout 120)
endif()
if(MERLIN_FORWARD_MOTION_ONLY)
  set(usdview_timeout 160)
  list(APPEND forward_motion_environment "MERLIN_FORWARD_MOTION_ONLY=1")
endif()
if(MERLIN_FORWARD_NAVIGATION_ONLY)
  set(usdview_timeout 160)
  list(APPEND forward_motion_environment "MERLIN_FORWARD_NAVIGATION_ONLY=1")
endif()
if(MERLIN_FORWARD_NORMALS_ONLY)
  set(usdview_timeout 160)
  list(APPEND forward_motion_environment "MERLIN_FORWARD_NORMALS_ONLY=1")
endif()
if(MERLIN_FORWARD_CHESS_ONLY)
  set(usdview_timeout 210)
  if(MERLIN_FORWARD_CHESS_GENERATED)
    list(APPEND forward_motion_environment "MERLIN_HYDRA2_GENERATED_MATERIALX=1")
  else()
    list(APPEND forward_motion_environment "MERLIN_HYDRA2_GENERATED_MATERIALX=0")
  endif()
elseif(MERLIN_FORWARD_SCENE)
  set(usdview_timeout 540)
  list(APPEND forward_motion_environment "MERLIN_FORWARD_SCENE_VIEWS=${MERLIN_FORWARD_SCENE_VIEWS}")
endif()
execute_process(
  COMMAND "${MERLIN_CMAKE_COMMAND}" -E env
    ${hgi_environment}
    ${forward_motion_environment}
    "PXR_PLUGINPATH_NAME=${plugin_path}"
    "PYTHONPATH=${MERLIN_PXR_ROOT}/lib/python"
    "PATH=${runtime_path}"
    "MERLIN_HYDRA2_ENABLE_VALIDATION=1"
    "MERLIN_HYDRA2_TEST_BACKEND=${MERLIN_HYDRA2_TEST_BACKEND}"
    "MERLIN_HYDRA2_REGRESSION_LOG=${marker}"
    "MERLIN_HYDRA2_SMOKE_IMAGE=${image}"
    "MERLIN_USDVIEW_SMOKE_HELPERS=${CMAKE_CURRENT_LIST_DIR}/usdview_smoke_test.py"
    "${MERLIN_PYTHON}" "${MERLIN_TESTUSDVIEW}" "${scene}"
    --renderer Merlin ${camera_arguments}
    --traceToFile "${host_trace}" --traceFormat chrome
    --testScript "${MERLIN_USDVIEW_TEST_SCRIPT}"
  RESULT_VARIABLE usdview_result
  OUTPUT_VARIABLE usdview_output
  ERROR_VARIABLE usdview_error
  TIMEOUT ${usdview_timeout}
)
if(NOT usdview_result EQUAL 0)
  message(FATAL_ERROR
    "usdview smoke failed (${usdview_result}):\n${usdview_output}\n${usdview_error}")
endif()
if(NOT EXISTS "${marker}")
  message(FATAL_ERROR
    "usdview created the delegate but Merlin did not complete the regression sequence:\n${usdview_output}\n${usdview_error}")
endif()
if(NOT EXISTS "${host_trace}")
  message(FATAL_ERROR
    "usdview did not produce the requested host Chrome trace")
endif()
if(MERLIN_GLTF_PBR_ONLY)
  if(NOT usdview_error MATCHES
      "code=hydra.material.gltf-pbr-fallback[^\n]+unsupported gltf_pbr input clearcoat[^\n]+recovery=UsdPreviewSurface")
    message(FATAL_ERROR "usdview did not report the glTF PBR fallback reason:\n${usdview_error}")
  endif()
  if(NOT usdview_error MATCHES
      "code=hydra.material.gltf-pbr-fallback[^\n]+normal_texture_file: could not open texture image[^\n]+missing-gltf-normal.png[^\n]+recovery=UsdPreviewSurface")
    message(FATAL_ERROR "usdview did not report the missing glTF normal image:\n${usdview_error}")
  endif()
  if(NOT usdview_error MATCHES
      "code=hydra.material.gltf-pbr-fallback[^\n]+emissive_texture_file: could not open texture image[^\n]+missing-gltf-emissive.png[^\n]+recovery=UsdPreviewSurface")
    message(FATAL_ERROR "usdview did not report the missing glTF emissive image:\n${usdview_error}")
  endif()
  return()
endif()
if(MERLIN_SUBDIVISION_FIXTURE AND MERLIN_FORCE_HGI_VULKAN)
  file(STRINGS "${marker}" subdivision_transfer REGEX "hgi_transfer_mode=gpu-copy")
  if(NOT subdivision_transfer)
    message(FATAL_ERROR "Subdivision fixture did not select HgiVulkan GPU copy")
  endif()
endif()
if(MERLIN_SHADING_MODES_ONLY OR MERLIN_SUBDIVISION_FIXTURE)
  # The shading callback compares every captured frame and reports any failure
  # through testusdview. It does not exercise presentation timing.
  return()
endif()
file(READ "${marker}" marker_contents)
set(hgi_metal_gpu_copy FALSE)
if(marker_contents MATCHES "hgi_metal_transfer_mode=gpu-copy")
  set(hgi_metal_gpu_copy TRUE)
endif()
if(MERLIN_REQUIRE_HGI_METAL_COPY AND NOT hgi_metal_gpu_copy)
  message(FATAL_ERROR "Required HgiMetal GPU-copy presentation was not selected")
endif()
if(MERLIN_DISABLE_HGI_METAL_BRIDGE AND hgi_metal_gpu_copy)
  message(FATAL_ERROR "Tier 0 fixture unexpectedly selected HgiMetal GPU copy")
endif()
set(lighting_phases)
foreach(albedo IN ITEMS color white)
  foreach(output IN ITEMS linear srgb)
    foreach(light IN ITEMS off on)
      foreach(pose IN ITEMS static moving restored)
        list(APPEND lighting_phases "lighting-${albedo}-${output}-${light}-${pose}")
      endforeach()
    endforeach()
  endforeach()
endforeach()
if(MERLIN_FORWARD_CHESS_ONLY)
  if(NOT EXISTS "${MERLIN_STAGE_DIR}/usdview-first-frame-forward-chess.json")
    message(FATAL_ERROR "usdview did not produce Open Chess Set material evidence")
  endif()
  set(required_phases baseline chess-dome chess-geometry chess-normal-base
      chess-normal chess-restored chess-inputs-restored opacity-opaque
      opacity-image opacity-no-uv opacity-missing-file opacity-disconnected)
  if(MERLIN_FORWARD_CHESS_GENERATED)
    if(NOT usdview_error MATCHES "code=hydra.material.generated-fallback[^\n]+unsupported Standard Surface input coat" OR
       NOT usdview_error MATCHES "code=hydra.material.generated-fallback[^\n]+merlin-missing-board")
      message(FATAL_ERROR "usdview did not report the generated board's fallback reasons:\n${usdview_error}")
    endif()
    list(APPEND required_phases chess-generated-warm chess-generated-weight
      chess-generated-unsupported chess-generated-missing chess-generated-restored)
  endif()
  foreach(group IN ITEMS chessboard black white)
    foreach(input IN ITEMS base_color normal metalness specular_roughness)
      list(APPEND required_phases "chess-${group}-${input}")
    endforeach()
  endforeach()
  foreach(source IN ITEMS camera distant)
    foreach(lighting IN ITEMS direct dome)
      foreach(surface IN ITEMS dielectric narrow broad)
        list(APPEND required_phases "specular-${source}-${lighting}-${surface}")
      endforeach()
    endforeach()
  endforeach()
elseif(MERLIN_FORWARD_SCENE)
  if(NOT EXISTS "${MERLIN_STAGE_DIR}/usdview-first-frame-forward-scene.json")
    message(FATAL_ERROR "usdview did not produce external Forward scene evidence")
  endif()
  set(required_phases baseline)
  foreach(viewpoint IN LISTS MERLIN_FORWARD_SCENE_VIEW_NAMES)
    foreach(output IN ITEMS linear srgb)
      foreach(light IN ITEMS off on)
        foreach(gesture IN ITEMS tumble truck zoom)
          set(prefix "scene-${viewpoint}-authored-${output}-${light}-${gesture}")
          list(APPEND required_phases "${prefix}-start" "${prefix}-restored")
          foreach(index RANGE 0 7)
            list(APPEND required_phases "${prefix}-reference-0${index}"
                 "${prefix}-immediate-0${index}")
          endforeach()
        endforeach()
      endforeach()
    endforeach()
  endforeach()
elseif(MERLIN_FORWARD_NORMALS_ONLY)
  if(NOT EXISTS "${MERLIN_STAGE_DIR}/usdview-first-frame-forward-normals.json")
    message(FATAL_ERROR "usdview did not produce Forward normals evidence")
  endif()
  set(required_phases baseline)
  foreach(probe IN ITEMS flat face-varying left-handed negative-scale
                         double-sided-back single-sided-back)
    foreach(view IN ITEMS geometric-normal shading-normal-base normal front-facing)
      list(APPEND required_phases "normals-${probe}-${view}")
    endforeach()
  endforeach()
elseif(MERLIN_FORWARD_NAVIGATION_ONLY)
  if(NOT EXISTS "${MERLIN_STAGE_DIR}/usdview-first-frame-forward-navigation.json")
    message(FATAL_ERROR "usdview did not produce Forward navigation evidence")
  endif()
  set(required_phases baseline)
  foreach(albedo IN ITEMS color white)
    foreach(output IN ITEMS linear srgb)
      foreach(light IN ITEMS off on)
        foreach(gesture IN ITEMS tumble truck zoom)
          set(prefix "navigation-${albedo}-${output}-${light}-${gesture}")
          list(APPEND required_phases "${prefix}-start" "${prefix}-restored")
          foreach(index RANGE 0 7)
            list(APPEND required_phases "${prefix}-reference-0${index}"
                 "${prefix}-immediate-0${index}")
          endforeach()
        endforeach()
      endforeach()
    endforeach()
  endforeach()
elseif(MERLIN_FORWARD_MOTION_ONLY)
  if(NOT EXISTS "${MERLIN_STAGE_DIR}/usdview-first-frame-forward-motion.json")
    message(FATAL_ERROR "usdview did not produce Forward motion evidence")
  endif()
  set(required_phases baseline)
  foreach(albedo IN ITEMS color white)
    foreach(output IN ITEMS linear srgb)
      foreach(light IN ITEMS off on)
        foreach(index RANGE 0 16)
          if(index LESS 10)
            set(pose "0${index}")
          else()
            set(pose "${index}")
          endif()
          set(prefix "motion-${albedo}-${output}-${light}")
          list(APPEND required_phases "${prefix}-reference-${pose}")
          if(index GREATER 0)
            list(APPEND required_phases "${prefix}-out-${pose}")
          endif()
          if(index LESS 16)
            list(APPEND required_phases "${prefix}-back-${pose}")
          endif()
        endforeach()
      endforeach()
    endforeach()
  endforeach()
elseif(MERLIN_FORWARD_LIGHTING_ONLY)
  if(NOT EXISTS "${MERLIN_STAGE_DIR}/usdview-first-frame-forward-lighting.json" OR
     NOT EXISTS "${MERLIN_STAGE_DIR}/usdview-first-frame-directional-shadow.json")
    message(FATAL_ERROR "usdview did not produce Forward lighting and shadow evidence")
  endif()
  set(required_phases baseline ${lighting_phases}
      directional-shadow-off directional-shadow-on directional-shadow-repeat
      directional-shadow-caster-moved directional-shadow-caster-moved-off
      directional-shadow-caster-restored directional-shadow-sun-rotated
      directional-shadow-sun-restored directional-shadow-restored)
else()
  set(required_phases
      baseline points topology primvar transform visibility camera
      material_parameter diagnostic recovery remove readd resize selection
      click-unselected click-hit click-overlay click-overlay-hidden click-miss click-moved click-resized-hit)
endif()
foreach(phase IN LISTS required_phases)
  if(NOT marker_contents MATCHES "phase=${phase} ")
    message(FATAL_ERROR
      "Merlin regression log is missing the ${phase} phase:\n${marker_contents}")
  endif()
  cmake_path(GET image STEM image_stem)
  cmake_path(GET image EXTENSION image_extension)
  cmake_path(GET image PARENT_PATH image_directory)
  set(phase_image
      "${image_directory}/${image_stem}-${phase}${image_extension}")
  if(NOT EXISTS "${phase_image}")
    message(FATAL_ERROR
      "usdview did not produce the ${phase} regression image")
  endif()
  file(SIZE "${phase_image}" image_size)
  if(image_size LESS 100)
    message(FATAL_ERROR
      "usdview ${phase} regression image is unexpectedly small")
  endif()
endforeach()

set(performance_report
    "${MERLIN_STAGE_DIR}/merlin-hydra-performance.json")
execute_process(
  COMMAND "${MERLIN_PYTHON}" "${MERLIN_HYDRA_REPORT_SCRIPT}"
          "${marker}" "${performance_report}" --host-trace "${host_trace}"
  RESULT_VARIABLE report_result
  OUTPUT_VARIABLE report_output
  ERROR_VARIABLE report_error
)
if(NOT report_result EQUAL 0 OR NOT EXISTS "${performance_report}")
  message(FATAL_ERROR
    "Hydra performance report generation failed (${report_result}):\n"
    "${report_output}\n${report_error}")
endif()

# Version-4 logs produced before the snapshot counters were added remain valid.
# The current report generator must treat those additive fields as zero rather
# than rejecting historical evidence with a missing-key error.
file(READ "${marker}" legacy_log)
foreach(counter IN ITEMS
    snapshot_visited_records snapshot_copied_records
    snapshot_rebuilt_draws snapshot_fully_rebuilt_tables)
  string(REGEX REPLACE " ${counter}=[0-9]+" "" legacy_log "${legacy_log}")
endforeach()
set(legacy_marker "${MERLIN_STAGE_DIR}/merlin-regression-v4-legacy.log")
set(legacy_performance_report
    "${MERLIN_STAGE_DIR}/merlin-hydra-performance-v4-legacy.json")
file(WRITE "${legacy_marker}" "${legacy_log}")
execute_process(
  COMMAND "${MERLIN_PYTHON}" "${MERLIN_HYDRA_REPORT_SCRIPT}"
          "${legacy_marker}" "${legacy_performance_report}"
  RESULT_VARIABLE legacy_report_result
  OUTPUT_VARIABLE legacy_report_output
  ERROR_VARIABLE legacy_report_error
)
if(NOT legacy_report_result EQUAL 0 OR
   NOT EXISTS "${legacy_performance_report}")
  message(FATAL_ERROR
    "Legacy Hydra performance report generation failed "
    "(${legacy_report_result}):\n"
    "${legacy_report_output}\n${legacy_report_error}")
endif()
file(READ "${performance_report}" performance_json)
string(JSON performance_schema GET "${performance_json}" schema)
if(NOT performance_schema STREQUAL "merlin-hydra-performance/v1")
  message(FATAL_ERROR
    "Unexpected Hydra performance schema: ${performance_schema}")
endif()

# RenderBuffer resolve/map, CPU-to-Hgi upload, and GPU copy require current-frame
# host trace evidence rather than lagged delegate telemetry. A Vulkan Hgi
# consumes the bridge-owned texture directly, so unlike the GL fallback it must
# not Map the color RenderBuffer.
string(JSON performance_phase_count LENGTH "${performance_json}" phases)
math(EXPR performance_last_phase "${performance_phase_count} - 1")
set(baseline_phase_index "")
foreach(index RANGE 0 ${performance_last_phase})
  string(JSON phase_name GET "${performance_json}" phases ${index} name)
  if(phase_name STREQUAL "baseline")
    set(baseline_phase_index ${index})
    break()
  endif()
endforeach()
if(baseline_phase_index STREQUAL "")
  message(FATAL_ERROR "Hydra performance report has no baseline phase")
endif()
set(required_trace_stages render_buffer_resolve)
if(MERLIN_FORCE_HGI_VULKAN)
  list(APPEND required_trace_stages gpu_copy)
elseif(NOT hgi_metal_gpu_copy)
  list(APPEND required_trace_stages host_upload)
endif()
foreach(stage IN LISTS required_trace_stages)
  string(JSON sample_kind GET "${performance_json}" phases
         ${baseline_phase_index} stages ${stage} sample_kind)
  string(JSON available GET "${performance_json}" phases
         ${baseline_phase_index} stages ${stage} available)
  if(NOT sample_kind STREQUAL "trace_scope" OR NOT available)
    message(FATAL_ERROR
      "Hydra ${stage} evidence is not sourced from the host trace")
  endif()
endforeach()

string(JSON map_sample_kind GET "${performance_json}" phases
       ${baseline_phase_index} stages render_buffer_map sample_kind)
string(JSON map_available GET "${performance_json}" phases
       ${baseline_phase_index} stages render_buffer_map available)
file(READ "${host_trace}" host_trace_json)
if(MERLIN_FORCE_HGI_VULKAN)
  if(NOT host_trace_json MATCHES "HgiVulkan::_SubmitCmds")
    message(FATAL_ERROR
      "Forced Vulkan Hgi smoke did not execute the HgiVulkan driver")
  endif()
  if(map_available)
    message(FATAL_ERROR
      "Vulkan Hgi target path unexpectedly mapped the color RenderBuffer")
  endif()
  if(NOT marker_contents MATCHES
     "cpu_readback_aov_count=1 .*aov_image_export_count=4")
    message(FATAL_ERROR
      "Vulkan Hgi GPU copy did not leave only regression coverage depth on CPU")
  endif()
  if(NOT marker_contents MATCHES
     "hgi_gpu_copy_completion_count=[1-9][0-9]*")
    message(FATAL_ERROR
      "Vulkan Hgi GPU copy did not report host-consumption completion")
  endif()
  if(NOT marker_contents MATCHES "hgi_transfer_mode=gpu-copy" OR
     NOT marker_contents MATCHES
       "hgi_direct_share_rejection=public-texture-import-unavailable" OR
     NOT marker_contents MATCHES
       "hgi_direct_share_evaluation_count=[1-9][0-9]*" OR
     NOT marker_contents MATCHES
       "hgi_direct_share_rejection_count=[1-9][0-9]*")
    message(FATAL_ERROR
      "Vulkan Hgi did not report the v0.13.1 direct-share rejection")
  endif()
  if(NOT marker_contents MATCHES "hgi_coarse_wait_count=0" OR
     marker_contents MATCHES "hgi_coarse_wait_count=[1-9][0-9]*")
    message(FATAL_ERROR
      "Vulkan Hgi GPU copy did not report its coarse-wait counter")
  endif()
  foreach(index RANGE 0 ${performance_last_phase})
    # Parse the full report once per phase. Expanded scene fixtures contain
    # hundreds of phases; repeatedly parsing it for each stage is unnecessary.
    string(JSON phase_json GET "${performance_json}" phases ${index})
    string(JSON phase_name GET "${phase_json}" name)
    if(phase_name STREQUAL "unlabeled")
      continue()
    endif()
    foreach(stage IN ITEMS gpu_copy)
      string(JSON available GET "${phase_json}" stages ${stage} available)
      if(NOT available)
        message(FATAL_ERROR
          "Vulkan Hgi ${phase_name} phase has no ${stage} evidence")
      endif()
    endforeach()
    foreach(stage IN ITEMS render_buffer_map host_upload)
      if(stage STREQUAL "render_buffer_map" AND
         (phase_name STREQUAL "selection" OR phase_name MATCHES "^click-"))
        # The narrowed-frustum pick task and Hdx highlighting consume IDs;
        # color must still stay on the GPU without a host upload.
        continue()
      endif()
      string(JSON available GET "${phase_json}" stages ${stage} available)
      if(available)
        message(FATAL_ERROR
          "Vulkan Hgi ${phase_name} phase unexpectedly used ${stage}")
      endif()
    endforeach()
  endforeach()
elseif(hgi_metal_gpu_copy)
  if(NOT marker_contents MATCHES
     "cpu_readback_aov_count=1 .*aov_image_export_count=4")
    message(FATAL_ERROR "HgiMetal must leave only regression coverage depth on CPU")
  endif()
  if(map_available)
    message(FATAL_ERROR
      "HgiMetal target path unexpectedly mapped the color RenderBuffer")
  endif()
  if(NOT marker_contents MATCHES
     "hgi_metal_gpu_copy_completion_count=[1-9][0-9]*" OR
     NOT marker_contents MATCHES "hgi_metal_transfer_mode=gpu-copy" OR
     NOT marker_contents MATCHES
       "hgi_metal_direct_share_rejection=completion-retention-unavailable" OR
     NOT marker_contents MATCHES
       "hgi_metal_direct_share_evaluation_count=[1-9][0-9]*" OR
     NOT marker_contents MATCHES
       "hgi_metal_direct_share_rejection_count=[1-9][0-9]*" OR
     NOT marker_contents MATCHES "hgi_metal_coarse_wait_count=0")
    message(FATAL_ERROR
      "HgiMetal GPU-copy path did not report the expected bridge telemetry")
  endif()
  foreach(index RANGE 0 ${performance_last_phase})
    string(JSON phase_json GET "${performance_json}" phases ${index})
    string(JSON phase_name GET "${phase_json}" name)
    if(phase_name STREQUAL "unlabeled")
      continue()
    endif()
    foreach(stage IN ITEMS render_buffer_map host_upload)
      if(stage STREQUAL "render_buffer_map" AND
         (phase_name STREQUAL "selection" OR phase_name MATCHES "^click-"))
        continue()
      endif()
      string(JSON available GET "${phase_json}" stages ${stage} available)
      if(available)
        message(FATAL_ERROR
          "HgiMetal ${phase_name} phase unexpectedly used ${stage}")
      endif()
    endforeach()
  endforeach()
else()
  if(NOT map_sample_kind STREQUAL "trace_scope" OR NOT map_available)
    message(FATAL_ERROR
      "Hydra render_buffer_map evidence is not sourced from the host trace")
  endif()
endif()
