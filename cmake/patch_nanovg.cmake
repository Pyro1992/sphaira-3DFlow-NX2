# The recovery patch changes lines from both dk-opt and oom. Check it first
# so reconfiguring a fully patched checkout doesn't reapply either one.
set(patch_dir "${CMAKE_CURRENT_LIST_DIR}/patches")

# Freed image memory was dropped from the free list together with its neighbours, which crashed at exit now and then.
set(PATCH "${patch_dir}/nanovg-tree-remove.patch")
include("${CMAKE_CURRENT_LIST_DIR}/apply_patch.cmake")

execute_process(
    COMMAND "${GIT_EXECUTABLE}" apply --reverse --check --ignore-whitespace
            "${patch_dir}/nanovg-texture-recovery.patch"
    RESULT_VARIABLE recovery_applied
    OUTPUT_QUIET ERROR_QUIET
)
if (recovery_applied EQUAL 0)
    return()
endif()

foreach (name IN ITEMS nanovg-dk-opt nanovg-descriptors nanovg-oom nanovg-texture-recovery)
    set(PATCH "${patch_dir}/${name}.patch")
    include("${CMAKE_CURRENT_LIST_DIR}/apply_patch.cmake")
endforeach()
